// -*-c++-*-

/*!
  \file bhv_normal_dribble.cpp
  \brief normal dribble action that uses DribbleTable
*/

/*
 *Copyright:

 Copyright (C) Hidehisa AKIYAMA

 This code is free software; you can redistribute it and/or
 modify it under the terms of the GNU Lesser General Public
 License as published by the Free Software Foundation; either
 version 3 of the License, or (at your option) any later version.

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
 * 文件：bhv_normal_dribble.cpp
 * 所属子系统：chain_action（动作链决策系统）中的具体行为入口（带球执行）
 * 作用：实现 Bhv_NormalDribble，把动作链中"普通带球(Dribble)"决策落地为实际动作。
 *       它将带球分解为 "踢球/转身/冲刺" 的子步骤，并注册一个 IntentionNormalDribble
 *       意图对象，在后续若干周期里持续执行剩余的转身与冲刺，直到到达目标点。
 * 关键类：
 *   - Bhv_NormalDribble：带球执行行为体
 *   - IntentionNormalDribble：带球意图（SoccerIntention），按队列执行 turn/dash
 * 关键设计点：
 *   - 去中心化：判断基于本地 wm；执行中还会用 ShortDribbleGenerator +
 *     ActionChainHolder 重新评估，若最优动作不再是带球则取消当前意图。
 *   - 注意：本文件中以"FM 改编"开头的注释为队伍对 HELIOS 原版的调参修改，已保留原样。
 */

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "bhv_normal_dribble.h"

#include "action_chain_holder.h"
#include "action_chain_graph.h"
#include "cooperative_action.h"

#include "dribble.h"
#include "short_dribble_generator.h"

#include <rcsc/action/basic_actions.h>
#include <rcsc/action/neck_scan_field.h>
#include <rcsc/action/neck_turn_to_ball_or_scan.h>
#include <rcsc/action/view_synch.h>

#include <rcsc/player/intercept_table.h>
#include <rcsc/player/player_agent.h>
#include <rcsc/player/soccer_intention.h>
#include <rcsc/player/debug_client.h>
#include <rcsc/common/logger.h>
#include <rcsc/common/audio_memory.h>
#include <rcsc/common/server_param.h>
#include <rcsc/soccer_math.h>
#include <rcsc/math_util.h>

//#define DEBUG_PRINT

using namespace rcsc;

// Normal dribble intention: split one dribble into turn/dash substeps, executed over multiple cycles by the agent.
// 中文：普通带球意图：将一次带球分解为 turn/dash 子步骤，在多个周期内由智能体持续执行。
class IntentionNormalDribble
    : public SoccerIntention {
private:
    const Vector2D M_target_point;
    //!< trapped ball position
    //!< 中文：停球位置

    int M_turn_step;
    //!< remained turn step
    //!< 中文：剩余转身步数
    int M_dash_step;
    //!< remained dash step
    //!< 中文：剩余冲刺步数

    GameTime M_last_execute_time;
    //!< last executed time
    //!< 中文：上次执行时间

    NeckAction::Ptr M_neck_action;
    ViewAction::Ptr M_view_action;

public:

    IntentionNormalDribble( const Vector2D & target_point,
                            const int n_turn,
                            const int n_dash,
                            const GameTime & start_time ,
                            NeckAction::Ptr neck = NeckAction::Ptr(),
                            ViewAction::Ptr view = ViewAction::Ptr() )
        : M_target_point( target_point ),
          M_turn_step( n_turn ),
          M_dash_step( n_dash ),
          M_last_execute_time( start_time ),
          M_neck_action( neck ),
          M_view_action( view )
      { }

    bool finished( const PlayerAgent * agent );

    bool execute( PlayerAgent * agent );

private:
    /*!
      \brief clear the action queue
     */
    void clear()
      {
          M_turn_step = M_dash_step = 0;
      }

    bool checkOpponent( const WorldModel & wm );
    bool doTurn( PlayerAgent * agent );
    bool doDash( PlayerAgent * agent );
};

