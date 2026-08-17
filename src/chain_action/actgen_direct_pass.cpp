// -*-c++-*-

/*
 *Copyright:

 Copyright (C) Hiroki SHIMORA

 This code is free software; you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation; either version 3, or (at your option)
 any later version.

 This code is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.

 You should have received a copy of the GNU General Public License
 along with this code; see the file COPYING.  If not, write to
 the Free Software Foundation, 675 Mass Ave, Cambridge, MA 02139, USA.

 *EndCopyright:
 */

/*
 * 文件：actgen_direct_pass.cpp
 * 所属子系统：chain_action（动作链决策系统）中的候选动作生成器（actgen_*）
 * 作用：实现 ActGen_DirectPass，生成"直接传球(direct pass)"动作候选，即把球
 *       直传给一名队友。它遍历我方所有球员，对每一个合法的接球点做一次"直线
 *       传球可行性"检查，通过则生成候选动作。
 * 关键类/函数：
 *   - ActGen_DirectPass：实现 ActionGenerator 接口的 generate 方法
 *   - s_get_ball_speed_for_pass：根据传球距离估算合适的出球速度（匿名命名空间内）
 * 关键设计点：
 *   1) 通过 old_holder_table 记录动作链历史中曾经持球的球员，避免把球又传回给
 *      刚刚传出的球员（即避免来回倒脚）。
 *   2) 忽略位置精度太低(posCount 过大)、ghost 假目标、正在抢断、号码未知或
 *      号码精度低的队友，保证传球可靠。
 *   3) 使用 SimplePassChecker 基于本地预测状态(state)判断直线传球路径上是否
 *      会被对手拦截。
 *   4) 出球速度用几何级数衰减模型估算到达目标所需的步数(spend_time)，用于构造
 *      预测状态。
 */

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "actgen_direct_pass.h"

#include "pass.h"
#include "simple_pass_checker.h"

#include "predict_state.h"
#include "action_state_pair.h"

#include <rcsc/player/world_model.h>
#include <rcsc/player/intercept_table.h>
#include <rcsc/common/server_param.h>
#include <rcsc/common/logger.h>
#include <rcsc/math_util.h>

#include <vector>

// #define DEBUG_PRINT

#ifdef DEBUG_PRINT
#include "action_chain_graph.h"
#endif

using namespace rcsc;

static const double SAME_PASSER_POS_THRESHOLD2 = std::pow( 10.0, 2 );

namespace {

/*-------------------------------------------------------------------*/
/*!
 * 功能：根据传球距离估算合适的出球速度（球速）。
 * 参数：distance - 传球距离（场上单位）
 * 返回：建议的出球速度。距离越远速度越大（>=20 用 2.5，>=8 用 2.0，
 *       >=5 用 1.8，否则 1.5），以保证传球能到达目标点。
 */
double
s_get_ball_speed_for_pass( const double & distance )
{
    // v5.1: adaptive speed — smooth function of distance (was 4-tier fixed)
    // 中文：v5.1: 自适应球速 — 距离的平滑函数（原为 4 档固定值）
    return std::min( ServerParam::i().ballSpeedMax(),
                     std::max( 1.5, distance / 7.0 ) );
}

}


/*-------------------------------------------------------------------*/
/*!
 * 构造函数：ActGen_DirectPass 无特殊成员，仅做默认初始化。
 */
ActGen_DirectPass::ActGen_DirectPass()
{

}

/*-------------------------------------------------------------------*/
/*!
 * 析构函数：无动态资源需要释放，为空实现。
 */
ActGen_DirectPass::~ActGen_DirectPass()
{

}

