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

#include "role_offensive_half.h"

#include "bhv_chain_action.h"
#include "bhv_basic_offensive_kick.h"

#include "fm_params.h"
#include "tactical_context.h"
#include "voronoi_positioning.h"
#include "formation_coverage.h"
#include "bhv_basic_tackle.h"
#include "strategy.h"

#include "neck_offensive_intercept_neck.h"
#include "neck_default_intercept_neck.h"

#include <rcsc/player/player_agent.h>
#include <rcsc/player/debug_client.h>
#include <rcsc/player/intercept_table.h>
#include <rcsc/player/player_object.h>

#include <rcsc/common/logger.h>
#include <rcsc/common/server_param.h>

#include <rcsc/action/basic_actions.h>
#include <rcsc/action/body_go_to_point.h>
#include <rcsc/action/body_intercept.h>
#include <rcsc/action/body_kick_one_step.h>
#include <rcsc/action/neck_turn_to_ball.h>
#include <rcsc/action/neck_turn_to_ball_or_scan.h>
#include <rcsc/action/neck_turn_to_low_conf_teammate.h>

#include <cmath>
#include <algorithm>

using namespace rcsc;

const std::string RoleOffensiveHalf::NAME( "OffensiveHalf" );

/*-------------------------------------------------------------------*/
/*!

 */
namespace {
rcss::RegHolder role = SoccerRole::creators().autoReg( &RoleOffensiveHalf::create,
                                                       RoleOffensiveHalf::NAME );
}

/*-------------------------------------------------------------------*/
/*!

 */
bool
RoleOffensiveHalf::execute( PlayerAgent * agent )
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
  \brief kick action for OH — playmaker distribution
 */
void
RoleOffensiveHalf::doKick( PlayerAgent * agent )
{
    /*--------------------------------------------------------*/
    // 1) Chain action — unified shoot/through-pass/dribble planning
    //
    // REMOVED: hardcoded long-range shot (self_x>20, |ball_y|<15,
    // dist<35) and through-ball to forwards 9/10/11.
    // The chain now evaluates:
    //   - Direct shooting (Shoot min=1)
    //   - Through passes via DirectPass at step 1+ (pass→pass→shoot)
    //   - Dribble sequences via SimpleDribble at step 1+
    // so it will choose the optimal distribution without role-level
    // bypassing that previously skipped chain evaluation entirely.
    /*--------------------------------------------------------*/
    if ( Bhv_ChainAction().execute( agent ) )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (doKick) chain action" );
        agent->debugClient().addMessage( "OH_ChainAction" );
        return;
    }

    /*--------------------------------------------------------*/
    // 2) Default: basic offensive kick
    /*--------------------------------------------------------*/
    dlog.addText( Logger::TEAM,
                  __FILE__": (doKick) basic offensive kick" );
    agent->debugClient().addMessage( "OH_BasicOffKick" );
    Bhv_BasicOffensiveKick().execute( agent );
}

/*-------------------------------------------------------------------*/
/*!
  \brief move action for OH — box-to-box midfielder
 */