/*-------------------------------------------------------------------*/
/*!
 * 功能：判断普通带球意图是否结束。
 * 参数：agent - 球员智能体
 * 返回：true 表示意图结束（队列空、周期不连续、队友/对手抢走球、已到达目标点、
 *       球将出界、收到传球请求等），否则 false。
 * 说明：FM 改编放宽了"队友接近即结束"的判定，仅在队友明显更接近球时才让出球权。
 */
bool
IntentionNormalDribble::finished( const PlayerAgent * agent )
{
    if ( M_turn_step + M_dash_step == 0 )
    {
        dlog.addText( Logger::DRIBBLE,
                      __FILE__": (finished) check finished. empty queue" );
        return true;
    }

    const WorldModel & wm = agent->world();

    if ( M_last_execute_time.cycle() + 1 != wm.time().cycle() )
    {
        dlog.addText( Logger::DRIBBLE,
                      __FILE__": finished(). last execute time is not match" );
        return true;
    }

    // FM mod: don't end dribble immediately when teammate nears ball
    // 中文：─── FM 改编：队友接近球时不立即结束运球 ───
    // Original ended as soon as a teammate was near the ball, prone to accidental interruption in tight formation
    // 中文：原版一有队友在球附近就结束，紧密阵型中容易意外中断
    // Yield the ball only if a teammate is clearly closer (by at least 0.3m)
    // 中文：只有队友明显更接近球（至少近 0.3m）时才让出球权
    if ( wm.existKickableTeammate()
         && ! wm.teammatesFromBall().empty() )
    {
        const AbstractPlayerObject * tm = wm.teammatesFromBall().front();
        if ( tm && tm->distFromBall() < wm.ball().distFromSelf() - 0.3 )
        {
            dlog.addText( Logger::DRIBBLE,
                          __FILE__": (finished). teammate clearly closer to ball" );
            return true;
        }
    }

    if ( wm.existKickableOpponent() )
    {
        dlog.addText( Logger::DRIBBLE,
                      __FILE__": (finished). exist other kickable player" );
        return true;
    }

    if ( wm.ball().pos().dist2( M_target_point ) < std::pow( 1.0, 2 )
         && wm.self().pos().dist2( M_target_point ) < std::pow( 1.0, 2 ) )
    {
        dlog.addText( Logger::DRIBBLE,
                      __FILE__": (finished). reached target point" );
        return true;
    }

    const Vector2D ball_next = wm.ball().pos() + wm.ball().vel();
    if ( ball_next.absX() > ServerParam::i().pitchHalfLength() - 0.5
         || ball_next.absY() > ServerParam::i().pitchHalfWidth() - 0.5 )
    {
        dlog.addText( Logger::DRIBBLE,
                      __FILE__": (finished) ball will be out of pitch. stop intention." );
        return true;
    }

    if ( wm.audioMemory().passRequestTime() == agent->world().time() )
    {
        dlog.addText( Logger::DRIBBLE,
                      __FILE__": (finished). heard pass request." );
        return true;
    }

    // Match mode already checked in PlayerAgent::parse(),
    // 中文：比赛模式已在 PlayerAgent::parse() 中检查，
    // Intent queue also managed centrally there; no need to handle here
    // 中文：意图队列也在那里集中管理，此处无需再处理。

    dlog.addText( Logger::DRIBBLE,
                  __FILE__": (finished). not finished yet." );

    return false;
}


/*-------------------------------------------------------------------*/
/*!
 * 功能：执行一次普通带球意图：重新评估是否仍应带球，然后执行 turn/dash 子步骤，
 *       并设置视野与颈部动作。
 * 参数：agent - 球员智能体
 * 返回：true 表示成功推进意图；false 表示被取消或子步骤失败。
 * 关键步骤：
 *   1) 若当前可踢球且无需转身，则用 ShortDribbleGenerator + ActionChainHolder 重新
 *      评估；若最优动作不再是本带球，则取消意图。
 *   2) 检查对手（checkOpponent），存在威胁则取消。
 *   3) 依次执行剩余 turn 或 dash 子步骤。
 *   4) 设置视野（View_Synch/View_Normal 或注册值）与颈部动作。
 */
