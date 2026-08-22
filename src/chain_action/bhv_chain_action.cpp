// -*-c++-*-

/*
 *Copyright:

 Copyright (C) Hiroki SHIMORA, Hidehisa AKIYAMA

 This code is free software; you can redistribute it and/or
 modify it under the terms of the GNU Lesser General Public
 License as published by the Free Software Foundation; either
 version 2.1 of the License, or (at your option) any later version.

 This library is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 Lesser General Public License for more details.

 You should have received a copy of the GNU Lesser General Public
 License along with this library; if not, write to the Free Software
 Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA

 *EndCopyright:
 */

/*
 * 文件：bhv_chain_action.cpp
 * 所属子系统：chain_action（动作链决策系统）中的具体行为入口（顶层决策执行）
 * 作用：实现 Bhv_ChainAction，是动作链决策的"执行器"。它读取由 ActionChainGraph
 *       算出的最优动作链（M_chain_graph），根据第一步动作类别（射门/带球/护球/
 *       传球/跑位/无动作）分发到对应的具体执行体去实际执行，并安排颈部视角。
 * 关键类：
 *   - Bhv_ChainAction：决策执行行为体
 *   - IntentionTurnTo：转向意图（SoccerIntention），在带球前先把身体转向前方，
 *     并在数周期内持续尝试转身的"意图"对象
 * 关键设计点：
 *   - 去中心化：所有判断基于本地 wm，动作链来自本地已算好的 ActionChainHolder。
 *   - doTurnToForward 负责"先把身体转向进攻方向"的预处理；若身旁有对手则放弃转身。
 *   - getKeepBallVel 用于在转身同时为"护住球"计算一个安全的出球速度方向。
 */

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "bhv_chain_action.h"

#include "action_chain_holder.h"
#include "action_chain_graph.h"
#include "action_state_pair.h"
#include "field_analyzer.h"

#include "bhv_pass_kick_find_receiver.h"
#include "bhv_normal_dribble.h"
#include "body_force_shoot.h"
#include "bhv_strict_check_shoot.h"
// v5.1: goal-aware shot selection
// 中文：v5.1：基于球门位置的射门选择

#include "neck_turn_to_receiver.h"

#include <rcsc/action/bhv_scan_field.h>
#include <rcsc/action/body_clear_ball.h>
#include <rcsc/action/body_go_to_point.h>
#include <rcsc/action/body_hold_ball.h>
#include <rcsc/action/body_pass.h>
#include <rcsc/action/body_turn_to_point.h>
#include <rcsc/action/neck_scan_field.h>
#include <rcsc/action/neck_turn_to_ball.h>
#include <rcsc/action/neck_turn_to_goalie_or_scan.h>

#include <rcsc/action/kick_table.h>

#include <rcsc/player/intercept_table.h>
#include <rcsc/player/soccer_intention.h>
#include <rcsc/player/player_agent.h>
#include <rcsc/common/server_param.h>
#include <rcsc/common/logger.h>

using namespace rcsc;

namespace {

// Turn intent: before dribble/protect ball, turn body to attack direction and keep attempting turn over cycles.
// 中文：转向意图：在带球/护球前，把身体转向进攻方向，并在若干周期内持续尝试转身的意图对象。
class IntentionTurnTo
    : public SoccerIntention {
private:
    int M_step;
    Vector2D M_target_point;

public:

    IntentionTurnTo( const Vector2D & target_point )
        : M_step( 0 ),
          M_target_point( target_point )
      { }

    bool finished( const PlayerAgent * agent );

    bool execute( PlayerAgent * agent );

private:

};

/*-------------------------------------------------------------------*/
/*!
 * 功能：判断转向意图是否已完成（可结束）。
 * 参数：agent - 球员智能体
 * 返回：true 表示意图结束（已达到步数上限、失去球权、出现可踢球对手或下一步不可踢球）。
 * 关键步骤：累计步数达 2 即结束；若不可踢球、存在可踢球对手、对手 1 步内可达、
 *           或执行转身后下一步将失去对球的控制，则提前结束意图。
 */
bool
IntentionTurnTo::finished( const PlayerAgent * agent )
{
    ++M_step;

    dlog.addText( Logger::TEAM,
                  __FILE__": (finished) step=%d",
                  M_step );

    if ( M_step >= 2 )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (finished) time over" );
        return true;
    }

