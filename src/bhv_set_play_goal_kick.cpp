// -*-c++-*-

/*
 *Copyright:

 Copyright (C) Hidehisa AKIYAMA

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
 * 文件：bhv_set_play_goal_kick.cpp
 * 作用：我方球门球（goal kick）的踢球者与跑位者行为。
 * 所属子系统：行为层（bhv_*）/ 死球分支（球门球）。
 * 关键类/函数：
 *   - Bhv_SetPlayGoalKick::execute()：is_kicker() 为真则 doKick()，否则 doMove()。
 *   - doKick()：优先 doSecondKick()（球仍在动时补踢）；到位后等待，再尝试 doPass()/
 *     doKickToFarSide()，僵局则解围。
 *   - doSecondKick()：球尚未停定时去拦截/追到最终点，可踢则传球或解围；用于"球被顶出后
 *     二次处理"。
 *   - doKickWait()：球门球特有等待逻辑（含 setplayCount 阈值与对方球权拖延判定）。
 *   - doPass()：默认走 ActionChain 完成传球（含一段被注释的旧 Body_Pass 直传逻辑）。
 *   - doIntercept()：判断自身/队友谁先截到，并在安全区域执行拦截。
 *   - doKickToFarSide()：把球踢向本方罚球区一侧的"远端"落点，拉开空间。
 *   - doMove()：非踢球者按阵型位跑位（加入球的 y 方向偏移），近身对方时伪随机横移躲避。
 * 关键设计点：
 *   - 球门球强调"二次触球"处理：球未停稳时通过 doSecondKick/doIntercept 持续控制。
 *   - 仅基于本地 wm 决策，越位线/对方球员均来自本地感知。
 */

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "bhv_set_play_goal_kick.h"

#include "strategy.h"

#include "bhv_chain_action.h"
#include "bhv_set_play.h"
#include "bhv_prepare_set_play_kick.h"
#include "bhv_go_to_static_ball.h"

#include "intention_wait_after_set_play_kick.h"

#include <rcsc/action/body_clear_ball.h>
#include <rcsc/action/body_stop_ball.h>
#include <rcsc/action/body_intercept.h>
#include <rcsc/action/body_pass.h>

#include <rcsc/action/basic_actions.h>
#include <rcsc/action/body_go_to_point.h>
#include <rcsc/action/body_kick_one_step.h>
#include <rcsc/action/neck_scan_field.h>
#include <rcsc/action/neck_turn_to_ball_or_scan.h>

#include <rcsc/player/player_agent.h>
#include <rcsc/player/say_message_builder.h>
#include <rcsc/player/intercept_table.h>

#include <rcsc/common/logger.h>
#include <rcsc/common/server_param.h>

#include <rcsc/geom/rect_2d.h>

#include <rcsc/math_util.h>

using namespace rcsc;

/*-------------------------------------------------------------------*/
/*!
  执行动作：若本球员为踢球者则执行 doKick()，否则执行 doMove()。
 */
bool
Bhv_SetPlayGoalKick::execute( PlayerAgent * agent )
{
    dlog.addText( Logger::TEAM,
                  __FILE__": Bhv_SetPlayGoalKick" );

    if ( Bhv_SetPlay::is_kicker( agent ) )
    {
        doKick( agent );
    }
    else
    {
        doMove( agent );
    }

    return true;
}

/*-------------------------------------------------------------------*/
/*!
  球门球踢球者主逻辑：优先 doSecondKick()（球未停稳时补踢）；到位后等待，
  再依次尝试 doPass() / doKickToFarSide()，僵局则解围（clear）。
 */
void
Bhv_SetPlayGoalKick::doKick( PlayerAgent * agent )
{
    if ( doSecondKick( agent ) )
    {
        return;
    }

    // Move toward ball
    // 中文：走向球
    if ( Bhv_GoToStaticBall( 0.0 ).execute( agent ) )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (doKick) go to ball" );
        // Still trying to approach the ball
        // 中文：仍在尝试接近球
        return;
    }

    // Reached ball point
    // 中文：已到达球点

    if ( doKickWait( agent ) )
    {
        return;
    }

    if ( doPass( agent ) )
    {
        return;
    }

    if ( doKickToFarSide( agent ) )
    {
        return;
    }

    const WorldModel & wm = agent->world();


    int real_set_play_count = static_cast< int >( wm.time().cycle() - wm.lastSetPlayStartTime().cycle() );
    if ( real_set_play_count <= ServerParam::i().dropBallTime() - 10 )
    {
        agent->debugClient().addMessage( "GoalKick:FinalWait%d", real_set_play_count );
        Body_TurnToBall().execute( agent );
        agent->setNeckAction( new Neck_ScanField() );
        return;
    }

    agent->debugClient().addMessage( "GoalKick:Clear" );
    dlog.addText( Logger::TEAM,
                  __FILE__": clear ball" );

    Body_ClearBall().execute( agent );
    agent->setNeckAction( new Neck_ScanField() );
}