bool
IntentionNormalDribble::execute( PlayerAgent * agent )
{
    if ( M_turn_step + M_dash_step == 0 )
    {
        dlog.addText( Logger::DRIBBLE,
                      __FILE__": (intention:execute) empty queue." );
        return false;
    }

    dlog.addText( Logger::DRIBBLE,
                  __FILE__": (intention:execute) turn=%d dash=%d",
                  M_turn_step, M_dash_step );

    const WorldModel & wm = agent->world();

    //
    // Re-compare current dribble queue with other ActionChain candidates (check if still should dribble)
    // 中文：将当前带球队列与动作链的其他候选重新比较（看是否仍应带球）
    //

    if ( wm.self().isKickable()
         && M_turn_step <= 0 )
    {
        CooperativeAction::Ptr current_action( new Dribble( wm.self().unum(),
                                                            M_target_point,
                                                            wm.ball().vel().r(),
                                                            0,
                                                            M_turn_step,
                                                            M_dash_step,
                                                            "queuedDribble" ) );
        current_action->setIndex( 0 );
        current_action->setFirstDashPower( ServerParam::i().maxDashPower() );

        ShortDribbleGenerator::instance().setQueuedAction( wm, current_action );

        ActionChainHolder::instance().update( wm );
        const ActionChainGraph & search_result = ActionChainHolder::i().graph();
        const CooperativeAction & first_action = search_result.getFirstAction();

        if ( first_action.category() != CooperativeAction::Dribble
             || ! first_action.targetPoint().equals( current_action->targetPoint() ) )
        {
            agent->debugClient().addMessage( "CancelDribbleQ" );
            dlog.addText( Logger::DRIBBLE,
                          __FILE__": (intention:execute) cancel. select other action." );
            return false;
        }
    }

    //
    //
    //

    if ( checkOpponent( wm ) )
    {
        dlog.addText( Logger::DRIBBLE,
                      __FILE__": (intention:execute). but exist opponent. cancel intention." );
        return false;
    }

    //
    // Execute concrete action (turn or dash)
    // 中文：执行具体动作（turn 或 dash）
    //

    if ( M_turn_step > 0 )
    {
        if ( ! doTurn( agent ) )
        {
            dlog.addText( Logger::DRIBBLE,
                          __FILE__": (intention:exuecute) failed to turn. clear intention" );
            this->clear();
            return false;
        }
    }
    else if ( M_dash_step > 0 )
    {
        if ( ! doDash( agent ) )
        {
            dlog.addText( Logger::DRIBBLE,
                          __FILE__": (intention:execute) failed to dash.  clear intention" );
            this->clear();
            return false;
        }
    }
    else
    {
        dlog.addText( Logger::DRIBBLE,
                      __FILE__": (intention:execute). No command queue" );
        this->clear();
        return false;
    }

    dlog.addText( Logger::DRIBBLE,
                  __FILE__": (intention:execute). done" );
    agent->debugClient().addMessage( "NormalDribbleQ%d:%d", M_turn_step, M_dash_step );
    agent->debugClient().setTarget( M_target_point );


    if ( ! M_view_action )
    {
        if ( wm.gameMode().type() != GameMode::PlayOn
             || M_turn_step + M_dash_step <= 1 )
        {
            dlog.addText( Logger::DRIBBLE,
                          __FILE__": (intention:execute) default view synch" );
            agent->debugClient().addMessage( "ViewSynch" );
            agent->setViewAction( new View_Synch() );
        }
        else
        {
            dlog.addText( Logger::DRIBBLE,
                          __FILE__": (intention:execute) default view normal" );
            agent->debugClient().addMessage( "ViewNormal" );
            agent->setViewAction( new View_Normal() );
        }
    }
    else
    {
        dlog.addText( Logger::DRIBBLE,
                      __FILE__": (intention:execute) registered view" );
        agent->debugClient().addMessage( "ViewRegisterd" );
        agent->setViewAction( M_view_action->clone() );
    }

    if ( ! M_neck_action )
    {
        dlog.addText( Logger::DRIBBLE,
                      __FILE__": (intention:execute) default turn_neck scan field" );
        agent->debugClient().addMessage( "NeckScan" );
        agent->setNeckAction( new Neck_TurnToBallOrScan( 0 ) );
    }
    else
    {
        dlog.addText( Logger::DRIBBLE,
                      __FILE__": (intention:execute) registered turn_neck" );
        agent->debugClient().addMessage( "NeckRegistered" );
        agent->setNeckAction( M_neck_action->clone() );
    }

    M_last_execute_time = wm.time();

    return true;
}