void
RoleOffensiveHalf::doMove( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();
    const int self_unum = wm.self().unum();

    // === 战术角色评估 ===
    const TacticalRole tactical = TacticalContext::instance().evaluate(
        wm, self_unum );
    agent->debugClient().addMessage( "OH_%s",
        TacticalContext::roleName( tactical ) );

    /*--------------------------------------------------------*/
    // 1) Tackle with FM-derived OH probability (0.55)
    if ( Bhv_BasicTackle( fm::tackleProb( fm::POS_OH ), 85.0 ).execute( agent ) )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) tackle" );
        return;
    }

    /*--------------------------------------------------------*/
    // 2) Intercept — only when self can reach in <= 4 cycles
    //    AND ball is on our half (ball.x < -20)
    const int self_min = wm.interceptTable()->selfReachCycle();
    const Vector2D ball_pos = wm.ball().pos();

    if ( ! wm.existKickableTeammate()
         && self_min <= 4
         && ball_pos.x < -20.0
         && self_min <= wm.interceptTable()->teammateReachCycle() )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) intercept self_min=%d ball_x=%.1f",
                      self_min, ball_pos.x );
        agent->debugClient().addMessage( "OH_Intercept" );

        Body_Intercept().execute( agent );
        agent->setNeckAction( new Neck_OffensiveInterceptNeck() );
        return;
    }

    /*--------------------------------------------------------*/
    // 3) Dynamic positioning — blend formation home with ball context
    //
    // FIX: previously used `home_x - 10.0` in defense, causing OH to
    // collapse onto the defensive line and rendering the formation
    // file useless. Now we blend home_x with a small defensive offset
    // so the formation structure is preserved.
    //
    const Vector2D home_pos = Strategy::i().getPosition( self_unum );
    const double home_x = home_pos.x;
    const double home_y = home_pos.y;
    const double ball_y = ball_pos.y;

    double target_x;

    if ( ball_pos.x < -10.0 )
    {
        target_x = home_x - 3.0;
    }
    else if ( ball_pos.x <= 10.0 )
    {
        target_x = home_x;
    }
    else
    {
        target_x = home_x + 10.0;
    }

    const double offside_line = wm.offsideLineX();
    if ( target_x > offside_line - 1.0 )
    {
        target_x = offside_line - 1.0;
    }

    double target_y = home_y * 0.85 + ball_y * 0.15;
    if ( target_y > 25.0 ) target_y = 25.0;
    if ( target_y < -25.0 ) target_y = -25.0;

    Vector2D base_target( target_x, target_y );

    // ─── Convert to offset from formation position ───
    Vector2D offset = base_target - home_pos;

    double max_offset_x = TacticalContext::getRoleMaxOffsetX( tactical );
    double max_offset_y = TacticalContext::getRoleMaxOffsetY( tactical );

    // ─── Spring decay ───
    int role_duration = TacticalContext::instance().getRoleDuration( self_unum );
    double spring_decay = 1.0;
    if ( role_duration > 15 )       spring_decay = 0.75;
    else if ( role_duration > 5 )   spring_decay = 0.88;
    else                            spring_decay = 0.95;

    /*--------------------------------------------------------*/
    // 3.5 战术角色覆盖: SUPPORT / RUNNER / OVERLAP (bounded offset)
    //
    if ( tactical == TACTICAL_RUNNER )
    {
        double run_x = std::min( target_x + 15.0, 40.0 );
        if ( run_x > offside_line - 1.0 ) run_x = offside_line - 1.0;
        Vector2D run_target( run_x, target_y );
        offset = run_target - home_pos;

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
                      __FILE__": (doMove) RUNNER to (%.1f, %.1f)",
                      final_target.x, final_target.y );
        agent->debugClient().addMessage( "OH_Run" );

        if ( ! Body_GoToPoint( final_target, 2.0,
                               ServerParam::i().maxDashPower() * 0.8
                               ).execute( agent ) )
        {
            Body_TurnToBall().execute( agent );
        }
        agent->setNeckAction( new Neck_TurnToBall() );
        return;
    }
    else if ( tactical == TACTICAL_OVERLAP )
    {
        double overlap_x = std::min( target_x + 15.0, 40.0 );
        double overlap_y = ( target_y > 0 ? 28.0 : -28.0 );
        if ( overlap_x > offside_line - 1.0 ) overlap_x = offside_line - 1.0;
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
                      __FILE__": (doMove) OVERLAP to (%.1f, %.1f)",
                      final_target.x, final_target.y );
        agent->debugClient().addMessage( "OH_Ovlap" );

        if ( ! Body_GoToPoint( final_target, 1.5,
                               ServerParam::i().maxDashPower()
                               ).execute( agent ) )
        {
            Body_TurnToBall().execute( agent );
        }
        agent->setNeckAction( new Neck_TurnToBall() );
        return;
    }

    // ─── Apply role offset clamp ───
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
    Vector2D target_point;
    if ( tactical == TACTICAL_HOLD_POSITION
         || tactical == TACTICAL_SUPPORT
         || tactical == TACTICAL_COVER )
    {
        target_point = FormationCoverage::decidePosition( wm, wm.self().unum() );
    }
    else
    {
        target_point = home_pos + offset + coord_offset;
    }

    /*--------------------------------------------------------*/
    // 4) Support run: when a teammate has the ball and
    //    OH decision factor (0.778) > 0.7 threshold.
    if ( wm.existKickableTeammate()
         && fm::decisionFactor( fm::POS_OH ) > 0.7 )
    {
        const PlayerObject * holder = wm.teammatesFromBall().empty()
            ? static_cast< const PlayerObject * >( nullptr )
            : wm.teammatesFromBall().front();

        if ( holder
             && holder->unum() != Unum_Unknown )
        {
            const int holder_unum = holder->unum();
            Vector2D support_point = holder->pos();

            if ( holder_unum == 7 )
            {
                // ball holder is left-sided player → support from left
                support_point.y -= 5.0;
            }
            else if ( holder_unum == 8 )
            {
                // ball holder is right-sided player → support from right
                support_point.y += 5.0;
            }
            else
            {
                // other holder → support from left by default
                support_point.y -= 5.0;
            }

            // Only move to support if it's close enough (within 12m)
            const double support_dist = wm.self().pos().dist( support_point );
            if ( support_dist <= 12.0 )
            {
                // also respect offside line for support point
                if ( support_point.x > offside_line - 1.0 )
                {
                    support_point.x = offside_line - 1.0;
                }

                dlog.addText( Logger::TEAM,
                              __FILE__": (doMove) support run to holder #%d dist=%.1f",
                              holder_unum, support_dist );
                agent->debugClient().addMessage( "OH_Support#%d", holder_unum );
                agent->debugClient().setTarget( support_point );

                // Field boundary clamp
                if ( support_point.x < -51.5 ) support_point.x = -51.5;
                if ( support_point.x >  51.5 ) support_point.x =  51.5;
                if ( support_point.y < -33.5 ) support_point.y = -33.5;
                if ( support_point.y >  33.5 ) support_point.y =  33.5;

                const double dash_power = Strategy::get_normal_dash_power( wm );
                if ( ! Body_GoToPoint( support_point, 2.0, dash_power ).execute( agent ) )
                {
                    Body_TurnToBall().execute( agent );
                }
                agent->setNeckAction( new Neck_TurnToBall() );
                return;
            }
        }
    }

    /*--------------------------------------------------------*/
    // 5) Normal: go to the dynamic target point
    const double dash_power = Strategy::get_normal_dash_power( wm, tactical );

    dlog.addText( Logger::TEAM,
                  __FILE__": (doMove) GoTo target=(%.1f, %.1f) dash=%.0f",
                  target_point.x, target_point.y, dash_power );
    agent->debugClient().addMessage( "OH_Move" );
    agent->debugClient().setTarget( target_point );
    agent->debugClient().addCircle( target_point, 2.0 );

    // Final field boundary clamp
    if ( target_point.x < -51.5 ) target_point.x = -51.5;
    if ( target_point.x >  51.5 ) target_point.x =  51.5;
    if ( target_point.y < -33.5 ) target_point.y = -33.5;
    if ( target_point.y >  33.5 ) target_point.y =  33.5;

    if ( ! Body_GoToPoint( target_point, 2.0, dash_power ).execute( agent ) )
    {
        Body_TurnToBall().execute( agent );
    }

    // neck action: watch the ball when opponent has it nearby, else scan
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
