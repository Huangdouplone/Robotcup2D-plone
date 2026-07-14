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

#include "role_center_forward.h"

#include "fm_params.h"
#include "tactical_context.h"
#include "voronoi_positioning.h"
#include "formation_coverage.h"
#include "bhv_basic_tackle.h"
#include "strategy.h"
#include "bhv_chain_action.h"
#include "bhv_basic_offensive_kick.h"
#include "bhv_strict_check_shoot.h"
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

using namespace rcsc;

const std::string RoleCenterForward::NAME( "CenterForward" );

/*-------------------------------------------------------------------*/
/*!

 */
namespace {
rcss::RegHolder role = SoccerRole::creators().autoReg( &RoleCenterForward::create,
                                                       RoleCenterForward::NAME );
}

/*-------------------------------------------------------------------*/
/*!

 */
bool
RoleCenterForward::execute( PlayerAgent * agent )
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
RoleCenterForward::doKick( PlayerAgent * agent )
{
    // ============================================================
    // 1) 优先尝试射门 — 只要在进攻三区(x>20)就先检查能否射门
    // ============================================================
    if (agent->world().self().pos().x > 20.0
        && Bhv_StrictCheckShoot().execute(agent)) {
        dlog.addText(Logger::TEAM, __FILE__": (doKick) CF shoot!");
        agent->debugClient().addMessage("CF_ShootFirst");
        return;
    }

    // ============================================================
    // 2) Chain action — unified shoot/pass/dribble planning
    // ============================================================
    if ( Bhv_ChainAction().execute( agent ) )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (doKick) chain action" );
        agent->debugClient().addMessage( "CF_ChainAction" );
        return;
    }

    // ============================================================
    // 2) Fallback: basic offensive kick
    // ============================================================
    Bhv_BasicOffensiveKick().execute( agent );
}

/*-------------------------------------------------------------------*/
/*!

 */