/*-------------------------------------------------------------------*/
/*!
 * 功能：检查当前/下一周期是否存在会抢走球的对手，决定是否应取消带球意图。
 * 参数：wm - 本地世界模型
 * 返回：true 表示存在威胁对手（应取消意图）；false 表示可继续带球。
 * 关键步骤：检查对方门将是否可扑球、最近对手当前是否可踢球、下一周期对手能否
 *           到达球旁（按对手身体朝向已知/未知分两种阈值判断）。
 */
bool
IntentionNormalDribble::checkOpponent( const WorldModel & wm )
{
    const Vector2D ball_next = wm.ball().pos() + wm.ball().vel();

    /*--------------------------------------------------------*/
    // Next cycle: opponent GK appears near the ball (may save)
    // 中文：下一周期：对方门将出现在球附近（可能扑球）
    if ( ball_next.x > ServerParam::i().theirPenaltyAreaLineX()
         && ball_next.absY() < ServerParam::i().penaltyAreaHalfWidth() )
    {
        const PlayerObject * opp_goalie = wm.getOpponentGoalie();
        if ( opp_goalie
             && opp_goalie->distFromBall() < ( ServerParam::i().catchableArea()
                                               + ServerParam::i().defaultPlayerSpeedMax() )
             )
        {
            dlog.addText( Logger::DRIBBLE,
                          __FILE__": existOpponent(). but exist near opponent goalie" );
            this->clear();
            return true;
        }
    }

    const PlayerObject * nearest_opp = wm.getOpponentNearestToSelf( 5 );

    if ( ! nearest_opp )
    {
        dlog.addText( Logger::DRIBBLE,
                      __FILE__": existOppnent(). No opponent" );
        return false;
    }

    /*--------------------------------------------------------*/
    // Current cycle: opponent very close to ball exists
    // 中文：当前周期：存在非常接近球的对手
    // FM mod: relax opponent-proximity check, from kickableArea+0.2 to kickableArea+0.5
    // 中文：─── FM 改编：放宽对手接近判定，从 kickableArea+0.2 到 kickableArea+0.5 ───
    // Original too conservative: interrupted dribble when opponent was still half a step away
    // 中文：原版过于保守，对手还差半步就中断运球
    if (  nearest_opp->distFromBall() < ServerParam::i().defaultKickableArea() + 0.5 )
    {
        dlog.addText( Logger::DRIBBLE,
                      __FILE__": existOpponent(). but exist kickable opp" );
        this->clear();
        return true;
    }

    /*--------------------------------------------------------*/
    // Next cycle: opponent appears near the ball
    // 中文：下一周期：对手出现在球附近
    if ( nearest_opp->pos().dist( ball_next )
         < ServerParam::i().defaultPlayerSpeedMax() + ServerParam::i().defaultKickableArea() + 0.3 )
    {
        const Vector2D opp_next = nearest_opp->pos() + nearest_opp->vel();
        // Opponent facing known (bodyCount==0 or moving)
        // 中文：对手朝向已知（bodyCount==0 或正在移动）
        if ( nearest_opp->bodyCount() == 0
             || nearest_opp->vel().r() > 0.2 )
        {
            Line2D opp_line( opp_next,
                             ( nearest_opp->bodyCount() == 0
                               ? nearest_opp->body()
                               : nearest_opp->vel().th() ) );
            if ( opp_line.dist( ball_next ) > 1.2 )
            {
                // The opponent cannot reach the ball
                // 中文：对手不可能够到球
                dlog.addText( Logger::DRIBBLE,
                              __FILE__": existOpponent(). opp never reach." );
            }
            else if ( opp_next.dist( ball_next ) < 0.6 + 1.2 )
            {
                dlog.addText( Logger::DRIBBLE,
                              __FILE__": existOpponent(). but opp may reachable(1)." );
                this->clear();
                return true;
            }

            dlog.addText( Logger::DRIBBLE,
                          __FILE__": existOpponent(). opp angle is known. opp may not be reached." );
        }
        // Opponent facing unknown
        // 中文：对手朝向未知
        else
        {
            if ( opp_next.dist( ball_next ) < 1.2 + 1.2 ) //0.6 + 1.2 )
            {
                dlog.addText( Logger::DRIBBLE,
                              __FILE__": existOpponent(). but opp may reachable(2)." );
                this->clear();
                return true;
            }
        }

        dlog.addText( Logger::DRIBBLE,
                      __FILE__": existOpponent(). exist near opp. but avoidable?" );
    }

    return false;
}