/*-------------------------------------------------------------------*/
/*!
  二次触球处理：当球尚未停定（仍在移动）时，去拦截/追到球的最终点；
  可踢则传球或解围。用于球被顶出后的连续控制。基于本地 wm。
 */
bool
Bhv_SetPlayGoalKick::doSecondKick( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();

    if ( wm.ball().pos().x < -ServerParam::i().pitchHalfLength() + ServerParam::i().goalAreaLength() + 1.0
         && wm.ball().pos().absY() < ServerParam::i().goalAreaWidth() * 0.5 + 1.0 )
         //|| wm.ball().vel().r2() < std::pow( 0.3, 2 ) )
    {
        return false;
    }

    dlog.addText( Logger::TEAM,
                  __FILE__": (doSecondKick) ball is moving." );

    if ( wm.self().isKickable() )
    {
        if ( doPass( agent ) )
        {
            return true;
        }

        agent->debugClient().addMessage( "GoalKick:Clear" );
        dlog.addText( Logger::TEAM,
                      __FILE__": (doSecondKick) clear ball" );

        Body_ClearBall().execute( agent );
        agent->setNeckAction( new Neck_ScanField() );
        return true;
    }

    if ( doIntercept( agent ) )
    {
        return true;
    }

    Vector2D ball_final = wm.ball().inertiaFinalPoint();

    agent->debugClient().addMessage( "GoalKick:GoTo" );
    agent->debugClient().setTarget( ball_final );
    dlog.addText( Logger::TEAM,
                  __FILE__": (doSecondKick) go to ball final point(%.2f %.2f)",
                  ball_final.x, ball_final.y );

    if ( ! Body_GoToPoint( ball_final,
                           2.0,
                           ServerParam::i().maxDashPower() ).execute( agent ) )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (doSecondKick) turn to center" );
        Body_TurnToPoint( Vector2D( 0.0, 0.0 ) ).execute( agent );
    }

    agent->setNeckAction( new Neck_ScanField() );

    return true;
}

/*-------------------------------------------------------------------*/
/*!
  球门球等待逻辑：依据 setplayCount 阈值、对方球权拖延判定、是否面向球、
  队友是否到齐等条件决定是否继续等待；达到强制开球条件则返回 false。基于本地 wm。
 */
bool
Bhv_SetPlayGoalKick::doKickWait( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();

    const int real_set_play_count
        = static_cast< int >( wm.time().cycle() - wm.lastSetPlayStartTime().cycle() );

    if ( real_set_play_count >= ServerParam::i().dropBallTime() - 10 )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (doKickWait) real set play count = %d > drop_time-10, no wait",
                      real_set_play_count );
        return false;
    }

    if ( Bhv_SetPlay::is_delaying_tactics_situation( agent ) )
    {
        agent->debugClient().addMessage( "GoalKick:Delaying" );
        dlog.addText( Logger::TEAM,
                      __FILE__": (doKickWait) delaying" );

        Body_TurnToBall().execute( agent );
        agent->setNeckAction( new Neck_ScanField() );
        return true;
    }

    // Face the ball
    // 中文：面向球
    if ( ( wm.ball().angleFromSelf() - wm.self().body() ).abs() > 3.0 )
    {
        agent->debugClient().addMessage( "GoalKick:TurnToBall" );
        Body_TurnToBall().execute( agent );
        agent->setNeckAction( new Neck_ScanField() );
        return true;
    }

    if ( wm.setplayCount() <= 2 )
    {
        agent->debugClient().addMessage( "GoalKick:Wait%d", wm.setplayCount() );
        Body_TurnToBall().execute( agent );
        agent->setNeckAction( new Neck_ScanField() );
        return true;
    }

    if ( wm.setplayCount() <= 30
         && wm.teammatesFromSelf().empty() )
    {
        agent->debugClient().addMessage( "GoalKick:NoTeammate%d", wm.setplayCount() );
        Body_TurnToBall().execute( agent );
        agent->setNeckAction( new Neck_ScanField() );
        return true;
    }

    if ( wm.setplayCount() >= 8
    // v5.1: was 15, force kick earlier
    // 中文：v5.1：原为 15，更早强制起脚
         && wm.seeTime() == wm.time()
         && wm.self().stamina() > ServerParam::i().staminaMax() * 0.6 )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (doKickWait) set play count = %d, force kick mode",
                      wm.setplayCount() );
        return false;
    }

    if ( wm.setplayCount() <= 2
    // v5.1: was <= 3
    // 中文：v5.1：原为 <= 3
         || wm.seeTime() != wm.time()
         || wm.self().stamina() < ServerParam::i().staminaMax() * 0.9 )
    {
        Body_TurnToBall().execute( agent );
        agent->setNeckAction( new Neck_ScanField() );

        agent->debugClient().addMessage( "GoalKick:Wait%d", wm.setplayCount() );
        dlog.addText( Logger::TEAM,
                      __FILE__": (doKickWait) no see or recover" );
        return true;
    }

    return false;
}