/*-------------------------------------------------------------------*/
/*!
 * 功能：生成直接传球(direct pass)动作候选。
 * 参数：
 *   result      - 存放生成的候选动作及对应预测状态（输出）
 *   state       - 当前预测比赛状态（PredictState）
 *   current_wm  - 本地世界模型（WorldModel），用于判断当前谁先到达球
 *   path        - 已展开的动作链路径
 * 关键步骤：
 *   1) 统计动作链历史中持过球的球员，存入 old_holder_table。
 *   2) 确定当前 state 的持球者(holder)，无效则直接返回。
 *   3) 遍历我方所有球员，跳过历史持球者、自己、精度过低或正在抢断的目标。
 *   4) 用 SimplePassChecker 检查直线传球是否被对手拦截，通过则构造 Pass 动作
 *      与预测状态，并附带出球速度、耗时等参数加入 result。
 */
void
ActGen_DirectPass::generate( std::vector< ActionStatePair > * result,
                             const PredictState & state,
                             const WorldModel & current_wm,
                             const std::vector< ActionStatePair > & path ) const
{
    static const int VALID_PLAYER_THRESHOLD = 10;
    static GameTime s_last_call_time( 0, 0 );
    static int s_action_count = 0;

    if ( current_wm.time() != s_last_call_time )
    {
        s_action_count = 0;
        s_last_call_time = current_wm.time();
    }


#ifdef DEBUG_PRINT
    dlog.addText( Logger::ACTION_CHAIN,
                  "========== (ActGen_DirectPass::generate)" );
#endif

    //
    // Check if same ball-holding state appeared in action-chain history (avoid back-and-forth passing)
    // 中文：检查动作链历史中是否出现过相同的持球情况（避免来回倒脚）
    //
    bool old_holder_table[11];
    for ( int i = 0; i < 11; ++i )
    {
        old_holder_table[i] = false;
    }

#ifdef DEBUG_PRINT
    ActionChainGraph::writeChainInfoLog( "branch cut checking: history = ",
                                         current_wm, path, 0.0 );
#endif

    for ( int c = static_cast< int >( path.size() ) - 1; c >= 0; --c )
    {
        int ball_holder_unum = Unum_Unknown;

        if ( c == 0 )
        {
            int self_min = current_wm.interceptTable()->selfReachCycle();
            int teammate_min = current_wm.interceptTable()->teammateReachCycle();

            if ( teammate_min < self_min )
            {
                const PlayerObject * teammate = current_wm.interceptTable()->fastestTeammate();
                if ( teammate )
                {
                    ball_holder_unum = teammate->unum();
                }
            }
            else
            {
                ball_holder_unum = current_wm.self().unum();
            }
        }
        else
        {
            ball_holder_unum = path[c - 1].state().ballHolder()->unum();
        }


#ifdef DEBUG_PRINT
        dlog.addText( Logger::ACTION_CHAIN,
                      "direct: path=%d, ball_holder=%d",
                      c, ball_holder_unum );
#endif

        if ( ball_holder_unum == Unum_Unknown )
        {
#ifdef DEBUG_PRINT
            dlog.addText( Logger::ACTION_CHAIN,
                          "__ unknown number ball holder" );
#endif
            continue;
        }

        old_holder_table[ ball_holder_unum - 1 ] = true;
    }

#ifdef DEBUG_PRINT
    for ( int unum = 1; unum <= 11; ++unum )
    {
        dlog.addText( Logger::ACTION_CHAIN,
                      "direct: num=%d, ignore? = %s",
                      unum,
                      ( old_holder_table[ unum - 1 ] ? "true" : "false" ) );
    }
#endif



    //
    // Add pass candidate
    // 中文：加入传球候选
    //
    const rcsc::AbstractPlayerObject * holder = state.ballHolder();

    if ( ! holder )
    {
#ifdef DEBUG_PRINT
        dlog.addText( Logger::ACTION_CHAIN,
                      "direct: invalid holder" );
#endif
        return;
    }


    const SimplePassChecker pass_check;
    int generated_count = 0;

    for ( PredictPlayerPtrCont::const_iterator
              it = state.ourPlayers().begin(),
              end = state.ourPlayers().end();
          it != end;
          ++it )
    {
        if ( ! (*it)->isValid() ) continue;

#ifdef DEBUG_PRINT
        dlog.addText( Logger::ACTION_CHAIN,
                      "direct: checking to %d", (*it)->unum() );
#endif

        if ( (*it)->unum() != Unum_Unknown
             && old_holder_table[ (*it)->unum() - 1 ] )
        {
#ifdef DEBUG_PRINT
            dlog.addText( Logger::ACTION_CHAIN,
                          "direct: ignored old holder %d",
                          (*it)->unum() );
#endif
            continue;
        }

        if ( (*it)->unum() == state.ballHolderUnum() )
        {
#ifdef DEBUG_PRINT
            dlog.addText( Logger::ACTION_CHAIN,
                          "direct: ignored direct pass to self" );
#endif
            continue;
        }

        if ( (*it)->posCount() > VALID_PLAYER_THRESHOLD
             || (*it)->isGhost()
             || (*it)->unum() == Unum_Unknown
             || (*it)->unumCount() > VALID_PLAYER_THRESHOLD
             || (*it)->isTackling() )
        {
#ifdef DEBUG_PRINT
            dlog.addText( Logger::ACTION_CHAIN,
                          "direct: can't pass from %d to %d(%.1f %.1f),"
                          " target accuracy low",
                          holder->unum(),
                          (*it)->unum(), (*it)->pos().x, (*it)->pos().y );
#endif
            continue;
        }


        //
        // Check if this straight pass is feasible (intercepted along path?)
        // 中文：检查该直线传球是否可行（路径上是否会被对手拦截）
        //
        // v5.1: Leading pass — offset target 2m toward goal for receivers ahead
        // 中文：v5.1: 引导传球 — 对前方接球者向球门方向偏移 2m
        // Fix (moved above the checks): the 2m offset used to be applied only
        // to the predicted state, while pass_check, the travel time and the
        // executed Pass action all used the receiver's ORIGINAL position —
        // three different points for check / timing / execution. Everything
        // now consistently uses target_point.
        // 中文：修复（上移）：原 2m 偏移只作用于预测状态，而拦截校验、行程
        // 时间、实际执行传球用的都是接球者原位置 —— 校验/计时/执行三个点
        // 不一致。现在统一使用 target_point。
        Vector2D target_point = (*it)->pos();
        if ( (*it)->pos().x > holder->pos().x )
        {
            const Vector2D goal_dir = ServerParam::i().theirTeamGoalPos() - target_point;
            const double goal_dist = goal_dir.r();
            if ( goal_dist > 1.0 )
            {
                target_point += ( goal_dir / goal_dist ) * 2.0;
            }
        }

        const double dist = ( target_point - holder->pos() ).r();

        const double ball_speed = s_get_ball_speed_for_pass( dist );

        if ( ! pass_check( state, *holder, **it, target_point, ball_speed ) )
        {
#ifdef DEBUG_PRINT
            dlog.addText( Logger::ACTION_CHAIN,
                          "direct: can't pass from %d to %d",
                          holder->unum(), (*it)->unum() );
#endif
            continue;
        }

        const unsigned long kick_step = 2;

        const unsigned long spend_time
            = calc_length_geom_series( ball_speed,
                                       dist,
                                       ServerParam::i().ballDecay() )
            + kick_step;

        PredictState::ConstPtr result_state( new PredictState( state,
                                                               spend_time,
                                                               (*it)->unum(),
                                                               target_point ) );

        CooperativeAction::Ptr action( new Pass( holder->unum(),
                                                 (*it)->unum(),
                                                 target_point,
                                                 ball_speed,
                                                 spend_time,
                                                 kick_step,
                                                 false,
                                                 "actgenDirect" ) );
        ++s_action_count;
        ++generated_count;
        action->setIndex( s_action_count );
        result->push_back( ActionStatePair( action, result_state ) );

    }

#ifdef DEBUG_PRINT
    dlog.addText( Logger::ACTION_CHAIN,
                  __FILE__": Direct path=%d, generated=%d total=%d",
                  path.size(),
                  generated_count, s_action_count );
#endif

}