/*-------------------------------------------------------------------*/
/*!
 * 功能：执行带球意图中的一次"转身(turn)"子步骤：若未大致朝向目标点则转身。
 * 参数：agent - 球员智能体
 * 返回：true 表示执行了转身；false 表示无需转身或已清空队列。
 */
bool
IntentionNormalDribble::doTurn( PlayerAgent * agent )
{
    if ( M_turn_step <= 0 )
    {
        return false;
    }

    const double default_dist_thr = 0.5;

    const WorldModel & wm = agent->world();

    --M_turn_step;

    Vector2D my_inertia = wm.self().inertiaPoint( M_turn_step + M_dash_step );
    AngleDeg target_angle = ( M_target_point - my_inertia ).th();
    AngleDeg angle_diff = target_angle - wm.self().body();

    double target_dist = ( M_target_point - my_inertia ).r();
    double angle_margin
        = std::max( 15.0,
                    std::fabs( AngleDeg::atan2_deg( default_dist_thr,
                                                    target_dist ) ) );

    if ( angle_diff.abs() < angle_margin )
    {
        dlog.addText( Logger::DRIBBLE,
                      __FILE__": (doTurn)  but already facing. diff = %.1f  margin=%.1f",
                      angle_diff.degree(), angle_margin );
        this->clear();
        return false;
    }

    dlog.addText( Logger::DRIBBLE,
                  __FILE__": (doTurn) turn to (%.2f, %.2f) moment=%f",
                  M_target_point.x, M_target_point.y, angle_diff.degree() );

    agent->doTurn( angle_diff );

    return true;
}

/*-------------------------------------------------------------------*/
/*!
 * 功能：执行带球意图中的一次"冲刺(dash)"子步骤：朝身体方向冲刺以追球，并在冲刺
 *       前做碰撞/可踢球性检查。
 * 参数：agent - 球员智能体
 * 返回：true 表示执行了冲刺；false 表示不可行或已清空队列。
 * 说明：FM 改编在此放宽了碰撞检测（改为降速而非中断）、Y 偏移容差、最后一步
 *       容差与超跑判定，使带球在动态参数下更鲁棒。
 */