    const WorldModel & wm = agent->world();

    //
    // Check if still in control (kickable)
    // 中文：检查是否仍可控球（可踢球）
    //

    if ( ! wm.self().isKickable() )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (finished) no kickable" );
        return true;
    }

    //
    // Check for nearby kickable opponent
    // 中文：检查附近是否存在可踢球对手
    //

    if ( wm.existKickableOpponent() )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (finished) exist kickable opponent" );
        return true;
    }

    if ( wm.interceptTable()->opponentReachCycle() <= 1 )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (finished) opponent may be kickable" );
        return true;
    }

    //
    // Check if still kickable on "next step" (turning may lose ball)
    // 中文：检查"下一步"是否仍可踢球（转身会否导致失球）
    //

    double kickable2 = std::pow( wm.self().playerType().kickableArea()
                                 - wm.self().vel().r() * ServerParam::i().playerRand()
                                 - wm.ball().vel().r() * ServerParam::i().ballRand()
                                 - 0.15,
                                 2 );
    Vector2D self_next = wm.self().pos() + wm.self().vel();
    Vector2D ball_next = wm.ball().pos() + wm.ball().vel();

    if ( self_next.dist2( ball_next ) > kickable2 )
    {
        // if turning, next step cannot kick ball (lose control)
        // 中文：若执行转身，则下一步将不可踢球（失去对球的控制）
        dlog.addText( Logger::TEAM,
                      __FILE__": (finished) unkickable at next cycle" );
        return true;
    }

    return false;
}

/*-------------------------------------------------------------------*/
/*!
 * 功能：执行一次转向意图：把身体转向目标点并扫描全场。
 * 参数：agent - 球员智能体
 * 返回：true（持续生效）。
 */
bool
IntentionTurnTo::execute( PlayerAgent * agent )
{
    dlog.addText( Logger::TEAM,
                  __FILE__": (intention) facePoint=(%.1f %.1f)",
                  M_target_point.x, M_target_point.y );
    agent->debugClient().addMessage( "IntentionTurnToForward" );

    Body_TurnToPoint( M_target_point ).execute( agent );
    agent->setNeckAction( new Neck_ScanField() );

    return true;
}

}

/*-------------------------------------------------------------------*/
/*!
 * 构造函数（1）：用外部传入的动作链图构造 Bhv_ChainAction。
 * 参数：chain_graph - 已计算好的动作链图（引用持有）。
 */
Bhv_ChainAction::Bhv_ChainAction( const ActionChainGraph & chain_graph )
    : M_chain_graph( chain_graph )
{

}

/*-------------------------------------------------------------------*/
/*!
 * 构造函数（2）：无参构造，从 ActionChainHolder 单例获取本周期算好的动作链图。
 * 说明：仅读取"本机已计算结果"，不违反去中心化架构。
 */
Bhv_ChainAction::Bhv_ChainAction()
    : M_chain_graph( ActionChainHolder::i().graph() )
{

}

/*-------------------------------------------------------------------*/
/*!
 * 功能：执行动作链决策。读取最优动作链第一步，按动作类别分发到具体执行体。
 * 参数：agent - 球员智能体
 * 返回：true 表示已成功发起对应动作；false 表示未执行或被取消。
 * 关键步骤：
 *   1) 先做 doTurnToForward 预处理（转向进攻方向），成功则结束。
 *   2) 取第一步动作的类别，分别处理 Shoot（强行射门）、Dribble（普通带球）、
 *      Hold（护球/解围）、Pass（传球找接球者）、Move（跑位）、NoAction。
 *   3) 每种动作都安排好对应的颈部视角，并通过 debug 客户端发送整条链用于观测。
 */