/*-------------------------------------------------------------------*/
/*!
  球门球传球：默认走 ActionChain 完成传球并注册踢球后等待意图；
  内部保留了一段被注释掉的旧 Body_Pass 直传逻辑。基于本地 wm。
 */
bool
Bhv_SetPlayGoalKick::doPass( PlayerAgent * agent )
{
    if ( Bhv_ChainAction().execute( agent ) )
    {
        agent->setIntention( new IntentionWaitAfterSetPlayKick() );
        return true;
    }

    // const WorldModel & wm = agent->world();

    // Vector2D target_point;
    // double ball_speed = 0.0;
    // if  ( Body_Pass::get_best_pass( wm,
    //                                 &target_point,
    //                                 &ball_speed,
    //                                 NULL )
    //       && target_point.dist( Vector2D(-50.0, 0.0) ) > 20.0
    //       )
    // {
    //     double opp_dist = 100.0;
    //     const PlayerObject * opp = wm.getOpponentNearestTo( target_point,
    //                                                         10,
    //                                                         &opp_dist );
    //     if ( ! opp
    //          || opp_dist > 5.0 )
    //     {
    //         ball_speed = std::min( ball_speed, wm.self().kickRate() * ServerParam::i().maxPower() );

    //         dlog.addText( Logger::TEAM,
    //                       __FILE__": pass to (%.1f, %.1f) ball_speed=%.3f",
    //                       target_point.x, target_point.y,
    //                       ball_speed );

    //         agent->debugClient().addMessage( "GoalKick:Pass%.3f", ball_speed );
    //         agent->debugClient().setTarget( target_point );
    //         agent->debugClient().addLine( wm.ball().pos(), target_point );

    //         Body_KickOneStep( target_point,
    //                           ball_speed ).execute( agent );
    //         if ( agent->effector().queuedNextBallKickable() )
    //         {
    //             agent->setNeckAction( new Neck_ScanField() );
    //         }
    //         else
    //         {
    //             agent->setNeckAction( new Neck_TurnToBall() );
    //         }

    //         return true;
    //     }

    //     dlog.addText( Logger::TEAM,
    //                   __FILE__": pass (%.1f, %.1f) found. but opponent exists.",
    //                   target_point.x, target_point.y );
    // }

    return false;
}

/*-------------------------------------------------------------------*/
/*!
  球门球拦截：判断自身与队友谁先截到球；若自身先且落在安全区域则执行拦截。
  基于本地 wm（拦截表与球的预测点）。
 */
bool
Bhv_SetPlayGoalKick::doIntercept( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();

    if ( wm.ball().pos().x < -ServerParam::i().pitchHalfLength() + ServerParam::i().goalAreaLength() + 1.0
         && wm.ball().pos().absY() < ServerParam::i().goalAreaWidth() * 0.5 + 1.0 )
    {
        return false;
    }

    if ( wm.self().isKickable() )
    {
        return false;
    }

    int self_min = wm.interceptTable()->selfReachCycle();
    int mate_min = wm.interceptTable()->teammateReachCycle();
    if ( self_min > mate_min )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (doIntercept) other ball kicker" );
        return false;
    }

    Vector2D trap_pos = wm.ball().inertiaPoint( self_min );
    if ( ( trap_pos.x > ServerParam::i().ourPenaltyAreaLineX() - 8.0
           && trap_pos.absY() > ServerParam::i().penaltyAreaHalfWidth() - 5.0 )
         || wm.ball().vel().r2() < std::pow( 0.5, 2 ) )
    {
        agent->debugClient().addMessage( "GoalKick:Intercept" );
        dlog.addText( Logger::TEAM,
                      __FILE__": (doIntercept) intercept" );

        Body_Intercept().execute( agent );
        agent->setNeckAction( new Neck_ScanField() );
        return true;
    }

    return false;
}

/*-------------------------------------------------------------------*/
/*!
  球门球非踢球者跑位：先尝试拦截；按阵型位走位（叠加球的 y 方向偏移），
  近身对方时伪随机横移躲避，并钳制在场地内。基于本地 wm。
 */