bool
IntentionNormalDribble::doDash( PlayerAgent * agent )
{
    if ( M_dash_step <= 0 )
    {
        return false;
    }

    const WorldModel & wm = agent->world();

    --M_dash_step;

    double dash_power
        = wm.self().getSafetyDashPower( ServerParam::i().maxDashPower() );
    double accel_mag = dash_power * wm.self().dashRate();

    Vector2D dash_accel = Vector2D::polar2vector( accel_mag, wm.self().body() );

    Vector2D my_next = wm.self().pos() + wm.self().vel() + dash_accel;
    Vector2D ball_next = wm.ball().pos() + wm.ball().vel();
    Vector2D ball_next_rel = ( ball_next - my_next ).rotatedVector( - wm.self().body() );
    double ball_next_dist = ball_next_rel.r();

    // FM mod: collision detection now slows down instead of stopping
    // 中文：─── FM 改编：碰撞检测改为降速而非中断 ───
    // Ball near body during dribble is normal; original cleared queue on contact, causing frequent dribble interruptions
    // 中文：运球中球近身是正常的；原版一碰撞就清空队列导致带球频繁中断
    if ( ball_next_dist < ( wm.self().playerType().playerSize()
                            + ServerParam::i().ballSize() )
         )
    {
        // Reduce dash power to collision-free level instead of aborting.
        // 中文：降低 dash 功率到不碰撞的水平，而非直接中断
        double safe_accel = ball_next_dist * 0.6;
        // Conservative acceleration
        // 中文：保守加速
        double safe_power = safe_accel / ( wm.self().dashRate() + 1.0e-10 );
        safe_power = std::min( safe_power, dash_power * 0.4 );
        if ( safe_power > 5.0 )
        // need at least some power to be meaningful
        // 中文：至少还需要一点功率才有意义
        {
            dash_power = safe_power;
            accel_mag = dash_power * wm.self().dashRate();
            dash_accel = Vector2D::polar2vector( accel_mag, wm.self().body() );
            my_next = wm.self().pos() + wm.self().vel() + dash_accel;
            ball_next_rel = ( ball_next - my_next ).rotatedVector( - wm.self().body() );
            ball_next_dist = ball_next_rel.r();
            dlog.addText( Logger::DRIBBLE,
                          __FILE__": (doDash) collision risk, reduced power to %.1f. new_dist=%.3f",
                          dash_power, ball_next_dist );
        }
        else
        {
            dlog.addText( Logger::DRIBBLE,
                          __FILE__": (doDash) collision unavoidable. ball_dist=%.3f",
                          ball_next_dist );
            this->clear();
            return false;
        }
    }

    // FM mod: relax Y offset tolerance, from kickableArea-0.1 to kickableArea+0.3
    // 中文：─── FM 改编：放宽 Y 偏移容差，从 kickableArea-0.1 到 kickableArea+0.3 ───
    // Original too strict: any slight side offset of the ball interrupted; in dynamic role systems speed mismatch is more common
    // 中文：原版过于严格，球稍微侧偏就中断；在动态角色系统中球速不匹配更常见
    if ( ball_next_rel.absY() > wm.self().playerType().kickableArea() + 0.3 )
    {
        dlog.addText( Logger::DRIBBLE,
                      __FILE__": (doDash) next Y difference is over. y_diff = %f  kickable=%.3f",
                      ball_next_rel.absY(),
                      wm.self().playerType().kickableArea() );
        this->clear();
        return false;
    }

    // FM mod: relax final-step tolerance, from kickableArea-0.15 to kickableArea+0.2
    // 中文：─── FM 改编：放宽最后一步容差，从 kickableArea-0.15 到 kickableArea+0.2 ───
    // given noise & dynamic params, allow ball slightly farther on last step
    // 中文：考虑到噪声和动态参数，最后一步应该允许球稍远一些
    if ( M_dash_step <= 0 )
    {
        if ( ball_next_dist > wm.self().playerType().kickableArea() + 0.2 )
        {
            dlog.addText( Logger::DRIBBLE,
                          __FILE__": (doDash) last dash. but not kickable at next. ball_dist=%f",
                          ball_next_dist );
            this->clear();
            return false;
        }
    }

    // FM mod: relax over-run detection
    // 中文：─── FM 改编：放宽超跑检测 ───
    // angle: 90 deg->120 deg, distance: kickableArea-0.2->kickableArea+0.3
    // 中文：角度: 90°→120°, 距离: kickableArea-0.2→kickableArea+0.3
    // Under the dynamic parameter system the ball lags more; don't flag over-dashing too early
    // 中文：在动态参数系统下球更容易落后，不应过早判定为超跑
    if ( M_dash_step > 0 )
    {
        // Still has dash steps left, but next dash would overrun the ball
        // 中文：仍有剩余冲刺步数，但下一次冲刺会导致"带球冲过头"(over run)
        AngleDeg ball_next_angle = ( ball_next - my_next ).th();
        if ( ( wm.self().body() - ball_next_angle ).abs() > 120.0
             && ball_next_dist > wm.self().playerType().kickableArea() + 0.3 )
        {
            dlog.addText( Logger::DRIBBLE,
                          __FILE__": (doDash) dash. but run over. ball_dist=%f",
                          ball_next_dist );
            this->clear();
            return false;
        }
    }

    dlog.addText( Logger::DRIBBLE,
                  __FILE__": (doDash) power=%.1f  accel_mag=%.2f",
                  dash_power, accel_mag );
    agent->doDash( dash_power );

    return true;
}





