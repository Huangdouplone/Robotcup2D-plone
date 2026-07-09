// -*-c++-*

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

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "bhv_set_play_corner_kick.h"

#include "bhv_set_play.h"
#include "strategy.h"
#include "bhv_go_to_static_ball.h"
#include "intention_wait_after_set_play_kick.h"

#include <rcsc/action/basic_actions.h>
#include <rcsc/action/body_go_to_point.h>
#include <rcsc/action/body_kick_one_step.h>
#include <rcsc/action/body_turn_to_point.h>
#include <rcsc/action/body_turn_to_ball.h>
#include <rcsc/action/neck_scan_field.h>
#include <rcsc/action/neck_turn_to_ball_or_scan.h>

#include <rcsc/player/player_agent.h>
#include <rcsc/player/player_object.h>
#include <rcsc/player/abstract_player_object.h>
#include <rcsc/player/debug_client.h>

#include <rcsc/common/logger.h>
#include <rcsc/common/server_param.h>
#include <rcsc/math_util.h>

#include <algorithm>

using namespace rcsc;

namespace {

/*---------------------------------------------------------------*/
/*!
  count opponents that are (visibly) near a point — used to judge
  how marked a near/far post zone is. Only trusts recently seen
  opponents (posCount small) so we never rely on stale/omniscient data.
*/
int
countOpponentsNear( const WorldModel & wm,
                    const Vector2D & point,
                    const double radius )
{
    int n = 0;
    const PlayerPtrCont & oppos = wm.opponentsFromBall();
    for ( PlayerPtrCont::const_iterator it = oppos.begin();
          it != oppos.end(); ++it )
    {
        if ( ! (*it) ) continue;
        if ( (*it)->posCount() > 10 ) continue; // not reliably visible
        if ( (*it)->pos().dist( point ) < radius ) ++n;
    }
    return n;
}

/*---------------------------------------------------------------*/
/*!
  find a nearby SideBack / OffensiveHalf teammate for a short corner.
  Uses only locally visible teammate data (ourPlayer + posCount check).
*/
const AbstractPlayerObject *
findShortCornerMate( const WorldModel & wm )
{
    const Vector2D & ball = wm.ball().pos();
    double best_dist = 14.0;
    const AbstractPlayerObject * best = nullptr;

    for ( int unum = 2; unum <= 11; ++unum )
    {
        if ( unum == wm.self().unum() ) continue;
        // only SideBack (4/5) and OffensiveHalf (7/8) are short-corner options
        if ( unum != 4 && unum != 5 && unum != 7 && unum != 8 ) continue;

        const AbstractPlayerObject * p = wm.ourPlayer( unum );
        if ( ! p ) continue;
        if ( p->posCount() > 10 ) continue;       // not visible

        double d = p->pos().dist( ball );
        if ( d < best_dist )
        {
            best_dist = d;
            best = p;
        }
    }
    return best;
}

/*---------------------------------------------------------------*/
/*!
  simple passing-lane clearance test against visible opponents.
*/
bool
laneClear( const WorldModel & wm,
           const Vector2D & from,
           const Vector2D & to,
           const double tolerance )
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