bool
Bhv_ChainAction::execute( PlayerAgent * agent )
{
    dlog.addText( Logger::TEAM,
                  __FILE__": Bhv_ChainAction" );

    if ( doTurnToForward( agent ) )
    {
        return true;
    }

    const ServerParam & SP = ServerParam::i();
    const WorldModel & wm = agent->world();

    // === Phase 3c（综合诊断 2026-08-07）: 遇压强制出球 PRESSURE_ESCAPE（恢复） ===
    // 该块在 26.8.5「策略回退」中被误删。日志实证：无遇压出球时被围球员
    // 原地持球被断，控球率从 60% 崩到 32%。恢复 v13 收紧版：仅最近对手 2m 内
    // （即将被断）才强制出球，避免一被压就浪传破坏组织。
    // 中文：Phase 3c: restore PRESSURE_ESCAPE (tightened v13 variant deleted
    // in the 26.8.5 rollback). Fire only when an opponent is within 2m.
    {
        int nearby_opps = 0;
        double nearest_opp_dist = 100.0;
        for ( const auto & opp : wm.opponentsFromBall() )
        {
            const double d = opp->distFromBall();
            if ( d < 8.0 ) ++nearby_opps;
            if ( d < nearest_opp_dist ) nearest_opp_dist = d;
        }

        // Fix: added the PlayOn guard the sibling branches (Hold/Dribble) have
        // — set-play kickers (kick-in/free-kick/goal-kick callers of this
        // behavior) were bypassing their set-play tactics whenever an opponent
        // legally stood within 2m.
        // 中文：修复：补上 Hold/Dribble 分支都有的 PlayOn 守卫 —— 定位球开球
        // 路径下对手合法站位 2m 内时会绕过定位球战术直接出球。
        // Phase P1（球权保持专项第一步，2026-08-22 日志分析三）：
        // 第9场自然实验证明控球≥36%的窗口零失球（其余窗口10-27%控球），
        // 遇压出球提前 2.0→2.5m，减少"被贴死才仓促出球"的失败率。
        // 单变量批：只改这一个数，KPI 盯控球率 25%→32%。
        // 中文：Phase P1: possession-retention step 1 — escape trigger 2.0->2.5m.
        if ( nearest_opp_dist < 2.5
             && wm.gameMode().type() == GameMode::PlayOn )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": PRESSURE_ESCAPE opps=%d nearest=%.1f",
                          nearby_opps, nearest_opp_dist );
            agent->debugClient().addMessage( "Chain_PressureEscape" );

            if ( Body_Pass().execute( agent ) )
            {
                agent->setNeckAction( new Neck_TurnToBall() );
                return true;
            }
            Body_ClearBall().execute( agent );
            agent->setNeckAction( new Neck_TurnToBall() );
            return true;
        }
    }

    const CooperativeAction & first_action = M_chain_graph.getFirstAction();

    ActionChainGraph::debug_send_chain( agent, M_chain_graph.getAllChain() );

    const Vector2D goal_pos = SP.theirTeamGoalPos();
    agent->setNeckAction( new Neck_TurnToReceiver( M_chain_graph ) );

    switch ( first_action.category() ) {
    case CooperativeAction::Shoot:
        {
            dlog.addText( Logger::TEAM,
                          __FILE__" (Bhv_ChainAction) shoot" );
            // v5.1: Bhv_StrictCheckShoot — goalie-aware, picks optimal shot direction
            // 中文：v5.1: Bhv_StrictCheckShoot — 感知门将位置，选最优射门方向
            if ( Bhv_StrictCheckShoot().execute( agent ) )
            {
                agent->setNeckAction( new Neck_TurnToGoalieOrScan() );
                return true;
            }

            break;
        }

    case CooperativeAction::Dribble:
        {
            if ( wm.gameMode().type() != GameMode::PlayOn
                 && ! wm.gameMode().isPenaltyKickMode() )
            {
                agent->debugClient().addMessage( "CancelChainDribble" );
                dlog.addText( Logger::TEAM,
                              __FILE__" (Bhv_ChainAction) cancel dribble" );
                return false;
            }

            const Vector2D & dribble_target = first_action.targetPoint();

            dlog.addText( Logger::TEAM,
                          __FILE__" (Bhv_ChainAction) dribble target=(%.1f %.1f)",
                          dribble_target.x, dribble_target.y );

            NeckAction::Ptr neck;
            double goal_dist = goal_pos.dist( dribble_target );
            if ( goal_dist < 18.0 )
            {
                int count_thr = 0;
                if ( goal_dist < 13.0 )
                {
                    count_thr = -1;
                }
                agent->debugClient().addMessage( "ChainDribble:LookGoalie" );
                neck = NeckAction::Ptr( new Neck_TurnToGoalieOrScan( count_thr ) );
            }

            if ( Bhv_NormalDribble( first_action, neck ).execute( agent ) )
            {
                return true;
            }
            break;
        }

    case CooperativeAction::Hold:
        {
            if ( wm.gameMode().type() != GameMode::PlayOn )
            {
                agent->debugClient().addMessage( "CancelChainHold" );
                dlog.addText( Logger::TEAM,
                              __FILE__" (Bhv_ChainAction) cancel hold" );
                return false;
            }

            if ( wm.ball().pos().x < -SP.pitchHalfLength() + 8.0
                 && wm.ball().pos().absY() < SP.goalHalfWidth() + 1.0 )
            {
                agent->debugClient().addMessage( "ChainHold:Clear" );
                dlog.addText( Logger::TEAM,
                              __FILE__" (Bhv_ChainAction) cancel hold. clear ball" );
                Body_ClearBall().execute( agent );
                agent->setNeckAction( new Neck_ScanField() );
                return true;
            }

            agent->debugClient().addMessage( "hold" );
            dlog.addText( Logger::TEAM,
                          __FILE__" (Bhv_ChainAction) hold" );

            Body_HoldBall().execute( agent );
            agent->setNeckAction( new Neck_ScanField() );
            return true;
            break;
        }

    case CooperativeAction::Pass:
        {
            dlog.addText( Logger::TEAM,
                          __FILE__" (Bhv_ChainAction) pass" );
            Bhv_PassKickFindReceiver( M_chain_graph ).execute( agent );
            return true;
            break;
        }

    case CooperativeAction::Move:
        {
            dlog.addText( Logger::TEAM,
                          __FILE__" (Bhv_ChainAction) move" );

            if ( Body_GoToPoint( first_action.targetPoint(),
                                 1.0,
                                 SP.maxDashPower() ).execute( agent ) )
            {
                agent->setNeckAction( new Neck_ScanField() );
                return true;
            }

            break;
        }

    case CooperativeAction::NoAction:
        {
            dlog.addText( Logger::TEAM,
                          __FILE__" (Bhv_ChainAction) no action" );

            return true;
            break;
        }

    default:
        dlog.addText( Logger::TEAM,
                      __FILE__" (Bhv_ChainAction) invalid category" );
        break;
    }

    return false;
}