/*-------------------------------------------------------------------*/
/*-------------------------------------------------------------------*/
/*-------------------------------------------------------------------*/

/*-------------------------------------------------------------------*/
/*!
 * 构造函数：由动作链中的 Dribble 协作动作构造普通带球行为。
 * 参数：
 *   action - 一个 Dribble 协作动作（非 Dribble 类别则置为非法目标点）
 *   neck   - 颈部动作（可空，执行时取默认）
 *   view   - 视野动作（可空，执行时取默认）
 * 说明：从 action 中提取目标点、首球速、turn/dash 次数与功率/角度等参数。
 */
Bhv_NormalDribble::Bhv_NormalDribble( const CooperativeAction & action,
                                      NeckAction::Ptr neck,
                                      ViewAction::Ptr view )
    : M_target_point( action.targetPoint() ),
      M_first_ball_speed( action.firstBallSpeed() ),
      M_first_turn_moment( action.firstTurnMoment() ),
      M_first_dash_power( action.firstDashPower() ),
      M_first_dash_angle( action.firstDashAngle() ),
      M_total_step( action.durationStep() ),
      M_kick_step( action.kickCount() ),
      M_turn_step( action.turnCount() ),
      M_dash_step( action.dashCount() ),
      M_neck_action( neck ),
      M_view_action( view )
{
    if ( action.category() != CooperativeAction::Dribble )
    {
        M_target_point = Vector2D::INVALIDATED;
        M_total_step = 0;
    }
}

/*-------------------------------------------------------------------*/
/*!
 * 功能：执行普通带球：先完成第一步（踢球/转身/冲刺），再注册 IntentionNormalDribble
 *       意图以在后续周期继续剩余的 turn/dash，直到把球带到目标点。
 * 参数：agent - 球员智能体
 * 返回：true 表示已发起带球；false 表示不可踢球或目标/步数非法。
 * 关键步骤：
 *   1) 检查可踢球与目标点/总步数合法。
 *   2) 按动作定义依次执行第一步：踢球（用首球速把球拨向目标点）、或转身、或冲刺。
 *   3) 注册带球意图，并设置视野（距离远用 View_Normal）与颈部（默认扫描全场）。
 */
