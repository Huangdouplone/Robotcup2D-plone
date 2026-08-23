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

// ============================================================
// Field Evaluator
// 中文：中文说明：本文件是「场域评估器」(Field Evaluator)
// 【Purpose】the action chain (ActionChain) when searching for "next touch: pass/dribble/shoot",
// 中文：【作用】动作链 (ActionChain) 在搜索「下一脚该传/带/射」时，
// Scores each PredictState; higher score executes first.
// 中文：会对每个「预测状态」(PredictState) 打分，分高者优先执行。
// 【Evaluation dimensions】
// 中文：【评估维度】
// 1 base advancement score — higher score the further the ball is forward (attack direction)
// 中文：① 基础推进分  —— 球 x 越靠前(进攻方向)分越高
// 2 shoot / score opponent goal — big bonus (reward finishing)
// 中文：② 射门/进对方球门 —— 重奖（鼓励终结）
// 3 support-structure score — bonus if nearby teammate has a suitable tactical role
// 中文：③ 支援结构分  —— 附近有「合适战术角色」的队友则加分
// 4 forward passing lane — bonus if passing lane has no opponent block
// 中文：④ 前向传球通道 —— 传球线路无对手封堵则加分
// 5 opponent-pressure penalty — penalize if ball holder surrounded by multiple opponents
// 中文：⑤ 对手压迫惩罚 —— 持球者被多名对手包围则减分
// 6 tactical-role bias — weight by ball holder's TacticalRole
// 中文：⑥ 战术角色偏好 —— 按持球者 TacticalRole 做倾向性加权
// 【Design notes】pure geometric / role heuristic scoring (not ML);
// 中文：【设计要点】纯几何/角色启发式打分（非 ML）；
// Forward-weighting fix applied for blind back-pass;
// 中文：已针对「盲目回传」做前向加权修正；
// Replaced heap allocation with state.theirPlayers() for performance.
// 中文：已用 state.theirPlayers() 替代堆分配以优化性能。
// ============================================================

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "sample_field_evaluator.h"

#include "field_analyzer.h"
#include "simple_pass_checker.h"
#include "predict_state.h"
#include "action_chain_graph.h"

// A2: opponent-adaptation consumer (see shoot-distance threshold below).
// param_engine.o is always compiled/linked, so the include is unconditional;
// only the USE is gated by the macro.
// 中文：A2：对手自适应消费端。param_engine.o 无条件编译链接，头文件可无条件
// 引入，仅使用处由宏门控。
#ifdef FM_ENABLE_OPPONENT_ADAPTATION
#include "param_engine.h"
#endif

#include <rcsc/player/player_evaluator.h>
#include <rcsc/common/server_param.h>
#include <rcsc/common/logger.h>
#include <rcsc/math_util.h>

#include <iostream>
#include <algorithm>
#include <cmath>
#include <cfloat>

// #define DEBUG_PRINT

using namespace rcsc;

static const int VALID_PLAYER_THRESHOLD = 8;

/*-------------------------------------------------------------------*/
/*!
  \brief 静态函数：将绝对分数转换为概率（sigmoid 归一化到 0-1）
  \note Phase 2.2 概率语义改造：提供概率化评估接口
*/
double SampleFieldEvaluator::convertToProbability( double absolute_score )
{
    // Sigmoid function: 1 / (1 + exp(-x/scale))
    // 中文：Sigmoid 函数：1 / (1 + exp(-x/scale))
    // Scale factor determines sensitivity
    // 中文：缩放因子决定灵敏度
    const double scale = 100.0;
    return 1.0 / ( 1.0 + std::exp( -absolute_score / scale ) );
}

/*-------------------------------------------------------------------*/
/*!
  \brief 静态函数：对单个「预测状态」打分（本评估器的核心算法）
  \note 由 operator() 调用，最终返回该状态的得分。
*/
static double evaluate_state( const PredictState & state );