/*-------------------------------------------------------------------*/
/*!
 * 功能：在带球/护球前，先把身体转向进攻方向（前方），并尽量护住球。
 * 参数：agent - 球员智能体
 * 返回：true 表示已执行转向（或带护球踢）；false 表示无需/无法转向。
 * 关键步骤：
 *   1) 仅在 PlayOn 下尝试；若身体已大致朝前则不转。
 *   2) 若身旁对手过近（dist < opponent_dist_thr）则放弃转身。
 *   3) 否则：若下一步仍可踢球则直接转身；否则计算一个"护球出球速度"
 *      (getKeepBallVel)，用一次轻踢把球带到前方，并注册 IntentionTurnTo 意图
 *      以便在后续周期继续完成转身。
 */
bool
Bhv_ChainAction::doTurnToForward( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();

    if ( wm.gameMode().type() != GameMode::PlayOn )
    {
        return false;
    }

    Vector2D face_point( 42.0, 0.0 );

    const double body_angle_diff = ( ( face_point - wm.self().pos() ).th() - wm.self().body() ).abs();
    if ( body_angle_diff < 110.0 )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__" (doTurnToForward) already facing the forward direction. angle_diff=%.1f",
                      body_angle_diff );
        return false;
    }

    dlog.addText( Logger::TEAM,
                  __FILE__" (doTurnToForward) angle_diff=%.1f. try turn",
                  body_angle_diff );

    // const double opponent_dist_thr = ( wm.self().pos().x > ServerParam::i().theirPenaltyAreaLineX() - 2.0
    //                                    && wm.self().pos().absY() > ServerParam::i().goalHalfWidth()
    //                                    ? 2.7
    //                                    : 4.0 );
    const double opponent_dist_thr = 4.0;

    const PlayerPtrCont::const_iterator o_end = wm.opponentsFromSelf().end();
    for ( PlayerPtrCont::const_iterator o = wm.opponentsFromSelf().begin();
          o != o_end;
          ++o )
    {
        double dist = (*o)->distFromSelf();
        dist -= bound( 0, (*o)->posCount(), 3 ) * (*o)->playerTypePtr()->realSpeedMax();

        if ( dist < opponent_dist_thr )
        {
            dlog.addText( Logger::TEAM,
                      __FILE__" (doTurnToForward) exist opponent" );
            return false;
        }

        if ( dist > 10.0 )
        {
            break;
        }
    }

    // TODO: find the best scan target angle
    // 中文：TODO: 寻找最佳的扫描目标角度
    face_point.y = wm.self().pos().y * 0.5;


    double kickable2 = std::pow( wm.self().playerType().kickableArea()
                                 - wm.self().vel().r() * ServerParam::i().playerRand()
                                 - wm.ball().vel().r() * ServerParam::i().ballRand()
                                 - 0.2,
                                 2 );
    Vector2D self_next = wm.self().pos() + wm.self().vel();
    Vector2D ball_next = wm.ball().pos() + wm.ball().vel();

    if ( self_next.dist2( ball_next ) < kickable2 )
    {
        Body_TurnToPoint( face_point ).execute( agent );
        agent->setNeckAction( new Neck_ScanField() );
        return true;
    }


    Vector2D ball_vel = getKeepBallVel( agent->world() );

    if ( ! ball_vel.isValid() )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (doKeepBall) no candidate." );

        return false;
    }

    //
    // Execute first ball-protection kick (nudge ball forward)
    // 中文：执行第一次护球踢（把球轻拨到前方）
    //

    Vector2D kick_accel = ball_vel - wm.ball().vel();
    double kick_power = kick_accel.r() / wm.self().kickRate();
    AngleDeg kick_angle = kick_accel.th() - wm.self().body();

    dlog.addText( Logger::TEAM,
                  __FILE__": (doTurnToForward) "
                  " ballVel=(%.2f %.2f)"
                  " kickPower=%.1f kickAngle=%.1f",
                  ball_vel.x, ball_vel.y,
                  kick_power,
                  kick_angle.degree() );

    if ( kick_power > ServerParam::i().maxPower() )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (doTurnToForward) over kick power" );
        Body_HoldBall( true,
                       face_point ).execute( agent );
        agent->setNeckAction( new Neck_ScanField() );
    }
    else
    {
        agent->doKick( kick_power, kick_angle );
        agent->setNeckAction( new Neck_ScanField() );
    }

    agent->debugClient().addMessage( "Chain:Turn:Keep" );
    agent->debugClient().setTarget( face_point );

    //
    // Register turn intent (keep completing turn in later cycles)
    // 中文：注册转向意图（后续周期继续完成转身）
    //

    dlog.addText( Logger::TEAM,
                  __FILE__": (doTurnToFoward) register intention" );
    agent->setIntention( new IntentionTurnTo( face_point ) );

    return true;
}

