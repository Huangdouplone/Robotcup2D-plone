// -*-c++-*-

/*
 * 文件：actgen_hold.cpp
 * 所属子系统：chain_action（动作链决策系统）中的候选动作生成器（actgen_*）
 * 作用：实现 ActGen_Hold，生成"护球/控球等待（Hold）"动作候选 — v15 Phase 2.1。
 *
 * 设计来源：v15 计划 Phase 2.1（借鉴 HELIOS/CYRUS 的 Hold 平等候选）。
 * 此前动作链只有 射门/传球/盘带 三类候选，持球者没有安全出球线路时
 * 只能强行出球导致被断；Hold 让"控球等待"成为可评分竞争的第四类候选。
 *
 * 关键设计点：
 *   1) 只在动作链第一步（path 为空）生成候选（护球是当前持球者的动作）。
 *   2) 仅在 PlayOn 模式下生成（与执行侧 CancelChainHold 守卫一致）。
 *   3) 仅在本机是预测状态中的持球者时生成。
 *   4) 三个候选：原地护球 1 周期 / 原地护球 3 周期 / 回拉护球 2m（2 周期）。
 *   5) 门前沿卫：球在我方底线附近且正对球门区域时不生成（交给解围逻辑）。
 *   6) 已知语义缺口：候选 3 的"回拉 2m"只体现在 PredictState（评分按后撤位置），
 *      执行侧 Body_HoldBall 实际原地护球（HELIOS HoldBall 的标准语义）。
 *      评分偏乐观，属设计取舍；如实测发现滥用可下调该候选收益。
 */

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "actgen_hold.h"

#include "hold_ball.h"
#include "action_state_pair.h"
#include "predict_state.h"

#include <rcsc/player/world_model.h>
#include <rcsc/common/server_param.h>
#include <rcsc/common/logger.h>
#include <rcsc/geom/vector_2d.h>

#include <cmath>

using namespace rcsc;

/*-------------------------------------------------------------------*/
/*!
 * 功能：生成护球（Hold）动作候选。
 * 参数：
 *   result - 存放生成的候选动作及对应预测状态（输出）
 *   state  - 当前预测比赛状态（PredictState）
 *   wm     - 本地世界模型（WorldModel），提供感知数据
 *   path   - 已展开的动作链路径，空表示第一步
 * 关键步骤：
 *   1) 仅第一步、仅 PlayOn 模式、仅本机持球时生成。
 *   2) 门前沿卫：球贴近我方底线中央区域时跳过（该区域护球危险，
 *      Bhv_ChainAction 执行侧也会强制改为解围）。
 *   3) 候选 1：原地护球 1 周期（HoldBall duration=1）。
 *   4) 候选 2：原地护球 3 周期（HoldBall duration=3，等队友跑位）。
 *   5) 候选 3：回拉护球——沿"远离最近对手"方向把球移 2m（duration=2），
 *      目标点钳制在球场内（四周留 0.5m 边距）。
 */