/*-------------------------------------------------------------------*/
/*!
  \brief 构造函数（无需初始化成员，空实现）
*/
SampleFieldEvaluator::SampleFieldEvaluator()
{

}

/*-------------------------------------------------------------------*/
/*!
  \brief 析构函数（空实现）
*/
SampleFieldEvaluator::~SampleFieldEvaluator()
{

}

/*-------------------------------------------------------------------*/
/*!
  \brief 评估入口：接收一个预测状态(及其动作路径)，返回该状态的总评分。
  \note 当前实现直接转发给 evaluate_state() 计算。
*/
double
SampleFieldEvaluator::operator()( const PredictState & state,
                                  const std::vector< ActionStatePair > & path ) const
{
    double final_state_evaluation = evaluate_state( state );

    //
    // v15 Phase 2.1: Hold discount
    // 中文：v15 Phase 2.1：Hold（保持球）折扣
    // Hold is a terminal keeping action; per the v15 plan its score cap is
    // 中文：Hold 是终结性保持动作；按 v15 计划，其评分上限为
    // 80% of the best chain score. Static approximation here:
    // 中文：链最高分的 80%。此处采用静态近似：
    // if the path contains a Hold action and the state score is positive,
    // 中文：若 path 中含 Hold 动作且状态分为正，
    // multiply by P(keep) * 0.8, where P(keep) = clamp(nearest_opp_dist / 5.0, 0, 1).
    // 中文：则乘以 P(不被断) * 0.8，其中 P(不被断) = clamp(最近对手距离 / 5.0, 0, 1)。
    // Negative scores are left untouched so Hold still serves as a safe fallback
    // 中文：负分不做折扣，使 Hold 在危险局面下仍可作为保底选择。
    //
    if ( final_state_evaluation > 0.0 )
    {
        bool has_hold = false;
        for ( std::vector< ActionStatePair >::const_iterator it = path.begin();
              it != path.end();
              ++it )
        {
            if ( it->action().category() == CooperativeAction::Hold )
            {
                has_hold = true;
                break;
            }
        }

        if ( has_hold )
        {
            const AbstractPlayerObject * holder = state.ballHolder();
            if ( holder )
            {
                double nearest_opp_dist = 1000.0;
                const PlayerCont & opponents = state.opponents();
                for ( PlayerCont::const_iterator o = opponents.begin();
                      o != opponents.end();
                      ++o )
                {
                    const double d = o->pos().dist( holder->pos() );
                    if ( d < nearest_opp_dist )
                    {
                        nearest_opp_dist = d;
                    }
                }

                // P(keep) = clamp(nearest_opp_dist / 5.0, 0, 1)
                // 中文：P(不被断) = clamp(最近对手距离 / 5.0, 0, 1)
                double p_keep = nearest_opp_dist / 5.0;
                if ( p_keep < 0.0 ) p_keep = 0.0;
                if ( p_keep > 1.0 ) p_keep = 1.0;

                final_state_evaluation *= p_keep * 0.8;

#ifdef DEBUG_PRINT
                dlog.addText( Logger::ACTION_CHAIN,
                              "(eval) Hold discount: nearest_opp=%.2f p_keep=%.2f -> %.2f",
                              nearest_opp_dist, p_keep, final_state_evaluation );
#endif
            }
        }
    }

    return final_state_evaluation;
}