/*-------------------------------------------------------------------*/
/*!
 * 功能：为"护球转向"计算一个安全的出球速度方向，使球被轻轻拨到自身前方、
 *       同时尽量远离对手的可达范围。
 * 参数：wm - 本地世界模型
 * 返回：最佳出球速度向量（无效则表示无可行解）。
 * 关键步骤：在 12 个角度上枚举"保持点"，检查出球是否可达、是否会与自身碰撞，
 *           并评估对手到达该点的最少步数，选取能最大化对手到达步数的出球方向。
 */
Vector2D
Bhv_ChainAction::getKeepBallVel( const WorldModel & wm )
{
    static GameTime s_update_time( 0, 0 );
    static Vector2D s_best_ball_vel( 0.0, 0.0 );

    if ( s_update_time == wm.time() )
    {
        return s_best_ball_vel;
    }
    s_update_time = wm.time();

    //
    //
    //

    const int ANGLE_DIVS = 12;

    const ServerParam & SP = ServerParam::i();
    const PlayerType & ptype = wm.self().playerType();
    const double collide_dist2 = std::pow( ptype.playerSize()
                                           + SP.ballSize(),
                                           2 );
    const double keep_dist = ptype.playerSize()
        + ptype.kickableMargin() * 0.5
        + ServerParam::i().ballSize();

    const Vector2D next_self_pos
        = wm.self().pos() + wm.self().vel();
    const Vector2D next2_self_pos
        = next_self_pos
        + wm.self().vel() * ptype.playerDecay();

    //
    // Generate 'ball-protection hold point' candidates (ring in front of self)
    // 中文：生成"护球保持点"候选（围绕自身前方一圈）
    //

    Vector2D best_ball_vel = Vector2D::INVALIDATED;
    int best_opponent_step = 0;
    double best_ball_speed = 1000.0;


    for ( int a = 0; a < ANGLE_DIVS; ++a )
    {
        Vector2D keep_pos
            = next2_self_pos
            + Vector2D::from_polar( keep_dist,
                                    360.0/ANGLE_DIVS * a );
        if ( keep_pos.absX() > SP.pitchHalfLength() - 0.2
             || keep_pos.absY() > SP.pitchHalfWidth() - 0.2 )
        {
            continue;
        }

        Vector2D ball_move = keep_pos - wm.ball().pos();
        double ball_speed = ball_move.r() / ( 1.0 + SP.ballDecay() );

        Vector2D max_vel
            = KickTable::calc_max_velocity( ball_move.th(),
                                            wm.self().kickRate(),
                                            wm.ball().vel() );
        if ( max_vel.r2() < std::pow( ball_speed, 2 ) )
        {
            continue;
        }

        Vector2D ball_next_next = keep_pos;

        Vector2D ball_vel = ball_move.setLengthVector( ball_speed );
        Vector2D ball_next = wm.ball().pos() + ball_vel;

        if ( next_self_pos.dist2( ball_next ) < collide_dist2 )
        {
            ball_next_next = ball_next;
            ball_next_next += ball_vel * ( SP.ballDecay() * -0.1 );
        }

#ifdef DEBUG_PRINT
        dlog.addText( Logger::TEAM,
                      __FILE__": (getKeepBallVel) %d: ball_move th=%.1f speed=%.2f max=%.2f",
                      a,
                      ball_move.th().degree(),
                      ball_speed,
                      max_vel.r() );
        dlog.addText( Logger::TEAM,
                      __FILE__": __ ball_next=(%.2f %.2f) ball_next2=(%.2f %.2f)",
                      ball_next.x, ball_next.y,
                      ball_next_next.x, ball_next_next.y );
#endif

        //
        // Check if opponent can reach the holding point quickly
        // 中文：检查对手能否很快到达该保持点
        //

        int min_step = 1000;
        for ( PlayerPtrCont::const_iterator o = wm.opponentsFromSelf().begin();
              o != wm.opponentsFromSelf().end();
              ++o )
        {
            if ( (*o)->distFromSelf() > 10.0 )
            {
                break;
            }

            int o_step = FieldAnalyzer::predict_player_reach_cycle( *o,
                                                                    ball_next_next,
                                                                    (*o)->playerTypePtr()->kickableArea(),
                                                                    0.0,
                                                                    // penalty distance
                                                                    // 中文：罚球距离
                                                                    1,
                                                                    // body count thr
                                                                    // 中文：身体数量阈值
                                                                    1,
                                                                    // default turn step
                                                                    // 中文：默认转向步长
                                                                    0,
                                                                    // wait cycle
                                                                    // 中文：等待周期
                                                                    true );

            if ( o_step <= 0 )
            {
                break;
            }

            if ( o_step < min_step )
            {
                min_step = o_step;
            }
        }
#ifdef DEBUG_PRINT
        dlog.addText( Logger::TEAM,
                      __FILE__": (getKeepBallVel) %d: keepPos=(%.2f %.2f)"
                      " ballNext2=(%.2f %.2f) ballVel=(%.2f %.2f) speed=%.2f o_step=%d",
                      a,
                      keep_pos.x, keep_pos.y,
                      ball_next_next.x, ball_next_next.y,
                      ball_vel.x, ball_vel.y,
                      ball_speed,
                      min_step );
#endif
        if ( min_step > best_opponent_step )
        {
            best_ball_vel = ball_vel;
            best_opponent_step = min_step;
            best_ball_speed = ball_speed;
        }
        else if ( min_step == best_opponent_step )
        {
            if ( best_ball_speed > ball_speed )
            {
                best_ball_vel = ball_vel;
                best_opponent_step = min_step;
                best_ball_speed = ball_speed;
            }
        }
    }

    s_best_ball_vel = best_ball_vel;
    return s_best_ball_vel;
}
