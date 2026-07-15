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
 * 文件：role_side_forward.cpp
 * 作用：实现边锋（SideForward）战术角色的每周期决策逻辑。
 */

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "role_side_forward.h"

#include "fm_params.h"
#include "tactical_context.h"
#include "tactical_helpers.h"
#include "voronoi_positioning.h"
#include "formation_coverage.h"
#include "bhv_basic_tackle.h"
#include "strategy.h"
#include "bhv_chain_action.h"
#include "bhv_basic_offensive_kick.h"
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

#include <algorithm>
#include <cmath>

using namespace rcsc;

const std::string RoleSideForward::NAME( "SideForward" );

/*-------------------------------------------------------------------*/
/*!

 */
namespace {
rcss::RegHolder role = SoccerRole::creators().autoReg( &RoleSideForward::create,
                                                       RoleSideForward::NAME );
}

/*-------------------------------------------------------------------*/
/*!

 */
bool
RoleSideForward::execute( PlayerAgent * agent )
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
RoleSideForward::doKick( PlayerAgent * agent )
{
    //
    // 1) Chain action — unified shoot/cross/pass/dribble planning
    //
    // REMOVED: hardcoded cut-inside shot (dist<32, |y|<20, self_x>15)
    // and cross (|ball_y|>15, ball_x>20).
    // The chain now evaluates:
    //   - Direct shooting (Shoot min=1)
    //   - Crossing (Cross generator at step 0)
    //   - Pass sequences (DirectPass at step 1+)
    //   - Dribble sequences (SimpleDribble at step 1+)
    // so it will choose the optimal action without role-level bypassing.
    //
    if ( Bhv_ChainAction().execute( agent ) )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": doKick() chain action" );
        agent->debugClient().addMessage( "SF_ChainAction" );
        return;
    }

    //
    // 2) Basic offensive kick (default fallback)
    //
    Bhv_BasicOffensiveKick().execute( agent );
}

/*-------------------------------------------------------------------*/
/*!

 */