void
ActGen_Hold::generate( std::vector< ActionStatePair > * result,
                       const PredictState & state,
                       const WorldModel & wm,
                       const std::vector< ActionStatePair > & path ) const
{
    //
    // Generate candidates only at the first step of the action chain
    // 中文：仅在动作链第一步生成候选（护球是当前持球者的动作）
    //
    if ( ! path.empty() )
    {
        return;
    }

    //
    // Check play mode: PlayOn only
    // 中文：检查比赛模式——仅 PlayOn。
    // 与执行侧 bhv_chain_action.cpp 的 Hold 分支守卫一致：
    // 执行侧对非 PlayOn 一律 CancelChainHold，故生成侧不放行点球模式
    // （点球阶段持球者本应射门，护球无意义）。
    //
    if ( state.gameMode().type() != GameMode::PlayOn )
    {
        return;
    }

    //
    // Only when self is the predicted ball holder
    // 中文：仅当本机是预测状态中的持球者时才生成
    //
    const AbstractPlayerObject * holder = state.ballHolder();
    if ( ! holder
         || holder->unum() != state.self().unum() )
    {
        return;
    }
    const int self_unum = state.self().unum();

    //
    // Guard: do not hold near our own goal mouth (clear instead)
    // 中文：门前沿卫——球贴近我方底线中央区域时不生成护球候选
    // （与 Bhv_ChainAction 执行侧的 ChainHold:Clear 保护语义一致，
    //   提前在生成侧剪枝，避免浪费评估配额）
    //
    const ServerParam & SP = ServerParam::i();
    const Vector2D ball_pos = state.ball().pos();
    if ( ball_pos.x < - SP.pitchHalfLength() + 8.0
         && ball_pos.absY() < SP.goalHalfWidth() + 1.0 )
    {
        return;
    }

    //
    // Candidate 1: hold in place for 1 cycle
    // 中文：候选 1——原地护球 1 周期（稳住球权，观察局势）
    //
    result->push_back( ActionStatePair( CooperativeAction::Ptr( new HoldBall( self_unum,
                                                                              ball_pos,
                                                                              1,
                                                                              "actgen_hold:hold1" ) ),
                                        new PredictState( state,
                                                          1,
                                                          self_unum,
                                                          ball_pos ) ) );

    //
    // Candidate 2: hold in place for 3 cycles (wait for support runners)
    // 中文：候选 2——原地护球 3 周期（等待队友跑位拉开接应点）
    //
    result->push_back( ActionStatePair( CooperativeAction::Ptr( new HoldBall( self_unum,
                                                                              ball_pos,
                                                                              3,
                                                                              "actgen_hold:hold3" ) ),
                                        new PredictState( state,
                                                          3,
                                                          self_unum,
                                                          ball_pos ) ) );

    //
    // Candidate 3: pull-back hold — move ball 2m away from nearest opponent
    // 中文：候选 3——回拉护球：沿"远离最近对手"方向把球移 2m，拉开逼抢距离
    //
    {
        // find nearest opponent in the predicted state
        // 中文：在预测状态中找距球最近的对手
        double nearest_opp_dist = 1.0e+10;
        Vector2D nearest_opp_pos = ball_pos;
        bool opp_found = false;

        // state.opponents() 返回 PlayerCont（std::list<PlayerObject>，值类型）
        const PlayerCont & opps = state.opponents();
        for ( PlayerCont::const_iterator o = opps.begin();
              o != opps.end();
              ++o )
        {
            const double d = o->pos().dist( ball_pos );
            if ( d < nearest_opp_dist )
            {
                nearest_opp_dist = d;
                nearest_opp_pos = o->pos();
                opp_found = true;
            }
        }

        // direction away from nearest opponent (fallback: away from their goal)
        // 中文：远离最近对手的方向（无对手信息时回退为朝对方球门反方向）
        Vector2D away_dir;
        if ( opp_found
             && nearest_opp_dist > 0.01 )
        {
            away_dir = ( ball_pos - nearest_opp_pos ) / nearest_opp_dist;
        }
        else
        {
            away_dir = Vector2D( -1.0, 0.0 );
        }

        // target = ball pos + 2m away, clamped inside the pitch (0.5m margin)
        // 中文：目标点 = 球位 + 2m 远离方向，钳制在球场内（四周留 0.5m 边距）
        Vector2D pull_target = ball_pos + away_dir * 2.0;
        pull_target.x = std::max( - SP.pitchHalfLength() + 0.5,
                                  std::min( SP.pitchHalfLength() - 0.5, pull_target.x ) );
        pull_target.y = std::max( - SP.pitchHalfWidth() + 0.5,
                                  std::min( SP.pitchHalfWidth() - 0.5, pull_target.y ) );

        result->push_back( ActionStatePair( CooperativeAction::Ptr( new HoldBall( self_unum,
                                                                                  pull_target,
                                                                                  2,
                                                                                  "actgen_hold:pull2" ) ),
                                            new PredictState( state,
                                                              2,
                                                              self_unum,
                                                              pull_target ) ) );
    }

#ifdef DEBUG_PRINT
    dlog.addText( Logger::ACTION_CHAIN,
                  __FILE__": (ActGen_Hold) generated 3 hold candidates at (%.1f %.1f)",
                  ball_pos.x, ball_pos.y );
#endif
}
