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
 * 文件：bhv_set_play_kick_in.cpp
 * 作用：我方界外球（kick-in）的踢球者与跑位者行为。
 * 所属子系统：行为层（bhv_*）/ 死球分支（界外球）。
 * 关键类/函数：
 *   - Bhv_SetPlayKickIn::execute()：is_kicker() 为真则 doKick()，否则 doMove()。
 *   - doKick()：先尝试快发（setplayCount<2 且有前向好传球）；否则等待后按"前场/后场"选择
 *     最佳传球队友一步出球；兜底依次尝试 ActionChain、传给最近队友、带球推进或踢向对方半场
 *     角落解围。
 *   - doKickWait()：等待队友落位，超时/僵局强制开球。
 *   - doMove()：非踢球者按阵型位跑位，近身对方时用伪随机横移躲避，并视情况发 Wait 请求、
 *     切换视角/转头动作。
 *   - 匿名命名空间辅助 laneClearKickIn()：界外球前向/安全传球的线路畅通检测。
 * 关键设计点：
 *   - 前场（x>0）允许更远距离传球以推进；后场（x<0）限制回传长球避免危险。
 *   - 仅基于本地可见（posCount<=10）的对手/队友数据决策。
 */

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "bhv_set_play_kick_in.h"

#include "strategy.h"

#include "bhv_set_play.h"
#include "bhv_go_to_static_ball.h"
#include "bhv_chain_action.h"

#include "intention_wait_after_set_play_kick.h"

#include <rcsc/action/basic_actions.h>
#include <rcsc/action/body_go_to_point.h>
#include <rcsc/action/body_kick_one_step.h>
#include <rcsc/action/body_kick_collide_with_ball.h>
#include <rcsc/action/body_advance_ball.h>
#include <rcsc/action/body_pass.h>
#include <rcsc/action/neck_scan_field.h>
#include <rcsc/action/neck_turn_to_ball_or_scan.h>
#include <rcsc/action/view_wide.h>

#include <rcsc/player/player_agent.h>
#include <rcsc/player/player_object.h>
#include <rcsc/player/abstract_player_object.h>
#include <rcsc/player/debug_client.h>
#include <rcsc/player/say_message_builder.h>

#include <rcsc/common/logger.h>
#include <rcsc/common/server_param.h>

#include <rcsc/math_util.h>

#include <algorithm>
#include <limits>

using namespace rcsc;

namespace {

/*---------------------------------------------------------------*/
/*!
  针对可见对手的传球线路畅通性检测，用于界外球的前向/安全传球选择。
*/
bool
laneClearKickIn( const WorldModel & wm,
                 const Vector2D & from,
                 const Vector2D & to,
                 const double tolerance = 2.5 )
{
    const Vector2D dir = to - from;
    const double len = dir.r();
    if ( len < 0.01 ) return true;

    const Vector2D unit = dir / len;
    const PlayerPtrCont & oppos = wm.opponentsFromBall();
    for ( PlayerPtrCont::const_iterator it = oppos.begin();
          it != oppos.end(); ++it )
    {
        if ( ! (*it) ) continue;
        if ( (*it)->posCount() > 10 ) continue;

        const Vector2D rel = (*it)->pos() - from;
        const double proj = rel.innerProduct( unit );
        if ( proj < 0.0 || proj > len ) continue;

        const Vector2D perp = rel - unit * proj;
        if ( perp.r() < tolerance ) return false;
    }
    return true;
}

} // namespace

/*-------------------------------------------------------------------*/
/*!
  执行动作：若本球员为踢球者则执行 doKick()，否则执行 doMove()。
 */