bool
Bhv_NormalDribble::execute( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();

    if ( ! wm.self().isKickable() )
    {
        dlog.addText( Logger::DRIBBLE,
                      __FILE__": (execute). no kickable..." );
        return false;
    }

    if ( ! M_target_point.isValid()
         || M_total_step <= 0 )
    {
        dlog.addText( Logger::DRIBBLE,
                      __FILE__": (execute). illegal target point or illegal total step" );
#ifdef DEBUG_PRINT
        std::cerr << wm.self().unum() << ' ' << wm.time()
                  << " Bhv_NormalDribble::execute() illegal target point or illegal total step"
                  << std::endl;
#endif
        return false;
    }

    // v12.2 B2: Hard cap on single dribble distance (5m). Cancel if exceeded.
    // 中文：v12.2 B2: 单次盘带距离硬上限（5m）。超过则取消。
    if ( wm.self().pos().dist( M_target_point ) > 5.0 )
    {
        dlog.addText( Logger::DRIBBLE,
                      __FILE__": (execute). dribble too long (%.1fm > 5m), cancel.",
                      wm.self().pos().dist( M_target_point ) );
        return false;
    }

    const ServerParam & SP = ServerParam::i();

    if ( M_kick_step > 0 )
    {
        Vector2D first_vel = M_target_point - wm.ball().pos();
        first_vel.setLength( M_first_ball_speed );

        const Vector2D kick_accel = first_vel - wm.ball().vel();
        const double kick_power = kick_accel.r() / wm.self().kickRate();
        const AngleDeg kick_angle = kick_accel.th() - wm.self().body();

        dlog.addText( Logger::DRIBBLE,
                      __FILE__": (execute). first kick: power=%f angle=%f, n_turn=%d n_dash=%d",
                      kick_power, kick_angle.degree(),
                      M_turn_step, M_dash_step );

        if ( kick_power > SP.maxPower() + 1.0e-5 )
        {
            dlog.addText( Logger::DRIBBLE,
                          __FILE__": (execute) over the max power" );
#ifdef DEBUG_PRINT
            std::cerr << __FILE__ << ':' << __LINE__ << ':'
                      << wm.self().unum() << ' ' << wm.time()
                      << " over the max power " << kick_power << std::endl;
#endif
        }

        agent->doKick( kick_power, kick_angle );

        dlog.addCircle( Logger::DRIBBLE,
                        wm.ball().pos() + first_vel,
                        0.1,
                        "#0000ff" );
    }
    else if ( M_turn_step > 0 )
    {
        dlog.addText( Logger::DRIBBLE,
                      __FILE__": (execute). first turn: moment=%.2f, n_turn=%d n_dash=%d",
                      M_first_turn_moment,
                      M_turn_step, M_dash_step );

        agent->doTurn( M_first_turn_moment );

    }
    else if ( M_dash_step > 0 )
    {
        dlog.addText( Logger::DRIBBLE,
                      __FILE__": (execute). first dash: dash power=%.1f dir=%.1f",
                      M_first_dash_power, M_first_dash_angle.degree() );
        agent->doDash( M_first_dash_power, M_first_dash_angle );
    }
    else
    {
        dlog.addText( Logger::DRIBBLE,
                      __FILE__": (execute). no action steps" );
        std::cerr << __FILE__ << ':' << __LINE__ << ':'
                  << wm.self().unum() << ' ' << wm.time()
                  << " no action step." << std::endl;
        return false;
    }


   agent->setIntention( new IntentionNormalDribble( M_target_point,
                                                    M_turn_step,
                                                    M_total_step - M_turn_step - 1, // n_dash
                                                    wm.time() ) );

   if ( ! M_view_action )
   {
       if ( M_turn_step + M_dash_step >= 3 )
       {
           agent->setViewAction( new View_Normal() );
       }
   }
   else
   {
       agent->setViewAction( M_view_action->clone() );
   }

   if ( ! M_neck_action )
   {
       agent->setNeckAction( new Neck_ScanField() );
   }
   else
   {
       agent->setNeckAction( M_neck_action->clone() );
   }

    return true;
}