void
Bhv_SetPlayGoalKick::doMove( PlayerAgent * agent )
{
    if ( doIntercept( agent ) )
    {
        return;
    }

    const WorldModel & wm = agent->world();

    double dash_power = Bhv_SetPlay::get_set_play_dash_power( agent );
    double dist_thr = wm.ball().distFromSelf() * 0.07;
    if ( dist_thr < 1.0 ) dist_thr = 1.0;

    Vector2D target_point = Strategy::i().getPosition( wm.self().unum() );
    target_point.y += wm.ball().pos().y * 0.5;
    if ( target_point.absY() > ServerParam::i().pitchHalfWidth() - 1.0 )
    {
        target_point.y = ( target_point.y >= 0.0 ? 1.0 : -1.0 ) * ( ServerParam::i().pitchHalfWidth() - 1.0 );
    }

    if ( wm.self().stamina() > ServerParam::i().staminaMax() * 0.9 )
    {
        const PlayerObject * nearest_opp = wm.getOpponentNearestToSelf( 5 );

        if ( nearest_opp
             && nearest_opp->distFromSelf() < 3.0 )
        {
            Vector2D add_vec = ( wm.ball().pos() - target_point );
            add_vec.setLength( 3.0 );

            // Per-player per-cycle independent pseudo-random evasion direction
            // 中文：每球员每周期独立的伪随机躲避方向
            long rand_val = ( wm.time().cycle()
                              * wm.self().unum()
                              * 2654435761u ) % 3;
            if ( rand_val == 0 )
            {
                // Straight -- no offset
                // 中文：直行——不偏移
            }
            else if ( rand_val == 1 )
            {
                target_point += add_vec.rotatedVector( 90.0 );
            }
            else
            {
                target_point += add_vec.rotatedVector( -90.0 );
            }

            target_point.x = min_max( - ServerParam::i().pitchHalfLength(),
                                      target_point.x,
                                      + ServerParam::i().pitchHalfLength() );
            target_point.y = min_max( - ServerParam::i().pitchHalfWidth(),
                                      target_point.y,
                                      + ServerParam::i().pitchHalfWidth() );
        }
    }

    agent->debugClient().addMessage( "GoalKickMove" );
    agent->debugClient().setTarget( target_point );

    if ( ! Body_GoToPoint( target_point,
                           dist_thr,
                           dash_power
                           ).execute( agent ) )
    {
        // Already positioned
        // 中文：已经就位
        Body_TurnToBall().execute( agent );
    }

    if ( wm.self().pos().dist( target_point ) > wm.ball().pos().dist( target_point ) * 0.2 + 6.0
         || wm.self().stamina() < ServerParam::i().staminaMax() * 0.7 )
    {
        if ( ! wm.self().staminaModel().capacityIsEmpty() )
        {
            agent->debugClient().addMessage( "Sayw" );
            agent->addSayMessage( new WaitRequestMessage() );
        }
    }

    agent->setNeckAction( new Neck_ScanField() );
}

/*-------------------------------------------------------------------*/
/*!
  把球踢向本方罚球区一侧的"远端"落点，拉开对方防守空间。
  计算目标点、首步球速与踢球力度/角度后执行一步踢。基于本地 wm。
 */
bool
Bhv_SetPlayGoalKick::doKickToFarSide( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();

    Vector2D target_point( ServerParam::i().ourPenaltyAreaLineX() - 5.0,
                           ServerParam::i().penaltyAreaHalfWidth() );
    if ( wm.ball().pos().y > 0.0 )
    {
        target_point.y *= -1.0;
    }

    double ball_move_dist = wm.ball().pos().dist( target_point );
    double ball_first_speed = calc_first_term_geom_series_last( 0.7,
                                                                ball_move_dist,
                                                                ServerParam::i().ballDecay() );
    ball_first_speed = std::min( ServerParam::i().ballSpeedMax(),
                                 ball_first_speed );
    ball_first_speed = std::min( wm.self().kickRate() * ServerParam::i().maxPower(),
                                 ball_first_speed );

    Vector2D accel = target_point - wm.ball().pos();
    accel.setLength( ball_first_speed );

    double kick_power = std::min( ServerParam::i().maxPower(),
                                  accel.r() / wm.self().kickRate() );
    AngleDeg kick_angle = accel.th();


    dlog.addText( Logger::TEAM,
                  __FILE__" (doKickToFarSide) target=(%.2f %.2f) dist=%.3f ball_speed=%.3f",
                  target_point.x, target_point.y,
                  ball_move_dist,
                  ball_first_speed );
    dlog.addText( Logger::TEAM,
                  __FILE__" (doKickToFarSide) kick_power=%f kick_angle=%.1f",
                  kick_power,
                  kick_angle.degree() );

    agent->doKick( kick_power, kick_angle - wm.self().body() );

    agent->setNeckAction( new Neck_ScanField() );
    return true;
}
