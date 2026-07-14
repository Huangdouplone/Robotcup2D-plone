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

#include "role_center_back.h"

#include "bhv_chain_action.h"
#include "bhv_basic_offensive_kick.h"

#include "fm_params.h"
#include "tactical_context.h"
#include "tactical_helpers.h"
#include "voronoi_positioning.h"
#include "formation_coverage.h"
#include "bhv_basic_tackle.h"
#include "strategy.h"

#include "neck_offensive_intercept_neck.h"
#include "neck_default_intercept_neck.h"

#include <rcsc/player/player_agent.h>
#include <rcsc/player/debug_client.h>
#include <rcsc/player/intercept_table.h>

#include <rcsc/common/logger.h>
#include <rcsc/common/server_param.h>

#include <algorithm>

#include <rcsc/action/basic_actions.h>
#include <rcsc/action/body_go_to_point.h>
#include <rcsc/action/body_intercept.h>
#include <rcsc/action/body_hold_ball.h>
#include <rcsc/action/neck_turn_to_ball.h>
#include <rcsc/action/neck_turn_to_ball_or_scan.h>
#include <rcsc/action/neck_turn_to_low_conf_teammate.h>

using namespace rcsc;

const std::string RoleCenterBack::NAME( "CenterBack" );

/*-------------------------------------------------------------------*/
/*!

 */
namespace {
rcss::RegHolder role = SoccerRole::creators().autoReg( &RoleCenterBack::create,
                                                       RoleCenterBack::NAME );
}

/*-------------------------------------------------------------------*/
/*!

 */
bool
RoleCenterBack::execute( PlayerAgent * agent )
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
  \brief kick action for CB
 */
void
RoleCenterBack::doKick( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();

    // 1) try chain action first
    if ( Bhv_ChainAction().execute( agent ) )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (doKick) chain action" );
        agent->debugClient().addMessage( "CB_ChainAction" );
        return;
    }

    // 2) if nearest opponent is very close (< 5m), shield the ball
    if ( ! wm.opponentsFromBall().empty()
         && wm.opponentsFromBall().front()->distFromBall() < 5.0 )
    {
        if ( Body_HoldBall( true ).execute( agent ) )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": (doKick) hold ball (opp dist=%.1f)",
                          wm.opponentsFromBall().front()->distFromBall() );
            agent->debugClient().addMessage( "CB_HoldBall" );
            agent->setNeckAction( new Neck_TurnToBallOrScan() );
            return;
        }
    }

    // 3) default: basic offensive kick (clearance / pass)
    dlog.addText( Logger::TEAM,
                  __FILE__": (doKick) basic offensive kick" );
    agent->debugClient().addMessage( "CB_BasicOffKick" );
    Bhv_BasicOffensiveKick().execute( agent );
}

/*-------------------------------------------------------------------*/
/*!
  \brief move action for CB — custom defensive positioning
 */