bool
Bhv_SetPlayKickIn::execute( PlayerAgent * agent )
{
    dlog.addText( Logger::TEAM,
                  __FILE__": Bhv_SetPlayKickIn" );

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
  界外球踢球者主逻辑：先尝试快发；到位后等待，再按"前场/后场"选择最佳传球队友
  一步出球；兜底依次尝试 ActionChain、传给最近队友、带球推进或踢向对方半场角落解围。
  基于本地 wm。
 */
void
Bhv_SetPlayKickIn::doKick( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();

    //
    // Go to kick position
    // 中文：走到踢球位置
    //
    AngleDeg ball_place_angle = ( wm.ball().pos().y > 0.0
                                  ? -90.0
                                  : 90.0 );
    if ( Bhv_GoToStaticBall( ball_place_angle ).execute( agent ) )
    {
        return;
    }

    //
    // Quick restart (setplayCount < 2)
    // 中文：快发（setplayCount < 2）
    //
    {
        Vector2D qp;
        double qsp = 0.0;
        int qrecv = 0;
        const double qmax = wm.self().kickRate() * ServerParam::i().maxPower();
        if ( Body_Pass::get_best_pass( wm, &qp, &qsp, &qrecv )
             && qsp < qmax * 1.05 )
        {
            agent->debugClient().addMessage( "KickIn:Quick" );
            agent->debugClient().setTarget( qp );
            dlog.addText( Logger::TEAM,
                          __FILE__": (doKick) quick restart to (%.1f %.1f) speed=%.2f",
                          qp.x, qp.y, qsp );
            Body_KickOneStep( qp, qsp ).execute( agent );
            agent->setIntention( new IntentionWaitAfterSetPlayKick() );
            agent->setNeckAction( new Neck_ScanField() );
            return;
        }
    }

    //
    // wait
    // 中文：等待
    //

    if ( doKickWait( agent ) )
    {
        return;
    }

    //
    // Kick ball
    // 中文：踢球
    //

    const double max_ball_speed = wm.self().kickRate() * ServerParam::i().maxPower();

    //
    // Front/rear field throw-in decision
    // 中文：前场 / 后场界外球决策
    //
    {
        // Own half: x < 0 (defense); opponent half: x > 0 (attack)
        // 中文：本方半场：x < 0（后场）；对方半场：x > 0（前场）
        const bool in_front_court = wm.self().pos().x > 0.0;

        const PlayerPtrCont & mates = wm.teammatesFromBall();
        const double max_pass_dist = in_front_court ? 35.0 : 15.0;

        Vector2D target_point;
        double ball_speed = 0.0;
        int receiver_unum = 0;
        double best_score = -1e9;
        bool found = false;

        for ( PlayerPtrCont::const_iterator it = mates.begin();
              it != mates.end(); ++it )
        {
            const PlayerObject * m = (*it);
            if ( ! m ) continue;
            if ( m->unum() == wm.self().unum() ) continue;
            if ( m->posCount() > 10 ) continue;
            const double d = m->distFromSelf();
            if ( d < 1.0 || d > max_pass_dist ) continue;

            const Vector2D recv = m->inertiaFinalPoint();
            if ( ! laneClearKickIn( wm, wm.ball().pos(), recv ) ) continue;

            const double advance = recv.x - wm.self().pos().x;
            double score = 0.0;
            if ( in_front_court )
            {
                if ( advance < 5.0 ) continue;
                // Must advance toward opponent goal
                // 中文：必须向对方球门方向推进
                score = advance * 3.0 - d * 0.3 - m->posCount() * 1.0;
                // v5.1: was 2.0, stronger forward preference
                // 中文：v5.1：原为 2.0，更强的向前倾向
            }
            else
            {
                if ( advance < -8.0 ) continue;
                // Avoid dangerous long pass from back
                // 中文：避免危险的后场长传
                score = -d * 1.0 - m->posCount() * 2.0 + advance * 0.5;
            }

            if ( score > best_score )
            {
                best_score = score;
                target_point = recv;
                receiver_unum = m->unum();
                found = true;
            }
        }

        if ( found )
        {
            double ball_move_dist = wm.ball().pos().dist( target_point );
            int ball_reach_step
                = static_cast< int >( std::ceil( calc_length_geom_series( max_ball_speed,
                                                                          ball_move_dist,
                                                                          ServerParam::i().ballDecay() ) ) );
            if ( ball_reach_step > 3 )
            {
                ball_speed = calc_first_term_geom_series( ball_move_dist,
                                                          ServerParam::i().ballDecay(),
                                                          ball_reach_step );
            }
            else
            {
                ball_speed = calc_first_term_geom_series_last( 1.4,
                                                               ball_move_dist,
                                                               ServerParam::i().ballDecay() );
                ball_reach_step
                    = static_cast< int >( std::ceil( calc_length_geom_series( ball_speed,
                                                                              ball_move_dist,
                                                                              ServerParam::i().ballDecay() ) ) );
            }
            ball_speed = std::min( ball_speed, max_ball_speed );

            agent->debugClient().addMessage( "KickIn:%s",
                                             in_front_court ? "FrontPass" : "BackPass" );
            agent->debugClient().setTarget( target_point );
            dlog.addText( Logger::TEAM,
                          __FILE__": (doKick) %s pass to unum=%d (%.1f %.1f) speed=%.2f",
                          in_front_court ? "front" : "back",
                          receiver_unum, target_point.x, target_point.y, ball_speed );
            Body_KickOneStep( target_point, ball_speed ).execute( agent );
            agent->setIntention( new IntentionWaitAfterSetPlayKick() );
            agent->setNeckAction( new Neck_ScanField() );
            return;
        }
    }

    //
    // Default action chain (pass / dribble / shoot).
    // 中文：默认链式动作（传球 / 带球 / 射门）
    //
    if ( Bhv_ChainAction().execute( agent ) )
    {
        agent->setIntention( new IntentionWaitAfterSetPlayKick() );
        agent->debugClient().addMessage( "KickIn:Chain" );
        return;
    }
    // {
    //     Vector2D target_point;
    //     double ball_speed = 0.0;
    //     if  ( Body_Pass::get_best_pass( wm,
    //                                     &target_point,
    //                                     &ball_speed,
    //                                     NULL )
    //           && target_point.x > -35.0
    //           && target_point.x < 50.0 )
    //     {
    //         agent->debugClient().addMessage( "KickIn:Pass" );
    // // enforce one step kick
    // 中文：强制单步踢球
    //         ball_speed = std::min( ball_speed, max_ball_speed );
    //         dlog.addText( Logger::TEAM,
    //                       __FILE__": pass to (%.1f, %.1f) ball_speed+%.1f",
    //                       target_point.x, target_point.y,
    //                       ball_speed );
    //         Body_KickOneStep( target_point,
    //                           ball_speed
    //                           ).execute( agent );
    //         agent->setNeckAction( new Neck_ScanField() );
    //         return;
    //     }
    // }

    //
    // Kick to nearest teammate
    // 中文：踢给最近的队友
    //
    {
        const PlayerObject * receiver = wm.getTeammateNearestToBall( 10 );
        if ( receiver
             && receiver->distFromBall() < 10.0
             && receiver->pos().absX() < ServerParam::i().pitchHalfLength()
             && receiver->pos().absY() < ServerParam::i().pitchHalfWidth() )
        {
            Vector2D target_point = receiver->inertiaFinalPoint();
            target_point.x += 0.5;

            double ball_move_dist = wm.ball().pos().dist( target_point );
            int ball_reach_step
                = static_cast< int >( std::ceil( calc_length_geom_series( max_ball_speed,
                                                                          ball_move_dist,
                                                                          ServerParam::i().ballDecay() ) ) );
            double ball_speed = 0.0;
            if ( ball_reach_step > 3 )
            {
                ball_speed = calc_first_term_geom_series( ball_move_dist,
                                                          ServerParam::i().ballDecay(),
                                                          ball_reach_step );
            }
            else
            {
                ball_speed = calc_first_term_geom_series_last( 1.4,
                                                               ball_move_dist,
                                                               ServerParam::i().ballDecay() );
                ball_reach_step
                    = static_cast< int >( std::ceil( calc_length_geom_series( ball_speed,
                                                                              ball_move_dist,
                                                                              ServerParam::i().ballDecay() ) ) );
            }

            ball_speed = std::min( ball_speed, max_ball_speed );

            agent->debugClient().addMessage( "KickIn:ForcePass%.3f", ball_speed );
            agent->debugClient().setTarget( target_point );

            dlog.addText( Logger::TEAM,
                          __FILE__":  kick to nearest teammate (%.1f %.1f) speed=%.2f",
                          target_point.x, target_point.y,
                          ball_speed );
            Body_KickOneStep( target_point,
                              ball_speed
                              ).execute( agent );
            agent->setNeckAction( new Neck_ScanField() );
            return;
        }
    }

    //
    // Clear the ball
    // 中文：解围
    //

    //
    // Turn toward ball
    // 中文：转向球
    //

    if ( ( wm.ball().angleFromSelf() - wm.self().body() ).abs() > 1.5 )
    {
        agent->debugClient().addMessage( "KickIn:Advance:TurnToBall" );
        dlog.addText( Logger::TEAM,
                      __FILE__":  clear. turn to ball" );

        Body_TurnToBall().execute( agent );
        agent->setNeckAction( new Neck_ScanField() );
        return;
    }

    //
    // Dribble forward
    // 中文：带球推进
    //

    if ( wm.self().pos().x < 20.0 )
    {
        agent->debugClient().addMessage( "KickIn:Advance" );

        dlog.addText( Logger::TEAM,
                      __FILE__": advance(1)" );
        Body_AdvanceBall().execute( agent );
        agent->setNeckAction( new Neck_ScanField() );
        return;
    }

    //
    // Kick toward opponent half corner
    // 中文：踢向对方半场角落
    //
    {
        agent->debugClient().addMessage( "KickIn:ForceAdvance" );

        Vector2D target_point( ServerParam::i().pitchHalfLength() - 2.0,
                               ( ServerParam::i().pitchHalfWidth() - 5.0 )
                               * ( 1.0 - ( wm.self().pos().x
                                           / ServerParam::i().pitchHalfLength() ) ) );
        if ( wm.self().pos().y < 0.0 )
        {
            target_point.y *= -1.0;
        }
        // Force one-step kick
        // 中文：强制一步踢
        dlog.addText( Logger::TEAM,
                      __FILE__": advance(2) to (%.1f, %.1f)",
                      target_point.x, target_point.y );
        Body_KickOneStep( target_point,
                          ServerParam::i().ballSpeedMax()
                          ).execute( agent );
        agent->setNeckAction( new Neck_ScanField() );
    }
}

/*-------------------------------------------------------------------*/
/*!
  界外球等待逻辑：依据 setplayCount 阈值、对方球权拖延判定、是否面向场内、
  队友是否到齐等条件决定是否继续等待；达到强制开球条件返回 false。基于本地 wm。
 */
bool
Bhv_SetPlayKickIn::doKickWait( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();

    const int real_set_play_count
        = static_cast< int >( wm.time().cycle() - wm.lastSetPlayStartTime().cycle() );

    if ( real_set_play_count >= ServerParam::i().dropBallTime() - 5 )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (doKickWait) real set play count = %d > drop_time-10, force kick mode",
                      real_set_play_count );
        return false;
    }

    if ( Bhv_SetPlay::is_delaying_tactics_situation( agent ) )
    {
        agent->debugClient().addMessage( "KickIn:Delaying" );
        dlog.addText( Logger::TEAM,
                      __FILE__": (doKickWait) delaying" );

        Body_TurnToPoint( Vector2D( 0.0, 0.0 ) ).execute( agent );
        agent->setNeckAction( new Neck_ScanField() );
        return true;
    }

    if ( wm.teammatesFromBall().empty() )
    {
        agent->debugClient().addMessage( "KickIn:NoTeammate" );
        dlog.addText( Logger::TEAM,
                      __FILE__": (doKickWait) no teammate" );

        Body_TurnToPoint( Vector2D( 0.0, 0.0 ) ).execute( agent );
        agent->setNeckAction( new Neck_ScanField() );
        return true;
    }

    if ( wm.setplayCount() <= 3 )
    {
        agent->debugClient().addMessage( "KickIn:Wait%d", wm.setplayCount() );
        dlog.addText( Logger::TEAM,
                      __FILE__": (doKickWait) wait teammates" );

        Body_TurnToBall().execute( agent );
        agent->setNeckAction( new Neck_ScanField() );
        return true;
    }

    if ( wm.setplayCount() >= 15
         && wm.seeTime() == wm.time()
         && wm.self().stamina() > ServerParam::i().staminaMax() * 0.6 )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (doKickWait) set play count = %d, force kick mode",
                      wm.setplayCount() );
        return false;
    }

    if ( wm.seeTime() != wm.time()
         || wm.self().stamina() < ServerParam::i().staminaMax() * 0.9 )
    {
        Body_TurnToBall().execute( agent );
        agent->setNeckAction( new Neck_ScanField() );

        agent->debugClient().addMessage( "KickIn:Wait%d", wm.setplayCount() );
        dlog.addText( Logger::TEAM,
                      __FILE__": (doKickWait) no see or recover" );
        return true;
    }

    return false;
}