 */
bool
Bhv_SetPlayCornerKick::execute( PlayerAgent * agent )
{
    dlog.addText( Logger::TEAM,
                  __FILE__": Bhv_SetPlayCornerKick" );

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

 */
void
Bhv_SetPlayCornerKick::doKick( PlayerAgent * agent )
{
    dlog.addText( Logger::TEAM,
                  __FILE__": (doKick)" );

    const WorldModel & wm = agent->world();

    //
    // go to the ball position (approach from the field side, kick inward)
    //
    if ( Bhv_GoToStaticBall( 0.0 ).execute( agent ) )
    {
        return;
    }

    //
    // wait for teammates to arrive in the box (unless forced)
    //
    if ( doKickWait( agent ) )
    {
        return;
    }

    const double max_ball_speed = wm.self().kickRate() * ServerParam::i().maxPower();

    //
    // ----- corner-kick tactic selection (visible data only) -----
    //
    const Vector2D ball_pos = wm.ball().pos();
    const double goal_x = ServerParam::i().pitchHalfLength();   // 52.5
    // near post = the post on the same side as the ball; far post = opposite
    const double post_y = ( ball_pos.y > 0.0 ? 7.5 : -7.5 );
    const double far_post_y = -post_y;

    Vector2D near_post_target( goal_x - 4.0, post_y );
    Vector2D far_post_target( goal_x - 4.0, far_post_y );

    Vector2D target_point;
    double ball_speed = 0.0;
    std::string tactic = "NearPost";

    //
    // ③ short corner: a visible SB/OH right next to the ball, clear lane,
    //    and the direct cross is heavily contested.
    //
    const AbstractPlayerObject * short_mate = findShortCornerMate( wm );
    const int near_block = countOpponentsNear( wm, near_post_target, 6.0 );
    const int far_block  = countOpponentsNear( wm, far_post_target, 6.0 );
    const bool cross_contested = ( near_block + far_block ) >= 4;

    if ( short_mate
         && laneClear( wm, ball_pos, short_mate->pos(), 2.5 )
         && cross_contested )
    {
        target_point = short_mate->pos();
        tactic = "ShortCorner";

        // moderate pace so the teammate can control it
        double d = ball_pos.dist( target_point );
        int reach = std::max( 8, static_cast< int >( std::ceil( d / 8.0 ) ) );
        ball_speed = calc_first_term_geom_series( d,
                                                  ServerParam::i().ballDecay(),
                                                  reach );
    }
    else
    {
        //
        // ① / ② near-post or far-post cross: pick the less-marked post
        //
        if ( far_block < near_block )
        {
            target_point = far_post_target;
            tactic = "FarPost";
        }
        else
        {
            target_point = near_post_target;
            tactic = "NearPost";
        }

        // fast cross into the box
        double d = ball_pos.dist( target_point );
        int reach = static_cast< int >( std::ceil( calc_length_geom_series( max_ball_speed,
                                                                            d,
                                                                            ServerParam::i().ballDecay() ) ) );
        if ( reach > 3 )
        {
            ball_speed = calc_first_term_geom_series( d,
                                                      ServerParam::i().ballDecay(),
                                                      reach );
        }
        else
        {
            ball_speed = calc_first_term_geom_series_last( 1.4,
                                                           d,
                                                           ServerParam::i().ballDecay() );
        }
    }

    ball_speed = std::min( ball_speed, max_ball_speed );

    agent->debugClient().addMessage( "Corner:%s", tactic.c_str() );
    agent->debugClient().setTarget( target_point );
    dlog.addText( Logger::TEAM,
                  __FILE__": (doKick) %s -> (%.1f %.1f) speed=%.2f",
                  tactic.c_str(), target_point.x, target_point.y, ball_speed );

    Body_KickOneStep( target_point, ball_speed ).execute( agent );
    agent->setIntention( new IntentionWaitAfterSetPlayKick() );
    agent->setNeckAction( new Neck_ScanField() );
}

/*-------------------------------------------------------------------*/
/*!

 */
bool
Bhv_SetPlayCornerKick::doKickWait( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();

    dlog.addText( Logger::TEAM,
                  __FILE__": (doKickWait)" );

    const int real_set_play_count
        = static_cast< int >( wm.time().cycle() - wm.lastSetPlayStartTime().cycle() );

    if ( real_set_play_count >= ServerParam::i().dropBallTime() - 5 )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (doKickWait) force kick mode" );
        return false;
    }

    const Vector2D face_point( 40.0, 0.0 );
    const AngleDeg face_angle = ( face_point - wm.self().pos() ).th();

    if ( wm.time().stopped() != 0 )
    {
        Body_TurnToPoint( face_point ).execute( agent );
        agent->setNeckAction( new Neck_ScanField() );
        return true;
    }

    if ( Bhv_SetPlay::is_delaying_tactics_situation( agent ) )
    {
        Body_TurnToPoint( face_point ).execute( agent );
        agent->setNeckAction( new Neck_ScanField() );
        return true;
    }

    if ( wm.teammatesFromBall().empty() )
    {
        Body_TurnToPoint( face_point ).execute( agent );
        agent->setNeckAction( new Neck_ScanField() );
        return true;
    }

    // corners: give attackers a couple of extra cycles to arrive in the box
    if ( wm.setplayCount() <= 4 )
    {
        Body_TurnToPoint( face_point ).execute( agent );
        agent->setNeckAction( new Neck_ScanField() );
        return true;
    }

    if ( wm.setplayCount() >= 15
         && wm.seeTime() == wm.time()
         && wm.self().stamina() > ServerParam::i().staminaMax() * 0.6 )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (doKickWait) force kick mode (late)" );
        return false;
    }

    if ( ( face_angle - wm.self().body() ).abs() > 5.0 )
    {
        Body_TurnToPoint( face_point ).execute( agent );
        agent->setNeckAction( new Neck_ScanField() );
        return true;
    }

    if ( wm.seeTime() != wm.time()
         || wm.self().stamina() < ServerParam::i().staminaMax() * 0.9 )
    {
        Body_TurnToBall().execute( agent );
        agent->setNeckAction( new Neck_ScanField() );
        return true;
    }

    return false;
}

/*-------------------------------------------------------------------*/
/*!

 */
void
Bhv_SetPlayCornerKick::doMove( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();

    dlog.addText( Logger::TEAM,
                  __FILE__": (doMove)" );

    Vector2D target_point = Strategy::i().getPosition( wm.self().unum() );

    //
    // small pseudo-random sidestep if an opponent is right on top of us,
    // so corner positioning is not perfectly predictable (matches the
    // existing kick-in / free-kick dodge pattern).
    //
    if ( wm.setplayCount() > 0
         && wm.self().stamina() > ServerParam::i().staminaMax() * 0.9 )
    {
        const PlayerObject * nearest_opp = wm.getOpponentNearestToSelf( 5 );

        if ( nearest_opp && nearest_opp->distFromSelf() < 3.0 )
        {
            Vector2D add_vec = ( wm.ball().pos() - target_point );
            add_vec.setLength( 3.0 );

            long rand_val = ( wm.time().cycle()
                              * wm.self().unum()
                              * 2654435761u ) % 3;
            if ( rand_val == 1 )
            {
                target_point += add_vec.rotatedVector( 90.0 );
            }
            else if ( rand_val == 2 )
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

    target_point.x = std::min( target_point.x,
                               wm.offsideLineX() - 0.5 );

    double dash_power = Bhv_SetPlay::get_set_play_dash_power( agent );
    double dist_thr = wm.ball().distFromSelf() * 0.07;
    if ( dist_thr < 1.0 ) dist_thr = 1.0;

    agent->debugClient().addMessage( "CornerMove" );
    agent->debugClient().setTarget( target_point );

    if ( ! Body_GoToPoint( target_point,
                           dist_thr,
                           dash_power
                           ).execute( agent ) )
    {
        Body_TurnToBall().execute( agent );
    }

    agent->setNeckAction( new Neck_TurnToBallOrScan() );
}