void
RoleCenterBack::doMove( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();
    const int self_unum = wm.self().unum();

    // === 战术角色评估 ===
    const TacticalRole tactical_role = TacticalContext::instance().evaluate(
        wm, self_unum );
    agent->debugClient().addMessage( "CB_%s",
        TacticalContext::roleName( tactical_role ) );

    /*--------------------------------------------------------*/
    // 1) Tackle with FM-derived CB probability
    if ( Bhv_BasicTackle( fm::tackleProb( fm::POS_CB ), 90.0 ).execute( agent ) )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) tackle" );
        return;
    }

    /*--------------------------------------------------------*/
    // 2) Intercept — only if we can reach in <= 2 cycles,
    //    intercept point is within 8m of home position,
    //    and intercept point is behind (or near) the ball
    const int self_min = wm.interceptTable()->selfReachCycle();
    const Vector2D home_pos = Strategy::i().getPosition( self_unum );
    const Vector2D ball_pos = wm.ball().pos();

    // === BALL_CHASER: 激进拦截 — 范围扩大到5 cycles，无位置限制 ===
    if ( tactical_role == TACTICAL_BALL_CHASER
         && ! wm.existKickableTeammate()
         && self_min <= 5
         && self_min <= wm.interceptTable()->teammateReachCycle() )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) BALL_CHASER intercept self_min=%d",
                      self_min );
        agent->debugClient().addMessage( "CB_ChaseInt" );
        Body_Intercept().execute( agent );
        agent->setNeckAction( new Neck_OffensiveInterceptNeck() );
        return;
    }

    // 常规拦截: 放宽条件 — 球在我方半场时允许大范围拦截直塞球
    if ( ! wm.existKickableTeammate()
         && self_min <= 6  // 从2放宽到6周期，能追上就拦截
         && self_min <= wm.interceptTable()->teammateReachCycle() + 1 )  // 允许比队友稍慢一点但威胁球门必须拦截
    {
        // estimate intercept point: ball pos + vel * cycles (linear approx)
        const Vector2D intercept_est = wm.ball().inertiaPoint( self_min );

        // 只要拦截点在我方半场（x < 0）就允许拦截，不限制距离home位置
        const bool threat_to_goal = ( intercept_est.x < 0.0 );
        // 或者拦截点离球门小于35m也是威胁
        const bool near_goal = ( intercept_est.dist( Vector2D( -52.5, 0 ) ) < 35.0 );

        if ( threat_to_goal || near_goal )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": (doMove) intercept threat ball self_min=%d int_pt=(%.1f,%.1f)",
                          self_min, intercept_est.x, intercept_est.y );
            agent->debugClient().addMessage( "CB_Intercept" );

            Body_Intercept().execute( agent );
            agent->setNeckAction( new Neck_OffensiveInterceptNeck() );
            return;
        }
    }

    /*--------------------------------------------------------*/
    // 3) 统一防线定位 — 使用 tactical_helpers 确保 CB/SB/DM 对齐
    //
    // 所有后卫使用同一防线 X (getDefensiveLineX),
    // 同一横向平移 (getDefensiveShiftY),
    // 保持 stopper/sweeper 差异化。
    //
    const double def_line_x = tactical::getDefensiveLineX( wm, ball_pos.x );
    const double def_shift_y = tactical::getDefensiveShiftY( wm );

    // stopper/sweeper offset: CB2 略前, CB3 略后
    double base_target_x = def_line_x;
    if ( self_unum == 2 )
    {
        base_target_x = def_line_x + 3.0; // stopper: 防线前方 3m
    }
    else // unum == 3
    {
        base_target_x = def_line_x - 3.0; // sweeper: 防线后方 3m
    }

    // 确保不超过越位陷阱上限
    if ( base_target_x > 12.0 ) base_target_x = 12.0;

    // Y: 阵型 Y + 横向平移
    const double home_y = home_pos.y;
    double base_target_y = home_y + def_shift_y;

    // clamp Y to home_y +/- 12m (防止过度偏移)
    if ( base_target_y > home_y + 12.0 ) base_target_y = home_y + 12.0;
    if ( base_target_y < home_y - 12.0 ) base_target_y = home_y - 12.0;

    Vector2D base_target( base_target_x, base_target_y );

    // ─── Convert to offset from formation position ───
    Vector2D offset = base_target - home_pos;

    double max_offset_x = TacticalContext::getRoleMaxOffsetX( tactical_role );
    double max_offset_y = TacticalContext::getRoleMaxOffsetY( tactical_role );

    /*--------------------------------------------------------*/
    // 3.4) Tactical role offset (bounded, not absolute override)
    if ( tactical_role == TACTICAL_BALL_CHASER )
    {
        // BALL_CHASER enhancement: smart approach angle
        // If opponent has ball → approach from goal-side to block shot lane
        // If loose ball → go directly to ball
        if ( wm.existKickableOpponent() )
        {
            const Vector2D our_goal( -52.5, 0.0 );
            Vector2D ball_to_goal = our_goal - ball_pos;
            double bg_dist = ball_to_goal.r();
            if ( bg_dist < 0.1 ) bg_dist = 0.1;
            // Position 2.5m behind ball toward our goal (block shot lane)
            Vector2D chase_pos = ball_pos + ( ball_to_goal / bg_dist ) * 2.5;
            offset = chase_pos - home_pos;
        }
        else
        {
            // Loose ball — go directly
            offset = ball_pos - home_pos;
        }
        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) BALL_CHASER offset=(%.1f,%.1f)",
                      offset.x, offset.y );
        agent->debugClient().addMessage( "CB_Chase" );
    }
    else if ( tactical_role == TACTICAL_PRESSER )
    {
        // PRESSER enhancement: block forward passing lane
        // Position between ball carrier and our goal, not just toward ball
        Vector2D press_target = ball_pos;

        if ( wm.existKickableOpponent() )
        {
            const AbstractPlayerObject * opp = wm.interceptTable()->fastestOpponent();
            if ( opp && opp->pos().isValid() )
            {
                const Vector2D our_goal( -52.5, 0.0 );
                Vector2D opp_to_goal = our_goal - opp->pos();
                double dist = opp_to_goal.r();
                if ( dist < 0.1 ) dist = 0.1;
                // Position 2m goal-side of opponent → block forward pass
                press_target = opp->pos() + ( opp_to_goal / dist ) * 2.0;
            }
        }

        Vector2D press_offset = press_target - home_pos;
        // Don't go past the ball
        if ( press_offset.x > ( ball_pos.x + 2.0 - home_pos.x ) )
            press_offset.x = ball_pos.x + 2.0 - home_pos.x;
        offset.x = press_offset.x;
        offset.y = press_offset.y * 0.7; // reduce lateral deviation

        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) PRESSER offset=(%.1f,%.1f)",
                      offset.x, offset.y );
        agent->debugClient().addMessage( "CB_Press_TC" );
    }
    else if ( tactical_role == TACTICAL_COVER )
    {
        // 向防线中轴收缩 — reduce lateral offset
        offset.y *= 0.5;
        // pull back X slightly towards formation
        offset.x *= 0.7;

        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) COVER offset=(%.1f,%.1f)",
                      offset.x, offset.y );
        agent->debugClient().addMessage( "CB_Cover" );
    }
    else if ( tactical_role == TACTICAL_MARK )
    {
        // MARK enhancement: dynamic marking distance + ball-aware orientation
        const int mark_unum = TacticalContext::instance().getMarkTarget( self_unum );
        const AbstractPlayerObject * mark_opp = wm.theirPlayer( mark_unum );

        if ( mark_opp && mark_opp->posCount() <= 5 )
        {
            const Vector2D goal( -52.5, 0.0 );
            const Vector2D opp_pos = mark_opp->pos();

            // Dynamic marking distance: closer ball → tighter mark
            const double ball_to_opp = ball_pos.dist( opp_pos );
            double mark_dist;
            if      ( ball_to_opp < 5.0 )  mark_dist = 0.6;  // ball nearby: very tight
            else if ( ball_to_opp < 12.0 ) mark_dist = 1.5;  // medium
            else                           mark_dist = 2.5;  // ball far: loose, cover space

            const Vector2D to_goal = goal - opp_pos;
            const double to_goal_len = to_goal.r();

            if ( to_goal_len > 1.0 )
            {
                // Mark position: goal-side of opponent at dynamic distance
                Vector2D mark_pos = opp_pos + ( to_goal / to_goal_len ) * mark_dist;

                // Body orientation bias: shift slightly toward ball side
                Vector2D opp_to_ball = ball_pos - opp_pos;
                double ob_dist = opp_to_ball.r();
                if ( ob_dist > 0.1 )
                {
                    // Blend: 80% goal-side + 20% ball-side awareness
                    mark_pos.x += ( opp_to_ball.x / ob_dist ) * mark_dist * 0.2;
                    mark_pos.y += ( opp_to_ball.y / ob_dist ) * mark_dist * 0.2;
                }

                if ( mark_pos.x < -51.0 ) mark_pos.x = -51.0;
                if ( mark_pos.x >  51.0 ) mark_pos.x =  51.0;
                if ( mark_pos.y < -33.0 ) mark_pos.y = -33.0;
                if ( mark_pos.y >  33.0 ) mark_pos.y =  33.0;

                offset = mark_pos - home_pos;
            }
        }

        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) MARK opp#%d offset=(%.1f,%.1f)",
                      mark_unum, offset.x, offset.y );
        agent->debugClient().addMessage( "CB_Mark#%d", mark_unum );
    }

    // ─── Clamp offset to role limits ───
    if ( offset.x >  max_offset_x ) offset.x =  max_offset_x;
    if ( offset.x < -max_offset_x ) offset.x = -max_offset_x;
    if ( offset.y >  max_offset_y ) offset.y =  max_offset_y;
    if ( offset.y < -max_offset_y ) offset.y = -max_offset_y;

    // ─── Voronoi spatial optimization (HOLD / SUPPORT / COVER) ───
    // 扩展到支援与补位角色: 让自决定站位始终落在自己的空间单元内,
    // 与队友保持间距 → 阵型有配合、不扎堆。
    if ( tactical_role == TACTICAL_HOLD_POSITION
         || tactical_role == TACTICAL_SUPPORT
         || tactical_role == TACTICAL_COVER )
    {
        Vector2D voronoi_pos = VoronoiPositioning::computeOptimalPosition(
            wm, self_unum, home_pos + offset );
        offset = voronoi_pos - home_pos;
    }

    // ─── Formation spring: deviation decays over time ───
    int role_duration = TacticalContext::instance().getRoleDuration( self_unum );
    double spring_decay = 1.0;
    if ( role_duration > 15 )       spring_decay = 0.75;
    else if ( role_duration > 5 )   spring_decay = 0.88;
    else                            spring_decay = 0.95;
    offset *= spring_decay;

    // ─── Coordination offset (gap-filling, decentralized) ───
    Vector2D coord_offset = TacticalContext::computeGapFillOffset( wm, self_unum, tactical_role );

    // ─── 智能阵型覆盖（HOLD/SUPPORT/COVER）───
    // 让 FormationCoverage 的"阵型未覆盖→果断自整型 + 唯一认领者协调补位
    // + Voronoi 间距"真正在活 role 上运行（此前挂在死代码 Bhv_BasicMove）。
    Vector2D target_point;
    if ( tactical_role == TACTICAL_HOLD_POSITION
         || tactical_role == TACTICAL_SUPPORT
         || tactical_role == TACTICAL_COVER )
    {
        target_point = FormationCoverage::decidePosition( wm, wm.self().unum() );
    }
    else
    {
        target_point = home_pos + offset + coord_offset;
    }

    /*--------------------------------------------------------*/
    // 4) Pressing: only when ball in own half, a kickable opponent
    //    is within 8m, and this CB is the closest defender
    if ( ball_pos.x < 0.0
         && wm.existKickableOpponent()
         && wm.ball().distFromSelf() < 8.0 )
    {
        // check if this CB is the closest defender (unum 2-5)
        bool is_closest_defender = true;
        const double self_ball_dist = wm.self().pos().dist( ball_pos );

        for ( auto it = wm.teammates().begin();
              it != wm.teammates().end();
              ++it )
        {
            const int mate_unum = it->unum();
            if ( mate_unum >= 2 && mate_unum <= 5
                 && mate_unum != self_unum )
            {
                if ( it->pos().dist( ball_pos ) < self_ball_dist )
                {
                    is_closest_defender = false;
                    break;
                }
            }
        }

        if ( is_closest_defender )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": (doMove) pressing kickable opp" );
            agent->debugClient().addMessage( "CB_Press" );

            // dash towards the ball — expressed as offset from formation
            Vector2D press_offset = ball_pos - home_pos;
            // clamp offset to role limits (presser limits since we're pressing)
            double px = TacticalContext::getRoleMaxOffsetX( TACTICAL_PRESSER );
            double py = TacticalContext::getRoleMaxOffsetY( TACTICAL_PRESSER );
            if ( press_offset.x >  px ) press_offset.x =  px;
            if ( press_offset.x < -px ) press_offset.x = -px;
            if ( press_offset.y >  py ) press_offset.y =  py;
            if ( press_offset.y < -py ) press_offset.y = -py;
            target_point = home_pos + press_offset + coord_offset;
        }
    }

    /*--------------------------------------------------------*/
    // 5) Normal: go to the target point (StaminaManager v3.0)
    double dash_power = Strategy::get_normal_dash_power( wm, tactical_role );

    double dist_thr = wm.ball().distFromSelf() * 0.1;
    if ( dist_thr < 1.0 ) dist_thr = 1.0;

    dlog.addText( Logger::TEAM,
                  __FILE__": (doMove) GoTo target=(%.1f, %.1f) dash=%.0f",
                  target_point.x, target_point.y,
                  dash_power );

    agent->debugClient().addMessage( "CB_Move" );
    agent->debugClient().setTarget( target_point );
    agent->debugClient().addCircle( target_point, dist_thr );

    // Final field boundary clamp (pitch: x=[-52.5,52.5] y=[-34,34])
    if ( target_point.x < -51.5 ) target_point.x = -51.5;
    if ( target_point.x >  51.5 ) target_point.x =  51.5;
    if ( target_point.y < -33.5 ) target_point.y = -33.5;
    if ( target_point.y >  33.5 ) target_point.y =  33.5;

    if ( ! Body_GoToPoint( target_point, dist_thr, dash_power
                           ).execute( agent ) )
    {
        // if we can't go to point, at least face the ball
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