/*-------------------------------------------------------------------*/
/*!
  界外球非踢球者跑位：按阵型位跑位，近身对方时伪随机横移躲避，并视情况发 Wait 请求、
  切换视角/转头动作。基于本地 wm。
 */
void
Bhv_SetPlayKickIn::doMove( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();

    Vector2D target_point = Strategy::i().getPosition( wm.self().unum() );

    bool avoid_opponent = false;
    if ( wm.self().stamina() > ServerParam::i().staminaMax() * 0.9 )
    {
        const PlayerObject * nearest_opp = wm.getOpponentNearestToSelf( 5 );

        if ( nearest_opp
             && nearest_opp->pos().dist( target_point ) < 3.0 )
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
            avoid_opponent = true;
        }
    }

    double dash_power = Bhv_SetPlay::get_set_play_dash_power( agent );
    double dist_thr = wm.ball().distFromSelf() * 0.07;
    if ( dist_thr < 1.0 ) dist_thr = 1.0;

    agent->debugClient().addMessage( "KickInMove" );
    agent->debugClient().setTarget( target_point );

    double kicker_ball_dist = ( ! wm.teammatesFromBall().empty()
                                ? wm.teammatesFromBall().front()->distFromBall()
                                : 1000.0 );


    if ( ! Body_GoToPoint( target_point,
                           dist_thr,
                           dash_power
                           ).execute( agent ) )
    {
        // Already positioned
        // 中文：已经就位
        if ( kicker_ball_dist > 1.0 )
        {
            agent->doTurn( 120.0 );
        }
        else
        {
            Body_TurnToBall().execute( agent );
        }
    }

    Vector2D my_inertia = wm.self().inertiaFinalPoint();
    double wait_dist_buf = ( avoid_opponent
                             ? 10.0
                             : wm.ball().pos().dist( target_point ) * 0.2 + 6.0 );

    if ( my_inertia.dist( target_point ) > wait_dist_buf
         || wm.self().stamina() < rcsc::ServerParam::i().staminaMax() * 0.7 )
    {
        if ( ! wm.self().staminaModel().capacityIsEmpty() )
        {
            agent->debugClient().addMessage( "Sayw" );
            agent->addSayMessage( new WaitRequestMessage() );
        }
    }

    if ( kicker_ball_dist > 3.0 )
    {
        agent->setViewAction( new View_Wide() );
        agent->setNeckAction( new Neck_ScanField() );
    }
    else if ( wm.ball().distFromSelf() > 10.0
              || kicker_ball_dist > 1.0 )
    {
        agent->setNeckAction( new Neck_TurnToBallOrScan() );
    }
    else
    {
        agent->setNeckAction( new Neck_TurnToBall() );
    }
}