void
RoleSideForward::doMove( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();
    const int self_min = wm.interceptTable()->selfReachCycle();

    // === 战术角色评估 ===
    const TacticalRole tactical_role = TacticalContext::instance().evaluate(
        wm, wm.self().unum() );
    agent->debugClient().addMessage( "SF_%s",
        TacticalContext::roleName( tactical_role ) );

    //
    // 1) Tackle attempt — SF tackle probability 0.52, body direction threshold 85
    //
    if ( Bhv_BasicTackle( fm::tackleProb( fm::POS_SF ), 85.0 ).execute( agent ) )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": doMove() tackle" );
        return;
    }

    // === BALL_CHASER: aggressive intercept ===
    if ( tactical_role == TACTICAL_BALL_CHASER
         && ! wm.existKickableTeammate()
         && self_min <= 4
         && self_min <= wm.interceptTable()->teammateReachCycle() )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) BALL_CHASER intercept self_min=%d",
                      self_min );
        agent->debugClient().addMessage( "SF_ChaseInt" );
        Body_Intercept().execute( agent );
        agent->setNeckAction( new Neck_OffensiveInterceptNeck() );
        return;
    }

    //
    // 2) Intercept — chase the ball if we can reach it quickly
    //    AND it's not too far from our tactical_role position
    //
    if ( self_min <= 4 )
    {
        const Vector2D home_pos = Strategy::i().getPosition( wm.self().unum() );
        const Vector2D intercept_est = wm.ball().inertiaPoint( self_min );
        const double chase_dist = intercept_est.dist( home_pos );

        if ( chase_dist < 15.0 || self_min <= 1 )
        {
            if ( Body_Intercept().execute( agent ) )
            {
                dlog.addText( Logger::TEAM,
                              __FILE__": doMove() intercept (self_min=%d chase=%.1f)", self_min, chase_dist );
                agent->debugClient().addMessage( "SFIntercept" );
                agent->setNeckAction( new Neck_OffensiveInterceptNeck() );
                return;
            }
        }
    }

    //
    // 3) Determine wing side: unum 9 = left winger, others = right winger
    //
    const bool is_left = ( wm.self().unum() == 9 );
    (void)is_left; // side is implicitly encoded in home_y from formation

    //
    // 4) Dynamic positioning — OFFSET-BASED MODEL
    //
    const Vector2D home_pos = Strategy::i().getPosition( wm.self().unum() );
    const double home_x = home_pos.x;
    const double home_y = home_pos.y;
    const Vector2D ball_pos = wm.ball().pos();

    // === 新增：边锋内切逻辑 ===
    // 边路1v1时优先内切（但 OVERLAP 角色必须保持拉边，不内切）
    if (wm.self().pos().absY() > 18.0 && wm.self().pos().x > 12.0
        && tactical_role != TACTICAL_OVERLAP) {
        double nearest_opp_dist = 1000.0;
        const PlayerCont::const_iterator o_end = wm.opponents().end();
        for (PlayerCont::const_iterator o = wm.opponents().begin(); o != o_end; ++o) {
            double dist = wm.self().pos().dist(o->pos());
            if (dist < nearest_opp_dist) {
                nearest_opp_dist = dist;
            }
        }

        if (nearest_opp_dist > 2.5) {
            // 向中路内切
            double target_y = std::max(-10.0, std::min(wm.self().pos().y * 0.5, 10.0));
            Vector2D cut_in_target(wm.self().pos().x + 5.0, target_y);
            cut_in_target.x = std::min(cut_in_target.x, wm.offsideLineX() - 1.0);

            dlog.addText(Logger::TEAM,
                        __FILE__": doMove() cut in from wing (%.1f, %.1f)",
                        cut_in_target.x, cut_in_target.y);
            agent->debugClient().addMessage("SF_CutIn");

            if (!Body_GoToPoint(cut_in_target, 1.5,
                            ServerParam::i().maxDashPower()).execute(agent)) {
                Body_TurnToBall().execute(agent);
            }
            agent->setNeckAction(new Neck_TurnToBall());
            return;
        }
    }

    // X: push forward with the ball, but don't drop behind home position
    double sf_x = std::max( home_x, ball_pos.x + 5.0 );
    sf_x = std::max( -5.0, std::min( sf_x, 42.0 ) );

    sf_x = std::min( sf_x, wm.offsideLineX() - 1.0 );

    // Y: strongly anchored to formation (touchline), ball provides minor correction
    double sf_y = home_y * 0.85 + ball_pos.y * 0.15;
    sf_y = std::max( -30.0, std::min( sf_y, 30.0 ) );

    Vector2D base_target( sf_x, sf_y );

    // ─── Offset from formation ───
    Vector2D offset = base_target - home_pos;
    double max_offset_x = TacticalContext::getRoleMaxOffsetX( tactical_role );
    double max_offset_y = TacticalContext::getRoleMaxOffsetY( tactical_role );

    int role_duration = TacticalContext::instance().getRoleDuration( wm.self().unum() );
    double spring_decay = 1.0;
    if ( role_duration > 15 )       spring_decay = 0.75;
    else if ( role_duration > 5 )   spring_decay = 0.88;
    else                            spring_decay = 0.95;

    //
    // 4.5 Tactical role: OVERLAP / FINISH / SUPPORT (offset model)
    //
    if ( tactical_role == TACTICAL_OVERLAP )
    {
        double overlap_x = std::min( sf_x + 15.0, 48.0 );
        if ( overlap_x > wm.offsideLineX() - 1.0 )
            overlap_x = wm.offsideLineX() - 1.0;
        Vector2D overlap_target( overlap_x, home_y );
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
                      __FILE__": doMove() OVERLAP to (%.1f, %.1f)",
                      final_target.x, final_target.y );
        agent->debugClient().addMessage( "SF_Ovlap" );


        if ( ! Body_GoToPoint( final_target, 1.5,
                        ServerParam::i().maxDashPower()
                        ).execute( agent ) )
        {
            Body_TurnToBall().execute( agent );
        }
        agent->setNeckAction( new Neck_TurnToBall() );
        return;
    }
    else if ( tactical_role == TACTICAL_FINISH )
    {
        Vector2D finish_target( 42.0, sf_y * 0.4 );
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
                      __FILE__": doMove() FINISH to (%.1f, %.1f)",
                      final_target.x, final_target.y );
        agent->debugClient().addMessage( "SF_Finish" );


        if ( ! Body_GoToPoint( final_target, 1.5,
                        Strategy::get_normal_dash_power( wm )
                        ).execute( agent ) )
        {
            Body_TurnToBall().execute( agent );
        }
        agent->setNeckAction( new Neck_TurnToBall() );
        return;
    }
    else if ( tactical_role == TACTICAL_SUPPORT )
    {
        Vector2D support_target( sf_x - 5.0, sf_y );
        offset = support_target - home_pos;

        if ( offset.x >  max_offset_x ) offset.x =  max_offset_x;
        if ( offset.x < -max_offset_x ) offset.x = -max_offset_x;
        if ( offset.y >  max_offset_y ) offset.y =  max_offset_y;
        if ( offset.y < -max_offset_y ) offset.y = -max_offset_y;

        offset *= spring_decay;
        Vector2D final_target = home_pos + offset;

        if ( final_target.x < -51.5 ) final_target.x = -51.5;
        if ( final_target.x > 51.5 ) final_target.x = 51.5;
        if ( final_target.y > 33.5 ) final_target.y = 33.5;
        if ( final_target.y < -33.5 ) final_target.y = -33.5;

        dlog.addText( Logger::TEAM,
                      __FILE__": doMove() SUPPORT to (%.1f, %.1f)",
                      final_target.x, final_target.y );
        agent->debugClient().addMessage( "SF_Supp" );


        if ( ! Body_GoToPoint( final_target, 2.0,
                        Strategy::get_normal_dash_power( wm ) * 0.9
                        ).execute( agent ) )
        {
            Body_TurnToBall().execute( agent );
        }
        agent->setNeckAction( new Neck_TurnToBallOrScan() );
        return;
    }
    else if ( tactical_role == TACTICAL_BALL_CHASER )
    {
        if ( wm.existKickableOpponent() )
        {
            const Vector2D our_goal( -52.5, 0.0 );
            Vector2D ball_to_goal = our_goal - ball_pos;
            double bg_dist = ball_to_goal.r();
            if ( bg_dist < 0.1 ) bg_dist = 0.1;
            Vector2D chase_pos = ball_pos + ( ball_to_goal / bg_dist ) * 1.5;
            offset = chase_pos - home_pos;
        }
        else
        {
            offset = ball_pos - home_pos;
        }
        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) BALL_CHASER offset=(%.1f,%.1f)",
                      offset.x, offset.y );
        agent->debugClient().addMessage( "SF_Chase" );
    }
    else if ( tactical_role == TACTICAL_PRESSER )
    {
        // 前场逼抢：向球方向偏移，从侧面切断传球路线
        Vector2D press_target = ball_pos;
        if ( wm.existKickableOpponent() )
        {
            const Vector2D our_goal( -52.5, 0.0 );
            Vector2D ball_to_goal = our_goal - ball_pos;
            double bg_dist = ball_to_goal.r();
            if ( bg_dist < 0.1 ) bg_dist = 0.1;
            press_target = ball_pos + ( ball_to_goal / bg_dist ) * 2.0;
        }
        offset = press_target - home_pos;
        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) PRESSER offset=(%.1f,%.1f)",
                      offset.x, offset.y );
        agent->debugClient().addMessage( "SF_Press" );
    }
    else if ( tactical_role == TACTICAL_COVER )
    {
        // SF COVER：回撤到中场线附近，保持宽度准备反击
        double cover_x = std::max( ball_pos.x - 10.0, 0.0 );
        double cover_y = home_y * 0.9; // 保持边路宽度
        Vector2D cover_pos( cover_x, cover_y );
        offset = cover_pos - home_pos;

        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) COVER offset=(%.1f,%.1f)",
                      offset.x, offset.y );
        agent->debugClient().addMessage( "SF_Cover" );
    }

    // ─── Clamp + Voronoi + Coordination ───
    if ( offset.x >  max_offset_x ) offset.x =  max_offset_x;
    if ( offset.x < -max_offset_x ) offset.x = -max_offset_x;
    if ( offset.y >  max_offset_y ) offset.y =  max_offset_y;
    if ( offset.y < -max_offset_y ) offset.y = -max_offset_y;

    // ─── Voronoi 间距优化扩展到 SUPPORT / COVER (保持队形间距, 不扎堆) ───
    if ( tactical_role == TACTICAL_HOLD_POSITION
         || tactical_role == TACTICAL_SUPPORT
         || tactical_role == TACTICAL_COVER )
    {
        Vector2D voronoi_pos = VoronoiPositioning::computeOptimalPosition(
            wm, wm.self().unum(), home_pos + offset );
        offset = voronoi_pos - home_pos;
    }

    // 但对 BALL_CHASER / PRESSER 不衰减——追球偏移必须保持
    if ( tactical_role != TACTICAL_BALL_CHASER
         && tactical_role != TACTICAL_PRESSER )
    {
        offset *= spring_decay;
    }

    Vector2D coord_offset = TacticalContext::computeGapFillOffset( wm, wm.self().unum(), tactical_role );

    // ─── 智能阵型覆盖（HOLD/SUPPORT/COVER）───
    Vector2D target;
    if ( tactical_role == TACTICAL_HOLD_POSITION
         || tactical_role == TACTICAL_SUPPORT
         || tactical_role == TACTICAL_COVER )
    {
        target = FormationCoverage::decidePosition( wm, wm.self().unum() );
    }
    else
    {
        target = home_pos + offset + coord_offset;
    }

    //
    // Dash power: use tactical_role role-aware dash power
    //
    const double dash_power = Strategy::get_normal_dash_power( wm, tactical_role );
    const double max_dash_power = wm.self().getSafetyDashPower( dash_power );

    //
    // 5) Counter-attack overlap: when a teammate has the ball and it's
    //    in the attacking half, check if we can sprint behind the defense
    //
    if ( wm.existKickableTeammate()
         && ball_pos.x > 10.0 )
    {
        int opponents_behind = 0;
        for ( const PlayerObject & opp : wm.opponents() )
        {
            if ( opp.pos().x > ball_pos.x )
            {
                ++opponents_behind;
            }
        }

        if ( opponents_behind < 4 )
        {
            const Vector2D sprint_target( 48.0, home_y );
            const double sprint_power = wm.self().getSafetyDashPower(
                ServerParam::i().maxDashPower() );

            Vector2D clamped_sprint = sprint_target;
            if ( clamped_sprint.x > 51.5 ) clamped_sprint.x = 51.5;
            if ( clamped_sprint.y > 33.5 ) clamped_sprint.y = 33.5;
            if ( clamped_sprint.y < -33.5 ) clamped_sprint.y = -33.5;

            agent->debugClient().addMessage( "SFOverlap" );
            dlog.addText( Logger::TEAM,
                          __FILE__": doMove() overlap sprint to (%.1f, %.1f) opps_behind=%d",
                          clamped_sprint.x, clamped_sprint.y, opponents_behind );

            if ( ! Body_GoToPoint( clamped_sprint,
                            2.0,
                            sprint_power ).execute( agent ) )
            {
                Body_TurnToBall().execute( agent );
            }
            agent->setNeckAction( new Neck_TurnToBall() );
            return;
        }
    }

    //
    // 6) Normal movement: go to the dynamically computed target
    //
    agent->debugClient().addMessage( "SFMove" );
    dlog.addText( Logger::TEAM,
                  __FILE__": doMove() target=(%.1f, %.1f) home=(%.1f, %.1f)",
                  target.x, target.y, home_x, home_y );

    // Final field boundary clamp
    if ( target.x < -51.5 ) target.x = -51.5;
    if ( target.x >  51.5 ) target.x =  51.5;
    if ( target.y < -33.5 ) target.y = -33.5;
    if ( target.y >  33.5 ) target.y =  33.5;

    if ( ! Body_GoToPoint( target,
                    2.0,
                    max_dash_power ).execute( agent ) )
    {
        Body_TurnToBall().execute( agent );
    }
    agent->setNeckAction( new Neck_TurnToBallOrScan( 0 ) );
}