void
RoleCenterForward::doMove( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();

    // --- Position category: CF ---
    const int pos_cat = fm::POS_CF;

    // === 战术角色评估 ===
    const TacticalRole tactical = TacticalContext::instance().evaluate(
        wm, wm.self().unum() );
    agent->debugClient().addMessage( "CF_%s",
        TacticalContext::roleName( tactical ) );

    // =========================================================
    // 1. Tackle with FM-derived probability (0.49 for CF)
    // =========================================================
    if ( Bhv_BasicTackle( fm::tackleProb( pos_cat ), 90.0 ).execute( agent ) )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) tackle" );
        return;
    }

    // =========================================================
    // 2. Intercept: only when close and ball in own half
    // =========================================================
    const int self_min = wm.interceptTable()->selfReachCycle();

    if ( self_min <= 3 && wm.ball().pos().x < -25.0 )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) intercept self_min=%d ball.x=%.1f",
                      self_min, wm.ball().pos().x );
        agent->debugClient().addMessage( "CF_Intercept" );

        Body_Intercept().execute( agent );
        agent->setNeckAction( new Neck_OffensiveInterceptNeck() );
        return;
    }

    // =========================================================
    // 3. Dynamic positioning — OFFSET-BASED MODEL
    // =========================================================
    const double ball_x = wm.ball().pos().x;
    const double ball_y = wm.ball().pos().y;
    const Vector2D home_pos = Strategy::i().getPosition( wm.self().unum() );

    // --- X coordinate: strongly anchored to formation, ball provides minor tracking ---
    double cf_x = home_pos.x * 0.85 + ( ball_x + 5.0 ) * 0.15;

    if ( cf_x < -5.0 ) cf_x = -5.0;
    if ( cf_x > 42.0 ) cf_x = 42.0;

    if ( ball_x > 25.0 )
        cf_x += 5.0;

    const double offside_x = wm.offsideLineX() - 1.0;
    if ( cf_x > offside_x )
        cf_x = offside_x;

    // --- Y coordinate: move opposite to ball for space (formation-dominant) ---
    const double home_y = home_pos.y;
    double target_y = home_y * 0.85 + ( -ball_y ) * 0.15;

    if ( target_y < -20.0 ) target_y = -20.0;
    if ( target_y > 20.0 ) target_y = 20.0;

    Vector2D base_target( cf_x, target_y );

    // ─── Offset from formation ───
    Vector2D offset = base_target - home_pos;
    double max_offset_x = TacticalContext::getRoleMaxOffsetX( tactical );
    double max_offset_y = TacticalContext::getRoleMaxOffsetY( tactical );

    int role_duration = TacticalContext::instance().getRoleDuration( wm.self().unum() );
    double spring_decay = 1.0;
    if ( role_duration > 15 )       spring_decay = 0.75;
    else if ( role_duration > 5 )   spring_decay = 0.88;
    else                            spring_decay = 0.95;

    // =========================================================
    // 3.5 Tactical role: RUNNER / FINISH / SUPPORT (offset model)
    // =========================================================
    if ( tactical == TACTICAL_RUNNER )
    {
        double run_x = wm.offsideLineX() - 2.0;
        if ( run_x > 50.0 ) run_x = 50.0;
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
                      __FILE__": (doMove) RUNNER sprint to (%.1f, %.1f)",
                      final_target.x, final_target.y );
        agent->debugClient().addMessage( "CF_Run" );


        if ( ! Body_GoToPoint( final_target, 1.0,
                               ServerParam::i().maxDashPower() * 0.8
                               ).execute( agent ) )
        {
            Body_TurnToBall().execute( agent );
        }
        agent->setNeckAction( new Neck_TurnToBall() );
        return;
    }
    else if ( tactical == TACTICAL_FINISH )
    {
        Vector2D finish_target( 42.0, target_y * 0.5 );
        offset = finish_target - home_pos;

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
                      __FILE__": (doMove) FINISH to (%.1f, %.1f)",
                      final_target.x, final_target.y );
        agent->debugClient().addMessage( "CF_Finish" );


        if ( ! Body_GoToPoint( final_target, 1.5,
                               Strategy::get_normal_dash_power( wm )
                               ).execute( agent ) )
        {
            Body_TurnToBall().execute( agent );
        }
        agent->setNeckAction( new Neck_TurnToBall() );
        return;
    }
    else if ( tactical == TACTICAL_SUPPORT )
    {
        Vector2D support_target( wm.ball().pos().x - 8.0,
                                 target_y * 0.8 );
        if ( support_target.x < -5.0 ) support_target.x = -5.0;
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
                      __FILE__": (doMove) SUPPORT to (%.1f, %.1f)",
                      final_target.x, final_target.y );
        agent->debugClient().addMessage( "CF_Supp" );


        if ( ! Body_GoToPoint( final_target, 2.0,
                               Strategy::get_normal_dash_power( wm ) * 0.9
                               ).execute( agent ) )
        {
            Body_TurnToBall().execute( agent );
        }
        agent->setNeckAction( new Neck_TurnToBallOrScan() );
        return;
    }

    // ─── Clamp + Voronoi + Coordination ───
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
            wm, wm.self().unum(), home_pos + offset );
        offset = voronoi_pos - home_pos;
    }

    offset *= spring_decay;

    Vector2D coord_offset = TacticalContext::computeGapFillOffset( wm, wm.self().unum(), tactical );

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

    // =========================================================
    // 4. Counter-attack trigger
    // =========================================================
    bool counter_attack = false;

    if ( wm.existKickableTeammate() && ball_x > 0.0 )
    {
        int opponents_behind = 0;

        const PlayerCont::const_iterator o_end = wm.opponents().end();
        for ( PlayerCont::const_iterator o = wm.opponents().begin();
              o != o_end;
              ++o )
        {
            if ( o->posCount() <= 10
                 && o->pos().x < ball_x - 5.0 )
            {
                ++opponents_behind;
            }
        }

        if ( opponents_behind < 3 )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": (doMove) counter-attack! opps_behind=%d",
                          opponents_behind );
            agent->debugClient().addMessage( "CF_CounterAttack" );

            double sprint_x = wm.offsideLineX() - 2.0;
            if ( sprint_x > 50.0 ) sprint_x = 50.0;
            Vector2D sprint_target( sprint_x, target_y );

            // Field boundary clamp
            if ( sprint_target.x > 51.5 ) sprint_target.x = 51.5;
            if ( sprint_target.y > 33.5 ) sprint_target.y = 33.5;
            if ( sprint_target.y < -33.5 ) sprint_target.y = -33.5;

            if ( ! Body_GoToPoint( sprint_target, 1.0,
                                   ServerParam::i().maxDashPower() ).execute( agent ) )
            {
                Body_TurnToBall().execute( agent );
            }
            agent->setNeckAction( new Neck_TurnToBall() );
            counter_attack = true;
        }
    }

    // =========================================================
    // 5. Normal movement to target position
    // =========================================================
    if ( ! counter_attack )
    {
        const double dash_power = Strategy::get_normal_dash_power( wm, tactical );

        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) target=(%.1f, %.1f) dash_power=%.1f",
                      target.x, target.y, dash_power );
        agent->debugClient().addMessage( "CF_Move" );
        agent->debugClient().setTarget( target );

        // Final field boundary clamp
        if ( target.x < -51.5 ) target.x = -51.5;
        if ( target.x >  51.5 ) target.x =  51.5;
        if ( target.y < -33.5 ) target.y = -33.5;
        if ( target.y >  33.5 ) target.y =  33.5;

        if ( ! Body_GoToPoint( target, 2.0, dash_power ).execute( agent ) )
        {
            Body_TurnToBall().execute( agent );
        }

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
}
