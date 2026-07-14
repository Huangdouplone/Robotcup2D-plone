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

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "role_side_half.h"

#include "bhv_chain_action.h"
#include "bhv_basic_offensive_kick.h"

#include "fm_params.h"
#include "tactical_context.h"
#include "voronoi_positioning.h"
#include "formation_coverage.h"
#include "bhv_basic_tackle.h"
#include "strategy.h"

#include <rcsc/player/player_agent.h>
#include <rcsc/player/intercept_table.h>
#include <rcsc/player/debug_client.h>

#include <rcsc/common/logger.h>
#include <rcsc/common/server_param.h>

#include <rcsc/action/basic_actions.h>
#include <rcsc/action/body_go_to_point.h>
#include <rcsc/action/body_intercept.h>
#include <rcsc/action/neck_turn_to_ball.h>
#include <rcsc/action/neck_turn_to_ball_or_scan.h>
#include <rcsc/action/neck_turn_to_low_conf_teammate.h>

#include "neck_offensive_intercept_neck.h"
#include "neck_default_intercept_neck.h"

#include <algorithm>

using namespace rcsc;

const std::string RoleSideHalf::NAME( "SideHalf" );

/*-------------------------------------------------------------------*/
/*!

 */
namespace {
rcss::RegHolder role = SoccerRole::creators().autoReg( &RoleSideHalf::create,
                                                       RoleSideHalf::NAME );
}

/*-------------------------------------------------------------------*/
/*!

 */
bool
RoleSideHalf::execute( PlayerAgent * agent )
{
    bool kickable = agent->world().self().isKickable();
    if ( agent->world().existKickableTeammate()
         && agent->world().teammatesFromBall().front()->distFromBall()
         < agent->world().ball().distFromSelf() )
    {
        kickable = false;
    }

    if ( kickable )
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
RoleSideHalf::doKick( PlayerAgent * agent )
{
    if ( Bhv_ChainAction().execute( agent ) )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (execute) do chain action" );
        agent->debugClient().addMessage( "ChainAction" );
        return;
    }

    Bhv_BasicOffensiveKick().execute( agent );
}

/*-------------------------------------------------------------------*/
/*!

 */