/*-------------------------------------------------------------------*/
/*!
  \brief 核心评分算法实现：按 ①~⑥ 六个维度累加得分。
  \note 详见函数体内各代码段中文注释。
*/
static
double
evaluate_state( const PredictState & state )
{
    const ServerParam & SP = ServerParam::i();

    const AbstractPlayerObject * holder = state.ballHolder();

#ifdef DEBUG_PRINT
    dlog.addText( Logger::ACTION_CHAIN,
                  "========= (evaluate_state) ==========" );
#endif

    //
    // if ball holder invalid, return very poor score
    // 中文：若持球者无效，返回极差的评分
    //
    if ( ! holder )
    {
#ifdef DEBUG_PRINT
        dlog.addText( Logger::ACTION_CHAIN,
                      "(eval) XXX null holder" );
#endif
        return - DBL_MAX / 2.0;
    }

    const int holder_unum = holder->unum();


    //
    // Ball entered opponent goal
    // 中文：球已进入对方球门
    //
    if ( state.ball().pos().x > + ( SP.pitchHalfLength() - 0.1 )
         && state.ball().pos().absY() < SP.goalHalfWidth() )
    {
        // Fix: was goalHalfWidth() + 2.0 — shots missing wide by up to 2m were
        // scored as +1e7 goals, so the chain search preferred near-miss shots.
        // 中文：修复：原 +2.0 把打偏出底线的球当进球满分，链搜索会偏爱擦柱偏出。
#ifdef DEBUG_PRINT
        dlog.addText( Logger::ACTION_CHAIN,
                      "(eval) *** in opponent goal" );
#endif
        return +1.0e+7;
    }

    //
    // Ball entered our goal
    // 中文：球已进入我方球门
    //
    if ( state.ball().pos().x < - ( SP.pitchHalfLength() - 0.1 )
         && state.ball().pos().absY() < SP.goalHalfWidth() )
    {
#ifdef DEBUG_PRINT
        dlog.addText( Logger::ACTION_CHAIN,
                      "(eval) XXX in our goal" );
#endif

        return -1.0e+7;
    }


    //
    // Ball out of bounds
    // 中文：球出界
    //
    if ( state.ball().pos().absX() > SP.pitchHalfLength()
         || state.ball().pos().absY() > SP.pitchHalfWidth() )
    {
#ifdef DEBUG_PRINT
        dlog.addText( Logger::ACTION_CHAIN,
                      "(eval) XXX out of pitch" );
#endif

        return - DBL_MAX / 2.0;
    }


    //
    // Set base score
    // 中文：设置基础评分
    //
    // 1 base advancement score: the more forward the ball x (attack direction +x), the better
    // 中文：① 基础推进分：球 x 越靠前(进攻方向 +x) 越好
    // Base score: ball x coordinate (farther forward is better)
    // 中文：基础分：球 x 坐标（越靠前越好）
    // Fix: amplify forward advance to counter the safe-back-pass bias.
    // 中文：修复：放大前向推进，以抵消“安全回传”的偏向。
    // Previously 'point = ball.x' gained 1 point per meter advanced; now
    // 中文：此前“point = ball.x”每前进 1 米加 1 分；现在
    // Use 2x factor so action chain prefers forward passes over lateral
    // 中文：改用 2 倍系数，使动作链更偏好前向传球而非横向
    // and backward pass.
    // 中文：及向后传球。
    //
    // v14: Conditional forward incentive — 6x in attacking zone (x>=25), 3x elsewhere
    // 中文：v14: 条件化前向激励 — 进攻三区(x>=25)用 6x，其余保持 3x
    // Prevents forced forward passes in our half while rewarding penetration near goal
    // 中文：防止我方半场强行前传，同时奖励门前渗透
    const double ball_x = state.ball().pos().x;
    const double fwd_weight = ( ball_x >= 25.0 ) ? 6.0 : 3.0;
    double point = ball_x * fwd_weight;

    // v13 FIX-7: Back-pass penalty CONDITIONAL — only when NOT under immediate pressure
    // 中文：v13 FIX-7: 回传惩罚条件化 — 仅在未被紧逼时惩罚
    // When pressed (opponent <5m), retaining possession via lateral/back pass is correct
    // 中文：被紧逼时（对手<5m），横传/短回传保持控球是正确选择
    {
        bool under_pressure = false;
        const rcsc::PlayerCont & opps_check = state.opponents();
        for ( rcsc::PlayerCont::const_iterator o = opps_check.begin();
              o != opps_check.end(); ++o )
        {
            if ( o->pos().dist( state.ball().pos() ) < 5.0 )
            {
                under_pressure = true;
                break;
            }
        }
        if ( ! under_pressure && state.ball().pos().x < -10.0 )
        {
            point -= ( -10.0 - state.ball().pos().x ) * 1.5;
        }
    }

    // Reward score when near opponent goal
    // 中文：接近对方球门时的奖励分
    point += std::max( 0.0,
                       40.0 - ServerParam::i().theirTeamGoalPos().dist( state.ball().pos() ) );

    // v12.3b A2: Penalty area entry bonus
    // 中文：v12.3b A2: 禁区进入奖励
    {
        // 中文：合规化——对方禁区归属用 Rect2D::contains 替代线常量+halfwidth 比较（语义等价，+5m 分支用 contains(p,5.0) 四边外扩）
        if ( SP.theirPenaltyArea().contains( state.ball().pos() ) )
        {
            point += 80.0;
            // 中文：球进对方禁区 +80
        }
        else if ( SP.theirPenaltyArea().contains( state.ball().pos(), 5.0 ) )
        {
            point += 30.0;
            // 中文：禁区前沿 5m +30
        }
    }

    // Penalty for being in our own defensive third (suppress back-pass
    // 中文：处于本方防守三区的惩罚（抑制回传
    // behavior that keeps ball in our half)
    // 中文：导致球滞留我方半场的行为）
    // Fix: was *1.5/m which STACKED with the conditional back-pass penalty
    // above (also 1.5/m) for x<-25 → 3.0/m total, crushing every sane back
    // pass. Reduced to a mild always-on pressure so teams under press can
    // still keep possession in the back third.
    // 中文：修复：原 1.5/m 与上方条件化回传惩罚（同为 1.5/m）在 x<-25 叠加成
    // 3.0/m，压死一切合理回传。降为温和的全时惩罚，被紧逼时后场仍可持球。
    if ( state.ball().pos().x < -25.0 )
    {
        point -= ( -25.0 - state.ball().pos().x ) * 0.5;
    }

#ifdef DEBUG_PRINT
    dlog.addText( Logger::ACTION_CHAIN,
                  "(eval) ball pos (%f, %f)",
                  state.ball().pos().x, state.ball().pos().y );

    dlog.addText( Logger::ACTION_CHAIN,
                  "(eval) initial value (%f)", point );
#endif

    //
    // Add score for 'can-shoot / free near the offside line'
    // 中文：对“可射门 / 越位线附近自由状态”加分
    //
    // Optimization: use state.theirPlayers() (returns const ref, no
    // 中文：优化：改用 state.theirPlayers()（返回常量引用，无
    // Heap allocation, no container copy), replacing
    // 中文：堆分配、无容器拷贝），取代
    // state.getPlayerCont( new OpponentOrUnknownPlayerPredicate( state.ourSide() ) )
    // The latter allocates a predicate object and copies all opponents into a new
    // 中文：后者会分配一个谓词对象，并将所有对手拷贝进一个新
    // Container (invoked on every call, up to 500 times per cycle).
    // 中文：容器（每次调用都会，单周期可达 500 次）。
    // theirPlayers() returns the exact type can_shoot_from expects
    // 中文：theirPlayers() 返回 can_shoot_from 期望的确切类型
    // (const AbstractPlayerCont &), and more accurately: it only contains
    // 中文：(const AbstractPlayerCont &)，且更准确：它仅包含
    // Confirmed opponent, not an "unknown" player.
    // 中文：已确认的对手，而非“unknown”球员。
    //
    if ( FieldAnalyzer::can_shoot_from
         ( holder->unum() == state.self().unum(),
           holder->pos(),
           state.theirPlayers(),
           VALID_PLAYER_THRESHOLD ) )
    {
        point += 1.0e+6;
#ifdef DEBUG_PRINT
        dlog.addText( Logger::ACTION_CHAIN,
                      "(eval) bonus for goal %f (%f)", 1.0e+6, point );
#endif

        if ( holder_unum == state.self().unum() )
        {
            point += 5.0e+5;
#ifdef DEBUG_PRINT
            dlog.addText( Logger::ACTION_CHAIN,
                          "(eval) bonus for goal self %f (%f)", 5.0e+5, point );
#endif
        }
    }

    // v12.3a S5: Heavy penalty for states far from goal (prevent wasted long shots)
    // 中文：v12.3a S5: 远离球门的状态重罚（防止废远射被选中）
    // If ball is >22m from opponent goal, penalize progressively
    // 中文：球距对方球门 >22m 时递进惩罚
    // Fix: was *50/m — a back-third state lost ~2000-4000 points and swamped
    // every other term, making the team refuse safe possession anywhere in
    // its own half. 8/m keeps long shots unattractive without banning
    // build-up play.
    // 中文：修复：原 50/m —— 后场状态直接被扣掉数千分、淹没其他所有项，
    // 球队在本方半场拒绝一切安全持球。8/m 仍能抑制废远射，但不再禁止
    // 正常的由守转攻。
    {
        const double dist_to_opp_goal = state.ball().pos().dist(
            ServerParam::i().theirTeamGoalPos() );
        // A2: shot-distance threshold. Default build uses the constant 22.0
        // (identical behavior); with FM_ENABLE_OPPONENT_ADAPTATION the
        // engine drives it (default 22 / last-10-min +5 / trailing +3).
        // 中文：A2：射门距离门槛。默认构建用常量 22.0（行为不变）；
        // 开宏后由引擎驱动（默认 22 / 末 10 分钟 +5 / 落后 +3）。
#ifdef FM_ENABLE_OPPONENT_ADAPTATION
        const double shoot_thr = ParamEngine::instance().current().shoot_distance;
#else
        const double shoot_thr = 22.0;
#endif
        if ( dist_to_opp_goal > shoot_thr )
        {
            point -= ( dist_to_opp_goal - shoot_thr ) * 8.0;
        }
    }

    //
    // 3 support-structure score: bonus if nearby teammate has a suitable tactical role (weighted by role)
    // 中文：③ 支援结构分：附近有「合适战术角色」的队友则加分（按角色加权）
    // Support structure: reward nearby teammates
    // 中文：支援结构：奖励附近有队友
    // Real tactical role (via TacticalContext, not hardcoded number ranges)
    // 中文：真实战术角色（经由 TacticalContext，而非硬编码的号码区间）
    //
    {
        double support_value = 0.0;
        const PredictPlayerPtrCont & our_players = state.ourPlayers();
        for ( size_t i = 0; i < our_players.size(); ++i )
        {
            if ( our_players[i]->unum() == holder_unum ) continue;
            if ( our_players[i]->unum() == 1 ) continue;
            // skip goalie
            // 中文：跳过门将

            const double dist = our_players[i]->pos().dist( holder->pos() );
            if ( dist >= 15.0 ) continue;

            const int mate_unum = our_players[i]->unum();
            const TacticalRole mate_role
                = ( mate_unum >= 1 && mate_unum <= 11 )
                  ? ActionChainGraph::S_teammate_roles[mate_unum]
                  : TACTICAL_NONE;

            // Role's perceived support weight — higher means a more valuable pass target
            // 中文：角色感知的支援权重——越高代表越有价值的传球目标
            switch ( mate_role )
            {
            case TACTICAL_FINISH:
                // Most threatening: in scoring position with clear pass lane
                // 中文：最具威胁：处于得分位置、传球线路清晰
                support_value += 3.0;
                break;

            case TACTICAL_RUNNER:
            case TACTICAL_OVERLAP:
                // Dynamic runner pulling open a gap -- great forward pass target
                // 中文：动态插跑者拉开空当——极佳的前向传球目标
                support_value += 2.5;
                break;

            case TACTICAL_SUPPORT:
                // Active passing options, helps build up attack
                // 中文：活跃的传球选项，利于组织进攻
                support_value += 2.0;
                break;

            case TACTICAL_PRESSER:
            case TACTICAL_BALL_CHASER:
                // Pressing defenders -- they are already pinned,
                // 中文：前压的防守球员——他们已被牵制，
                // Passing to them would break their press
                // 中文：传给他们会破坏其逼抢
                support_value += 0.5;
                break;

            case TACTICAL_COVER:
            case TACTICAL_MARK:
                // Trailing defender - poor pass target (should pass back)
                // 中文：拖后的后卫——糟糕的传球目标（应回传）
                support_value += 0.3;
                break;

            case TACTICAL_HOLD_POSITION:
            case TACTICAL_NONE:
            default:
                // Neutral / unassigned -- fallback weight for positioning
                // 中文：中性 / 未分配——位置兜底的权重
                // Weight by distance: nearer = slightly better option
                // 中文：按距离加权：越近 = 略优的选项
                support_value += ( 15.0 - dist ) / 15.0 * 1.0
                                 + std::max( 0.0, 0.5 );
                break;
            }
        }
        // Phase P2（球权保持专项第二步，2026-08-23）：2.0 → 4.0。
        // P1 批实证：丢球时球速中位 1.89（球在飞行途中）= 球权主要丢失在传球
        // 线路被拦截，且前向权重(3-6/米)使"孤立但更靠前"的落点总能胜出。
        // 提升支援结构权重让"有人接应的落点"能竞争过"多推进 5-10m 的孤立落点"。
        // v12.3b 曾因 5.0 导致回传泛滥而降至 2.0——当时前向权重尚未升级到 6x，
        // 现在前向压力更强，4.0 是安全中间值；若控球率升但球x停滞(<0)则回退。
        // 中文：Phase P2: support multiplier 2.0->4.0 — make supported targets
        // competitive vs isolated-but-advanced targets (interception source).
        point += support_value * 4.0;

        // Isolation penalty
        // 中文：孤立惩罚
        if ( support_value < 1.0 )
        {
            point -= 10.0;
        }

#ifdef DEBUG_PRINT
        dlog.addText( Logger::ACTION_CHAIN,
                      "(eval) support: weighted=%.1f bonus=%.1f (%.1f)",
                      support_value, support_value * 2.0, point );
#endif
    }

    //
    // 4 forward passing-lane score: bonus if teammate is forward and passing lane unobstructed
    // 中文：④ 前向传球通道分：队友处于前向、且传球线路无对手封堵则加分
    // Forward pass-line quality: reward teammates in advanced positions
    // 中文：前向传球线路质量：奖励处于靠前位置的队友
    // and the passing lane from the ball holder to them is clear
    // 中文：且从持球者到他们的传球线路畅通
    //
    // Optimization: hoist opponent ref outside teammate loop and add
    // 中文：优化：将对手引用提升到队友循环之外，并加入
    // Squared-distance pre-filter to drop opponents far from pass lane
    // 中文：平方距离预筛，使远离传球线路的对手
    // Skipped before the costly geometric projection. (old code)
    // 中文：在昂贵的几何投影之前被跳过。旧代码
    // Fetch state.opponents() once per teammate inside the inner block
    // 中文：在内部块中为每个队友都获取一次 state.opponents()
    // And unconditionally do full projection for all 11 opponents.
    // 中文：并对全部 11 名对手无条件执行完整投影。
    //
    {
        const Vector2D goal = ServerParam::i().theirTeamGoalPos();
        const Vector2D holder_pos = holder->pos();
        const Vector2D to_goal = ( goal - holder_pos );
        const double to_goal_len = to_goal.r();

        if ( to_goal_len > 1.0 )
        {
            const Vector2D goal_dir = to_goal / to_goal_len;

            // Hoist opponent reference outside teammate loop — this is a
            // 中文：将对手引用提升到队友循环之外——这是一个
            // Constant reference, so no copy; fetching once avoids
            // 中文：常量引用，因此不产生拷贝，但一次性获取可避免
            // Redundant method call.
            // 中文：重复的方法调用。
            const rcsc::PlayerCont & opps = state.opponents();

            const PredictPlayerPtrCont & our_players = state.ourPlayers();
            for ( size_t i = 0; i < our_players.size(); ++i )
            {
                if ( our_players[i]->unum() == holder_unum ) continue;
                if ( our_players[i]->unum() == 1 ) continue;

                const Vector2D mate_pos = our_players[i]->pos();
                const Vector2D to_mate = mate_pos - holder_pos;
                const double mate_dist = to_mate.r();

                if ( mate_dist < 5.0 || mate_dist > 30.0 ) continue;

                // Check forwardness: dot product with goal direction
                // 中文：检查前向性：与球门方向做点积
                const double dot = ( to_mate.x * goal_dir.x + to_mate.y * goal_dir.y )
                                   / mate_dist;

                if ( dot > 0.5 && mate_pos.x > holder_pos.x + 3.0 )
                {
                    // Forward pass line: check if blocked by opponents
                    // 中文：前向传球线路：检查是否被对手封堵
                    bool lane_clear = true;
                    const Vector2D lane_dir = to_mate / mate_dist;

                    // Pre-filter threshold: opponent only if...
                    // 中文：预筛阈值：对手只有处于
                    // Can block the line only within (mate_dist + 3.0) of ball holder.
                    // 中文：距持球者 (mate_dist + 3.0) 范围内才能封堵线路。
                    const double lane_block_dist = mate_dist + 3.0;
                    const double lane_block_dist2 = lane_block_dist * lane_block_dist;

                    for ( rcsc::PlayerCont::const_iterator o = opps.begin();
                          o != opps.end(); ++o )
                    {
                        const Vector2D to_opp = o->pos() - holder_pos;

                        // Squared-distance pre-filter: skip overly distant opponents
                        // 中文：平方距离预筛：跳过过远的对手
                        // Make it unable to be on the pass line (avoid for most opponents
                        // 中文：使其无法处于传球线路中（避免对大多数对手
                        // Execute projection calculation).
                        // 中文：执行投影计算）。
                        if ( to_opp.r2() > lane_block_dist2 ) continue;

                        const double proj = to_opp.x * lane_dir.x + to_opp.y * lane_dir.y;

                        if ( proj > 0.0 && proj < mate_dist )
                        {
                            // Opponent lies between the ball holder and a teammate, on that lane
                            // 中文：对手位于持球者与队友之间、处于该线路上
                            const Vector2D closest_on_lane = holder_pos + lane_dir * proj;
                            if ( closest_on_lane.dist( o->pos() ) < 3.0 )
                            {
                                lane_clear = false;
                                break;
                            }
                        }
                    }

                    if ( lane_clear )
                    {
                        point += 8.0 * dot;
                        // v5.1: was 3.0, stronger forward lane reward
                        // 中文：v5.1：原为 3.0，更强的前向通道奖励
                    }
                }
            }
        }
    }

    //
    // 5 opponent-pressure penalty: penalize if ball holder surrounded by multiple opponents (<8m)
    // 中文：⑤ 对手压迫惩罚：持球者被多名对手(<8m)包围则减分
    // Opponent pressure: penalize positions surrounded by opponents
    // 中文：对手压迫：惩罚被对手包围的位置
    //
    {
        int nearby_opps = 0;
        const rcsc::PlayerCont & opps = state.opponents();
        for ( rcsc::PlayerCont::const_iterator o = opps.begin();
              o != opps.end(); ++o )
        {
            if ( o->pos().dist( holder->pos() ) < 8.0 )
            {
                ++nearby_opps;
            }
        }
        point -= nearby_opps * 3.0;

#ifdef DEBUG_PRINT
        dlog.addText( Logger::ACTION_CHAIN,
                      "(eval) pressure: nearby_opps=%d penalty=%.1f (%.1f)",
                      nearby_opps, nearby_opps * 3.0, point );
#endif
    }

    //
    // 6 ball-holder tactical-role bias: weight by ActionChainGraph::S_current_holder_role
    // 中文：⑥ 持球者战术角色偏好：按 ActionChainGraph::S_current_holder_role 做倾向加权
    // Role's perceived score adjustment
    // 中文：角色感知的评分调整
    // Read the ball holder's tactical role from ActionChainGraph static member
    // 中文：从 ActionChainGraph 的静态成员读取持球者的战术角色
    // And apply scoring bias so ActionChain prefers
    // 中文：并施加评分偏向，使动作链偏好
    // Action consistent with the ball holder's role.
    // 中文：与持球者角色一致的动作。
    //
    {
        const TacticalRole role = ActionChainGraph::S_current_holder_role;

        switch ( role )
        {
        case TACTICAL_FINISH:
            // finisher: drive ball deeper
            // 中文：终结者：强化球深入
            // State in attacking third (close to goal). Encourage shooting or
            // 中文：进攻三区（贴近球门）的状态。鼓励射门或
            // break into box instead of passing back
            // 中文：突入禁区，而非回传倒脚。
            if ( state.ball().pos().x > 30.0 )
            {
                point += 5.0;
            }
            break;

        case TACTICAL_RUNNER:
            // Insert runner: reinforce when ball clearly held
            // 中文：插跑者：强化球已明显
            // state: leave current ball holder's position (encourage)
            // 中文：离开当前持球者位置的状态。鼓励
            // Dribble/pass forward rather than laterally/safely.
            // 中文：前向带球/传球，而非横向/安全传导。
            point += std::max( 0.0, state.ball().pos().x - holder->pos().x ) * 0.5;
            break;

        case TACTICAL_SUPPORT:
            // Supporter: reinforce state with multiple nearby teammates
            // 中文：支援者：强化有多名附近队友的状态
            // (safe passing network); favors possession over
            // 中文：（安全的传球网络）。鼓励控球而非
            // Risky long pass.
            // 中文：冒险的长传。
            {
                const PredictPlayerPtrCont & our_players = state.ourPlayers();
                int nearby_mates = 0;
                for ( size_t i = 0; i < our_players.size(); ++i )
                {
                    if ( our_players[i]->unum() == holder_unum ) continue;
                    if ( our_players[i]->unum() == 1 ) continue;
                    if ( our_players[i]->pos().dist( state.ball().pos() ) < 12.0 )
                    {
                        ++nearby_mates;
                    }
                }
                point += nearby_mates * 1.5;
            }
            break;

        case TACTICAL_HOLD_POSITION:
            // Conservative: slight penalty for high-risk positions
            // 中文：保守者：对高风险位置轻微惩罚
            // (ball deep in our half, surrounded by opponents). Encourage
            // 中文：（球深陷本方半场且被对手包围）。鼓励
            // Clear safely instead of riskily dribbling out from the back.
            // 中文：安全解围，而非从后场冒险带球。
            if ( state.ball().pos().x < -20.0 )
            {
                const rcsc::PlayerCont & opps = state.opponents();
                for ( rcsc::PlayerCont::const_iterator o = opps.begin();
                      o != opps.end(); ++o )
                {
                    if ( o->pos().dist( state.ball().pos() ) < 5.0 )
                    {
                        point -= 3.0;
                        break;
                    }
                }
            }
            break;

        default:
            // TACTICAL_NONE、TACTICAL_BALL_CHASER、TACTICAL_PRESSER、
            // TACTICAL_COVER、TACTICAL_OVERLAP、TACTICAL_MARK：
            // No role-specific adjustment - use base scoring
            // 中文：无角色专属调整——使用基础评分。
            break;
        }
    }

    return point;
}