void
RoleSideHalf::doMove( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();

    // === 战术角色评估 ===
    const int self_unum = wm.self().unum();
    const TacticalRole tactical = TacticalContext::instance().evaluate(
        wm, self_unum );
    agent->debugClient().addMessage( "SH_%s",
        TacticalContext::roleName( tactical ) );

    //--- 1. Tackle (reuse OH tackle probability) ---
    if ( Bhv_BasicTackle( fm::tackleProb( fm::POS_OH ), 85.0 ).execute( agent ) )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": SideHalf tackle" );
        agent->debugClient().addMessage( "SideHalfTackle" );
        return;
    }

    //--- 2. Intercept ---
    const int self_min = wm.interceptTable()->selfReachCycle();

    if ( self_min <= 4 )
    {
        const Vector2D home_pos = Strategy::i().getPosition( self_unum );
        const Vector2D intercept_est = wm.ball().inertiaPoint( self_min );
        const double chase_dist = intercept_est.dist( home_pos );

        if ( chase_dist < 15.0 || self_min <= 1 )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": SideHalf intercept self_min=%d chase=%.1f", self_min, chase_dist );
            agent->debugClient().addMessage( "SideHalfIntercept" );

            Body_Intercept().execute( agent );
            agent->setNeckAction( new Neck_OffensiveInterceptNeck() );
            return;
        }
    }

    //--- 3. Dynamic positioning ---
    const Vector2D home_pos = Strategy::i().getPosition( self_unum );
    const double home_x = home_pos.x;
    const double home_y = home_pos.y;
    const Vector2D ball = wm.ball().pos();

    // X: track ball position relative to home
    double target_x = home_x + ( ball.x - home_x ) * 0.4;

    // Clamp X to [-30, 35]
    if ( target_x < -30.0 ) target_x = -30.0;
    if ( target_x >  35.0 ) target_x =  35.0;

    // Drop back for defense when ball is in own half
    if ( ball.x < -5.0 )
    {
        target_x -= 3.0;
    }

    // Push forward when ball is in final third
    if ( ball.x > 20.0 )
    {
        target_x += 5.0;
    }

    // Offside constraint
    if ( target_x > wm.offsideLineX() - 1.0 )
    {
        target_x = wm.offsideLineX() - 1.0;
    }

    // Y: maintain width (home weighted + ball influence)
    double target_y = home_y * 0.75 + ball.y * 0.25;

    // Clamp Y to [-28, 28]
    if ( target_y < -28.0 ) target_y = -28.0;
    if ( target_y >  28.0 ) target_y =  28.0;

    Vector2D base_target( target_x, target_y );

    // ─── Offset from formation ───
    Vector2D offset = base_target - home_pos;
    double max_offset_x = TacticalContext::getRoleMaxOffsetX( tactical );
    double max_offset_y = TacticalContext::getRoleMaxOffsetY( tactical );

    // ─── Spring decay ───
    int role_duration = TacticalContext::instance().getRoleDuration( self_unum );
    double spring_decay = 1.0;
    if ( role_duration > 15 )       spring_decay = 0.75;
    else if ( role_duration > 5 )   spring_decay = 0.88;
    else                            spring_decay = 0.95;

    //--- 3.5 Tactical role: SUPPORT / OVERLAP (offset model)
    if ( tactical == TACTICAL_OVERLAP )
    {
        double overlap_x = std::min( target_x + 12.0, 38.0 );
        double overlap_y = ( home_y > 0 ? 28.0 : -28.0 );
        if ( overlap_x > wm.offsideLineX() - 1.0 )
            overlap_x = wm.offsideLineX() - 1.0;
        Vector2D overlap_target( overlap_x, overlap_y );
        offset = overlap_target - home_pos;

        if ( offset.x >  max_offset_x ) offset.x =  max_offset_x;
        if ( offset.x < -max_offset_x ) offset.x = -max_offset_x;
        if ( offset.y >  max_offset_y ) offset.y =  max_offset_y;
        if ( offset.y < -max_offset_y ) offset.y = -max_offset_y;

        offset *= spring_decay;

        Vector2D final_target = home_pos + offset;

        if ( final_target.x > 51.5 ) final_target.x = 51.5;
        if ( final_target.y > 33.5 ) final_target.y = 33.5;
        if ( final_target.y < -33.5 ) final_target.y = -33.5;

        dlog.addText( Logger::TEAM,
                      __FILE__": SH OVERLAP to (%.1f, %.1f)",
                      final_target.x, final_target.y );
        agent->debugClient().addMessage( "SH_Ovlap" );

        if ( ! Body_GoToPoint( final_target, 1.5,
                               ServerParam::i().maxDashPower()
                               ).execute( agent ) )
        {
            Body_TurnToBall().execute( agent );
        }
        agent->setNeckAction( new Neck_TurnToBall() );
        return;
    }
    else if ( tactical == TACTICAL_SUPPORT )
    {
        Vector2D support_target( wm.ball().pos().x - 5.0, target_y );
        if ( support_target.x < -30.0 ) support_target.x = -30.0;
        offset = support_target - home_pos;

        if ( offset.x >  max_offset_x ) offset.x =  max_offset_x;
        if ( offset.x < -max_offset_x ) offset.x = -max_offset_x;
        if ( offset.y >  max_offset_y ) offset.y =  max_offset_y;
        if ( offset.y < -max_offset_y ) offset.y = -max_offset_y;

        offset *= spring_decay;

        Vector2D final_target = home_pos + offset;

        if ( final_target.x > 51.5 ) final_target.x = 51.5;
        if ( final_target.y > 33.5 ) final_target.y = 33.5;
        if ( final_target.y < -33.5 ) final_target.y = -33.5;

        dlog.addText( Logger::TEAM,
                      __FILE__": SH SUPPORT to (%.1f, %.1f)",
                      final_target.x, final_target.y );
        agent->debugClient().addMessage( "SH_Supp" );

        if ( ! Body_GoToPoint( final_target, 2.0,
                               Strategy::get_normal_dash_power( wm ) * 0.9
                               ).execute( agent ) )
        {
            Body_TurnToBall().execute( agent );
        }
        agent->setNeckAction( new Neck_TurnToBallOrScan() );
        return;
    }

    // ─── Apply offset clamps ───
    if ( offset.x >  max_offset_x ) offset.x =  max_offset_x;
    if ( offset.x < -max_offset_x ) offset.x = -max_offset_x;
    if ( offset.y >  max_offset_y ) offset.y =  max_offset_y;
    if ( offset.y < -max_offset_y ) offset.y = -max_offset_y;

    // ─── Voronoi 间距优化扩展到 SUPPORT / COVER (保持队形间距, 不扎堆) ───
    if ( tactical == TACTICAL_HOLD_POSITION
         || tactical == TACTICAL_SUPPORT
         || tactical == TACTICAL_COVER )
    {
        Vector2D voronoi_pos = VoronoiPositioning::computeOptimalPosition(
            wm, self_unum, home_pos + offset );
        offset = voronoi_pos - home_pos;
    }

    offset *= spring_decay;

    // ─── Coordination offset ───
    Vector2D coord_offset = TacticalContext::computeGapFillOffset( wm, self_unum, tactical );

    // ─── 智能阵型覆盖（HOLD/SUPPORT/COVER）───
    Vector2D target;
    if ( tactical == TACTICAL_HOLD_POSITION
         || tactical == TACTICAL_SUPPORT
         || tactical == TACTICAL_COVER )
    {
        target = FormationCoverage::decidePosition( wm, wm.self().unum() );
    }
    else
    {
        target = home_pos + offset + coord_offset;
    }

    const double dash_power = Strategy::get_normal_dash_power( wm );

    dlog.addText( Logger::TEAM,
                  __FILE__": SideHalf target=(%.1f %.1f) home=(%.1f %.1f) ball=(%.1f %.1f)",
                  target.x, target.y, home_x, home_y, ball.x, ball.y );

    agent->debugClient().addMessage( "SideHalfMove" );
    agent->debugClient().setTarget( target );

    // Final field boundary clamp (pitch: x=[-52.5,52.5] y=[-34,34])
    Vector2D clamped_target = target;
    if ( clamped_target.x < -51.5 ) clamped_target.x = -51.5;
    if ( clamped_target.x >  51.5 ) clamped_target.x =  51.5;
    if ( clamped_target.y < -33.5 ) clamped_target.y = -33.5;
    if ( clamped_target.y >  33.5 ) clamped_target.y =  33.5;

    //--- 4. Normal: move toward target ---
    if ( ! Body_GoToPoint( clamped_target, 2.0, dash_power ).execute( agent ) )
    {
        Body_TurnToBall().execute( agent );
    }

    // Neck action
    if ( wm.existKickableOpponent()
         && wm.ball().distFromSelf() < 18.0 )
    {
        agent->setNeckAction( new Neck_TurnToBall() );
    }
    else
    {
        agent->setNeckAction( new Neck_TurnToBallOrScan() );
    }
}
