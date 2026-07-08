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

#include "role_goalie.h"

#include "strategy.h"
#include "tactical_context.h"
#include "tactical_helpers.h"
#include "fm_params.h"

#include "bhv_goalie_basic_move.h"
#include "bhv_goalie_chase_ball.h"
#include "bhv_goalie_free_kick.h"

#include <rcsc/action/basic_actions.h>
#include <rcsc/action/body_go_to_point.h>
#include <rcsc/action/body_intercept.h>
#include <rcsc/action/neck_scan_field.h>
#include <rcsc/action/neck_turn_to_ball.h>
#include <rcsc/action/body_clear_ball.h>
#include <rcsc/action/body_kick_one_step.h>
#include <rcsc/action/body_pass.h>

#include <rcsc/player/player_agent.h>
#include <rcsc/player/debug_client.h>
#include <rcsc/player/world_model.h>
#include <rcsc/player/intercept_table.h>

#include <rcsc/common/logger.h>
#include <rcsc/common/server_param.h>
#include <rcsc/geom/rect_2d.h>
#include <rcsc/geom/line_2d.h>

using namespace rcsc;

const std::string RoleGoalie::NAME( "Goalie" );

/*-------------------------------------------------------------------*/
/*!

 */
namespace {
rcss::RegHolder role = SoccerRole::creators().autoReg( &RoleGoalie::create,
                                                       RoleGoalie::name() );
}

/*-------------------------------------------------------------------*/
/*!

 */
bool
RoleGoalie::execute( PlayerAgent * agent )
{
    static const Rect2D our_penalty( Vector2D( -ServerParam::i().pitchHalfLength(),
                                               -ServerParam::i().penaltyAreaHalfWidth() + 1.0 ),
                                     Size2D( ServerParam::i().penaltyAreaLength() - 1.0,
                                             ServerParam::i().penaltyAreaWidth() - 2.0 ) );

    // ─── Evaluate TacticalContext for GK (GK always HOLD_POSITION, but
    //      we use aggression factor for distribution strategy) ───
    TacticalContext::instance().evaluate( agent->world(),
                                           agent->world().self().unum() );

    //////////////////////////////////////////////////////////////
    // play_on play

    // catchable
    if ( agent->world().time().cycle()
         > agent->world().self().catchTime().cycle() + ServerParam::i().catchBanCycle()
         && agent->world().ball().distFromSelf() < ServerParam::i().catchableArea() - 0.05
         && our_penalty.contains( agent->world().ball().pos() ) )
    {
        dlog.addText( Logger::ROLE,
                      __FILE__": catchable. ball dist=%.1f, my_catchable=%.1f",
                      agent->world().ball().distFromSelf(),
                      ServerParam::i().catchableArea() );
        agent->doCatch();
        agent->setNeckAction( new Neck_TurnToBall() );
    }
    else if ( agent->world().self().isKickable() )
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
RoleGoalie::doKick( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();
    const Vector2D ball_pos = wm.ball().pos();

    // ─── TacticalContext-aware distribution ───
    const double aggression = TacticalContext::instance().aggressionFactor();
    const int our_score = ( wm.ourSide() == LEFT )
        ? wm.gameMode().scoreLeft() : wm.gameMode().scoreRight();
    const int opp_score = ( wm.ourSide() == LEFT )
        ? wm.gameMode().scoreRight() : wm.gameMode().scoreLeft();
    const int goal_diff = our_score - opp_score;

    dlog.addText( Logger::ROLE,
                  __FILE__": (doKick) agg=%.2f goal_diff=%d",
                  aggression,
                  goal_diff );

    // ─── Step 1: Try short pass to nearby defender (P0 enhancement) ───
    //    Look for CB (unum 2-3) or SB (unum 4-5) within 25m,
    //    no opponent in the passing lane, teammate not under pressure.
    const double short_pass_max_dist = 25.0;
    int best_mate = 0;
    double best_mate_score = -1.0;
    Vector2D best_mate_pos;

    for ( auto & mate : wm.teammates() )
    {
        const int mate_unum = mate.unum();
        // Only short pass to defenders (CB 2-3, SB 4-5, DM 6)
        if ( mate_unum < 2 || mate_unum > 6 ) continue;
        if ( mate.posCount() > 10 ) continue; // too old position info

        const double dist = mate.pos().dist( ball_pos );
        if ( dist > short_pass_max_dist ) continue;

        // Check if opponent is near the teammate (under pressure)
        bool under_pressure = false;
        for ( auto & opp : wm.opponents() )
        {
            if ( opp.pos().dist( mate.pos() ) < 3.0 )
            {
                under_pressure = true;
                break;
            }
        }
        if ( under_pressure ) continue;

        // Check if opponent is in the passing lane (within 3m of line)
        bool lane_blocked = false;
        const Vector2D gk_to_mate = mate.pos() - ball_pos;
        const double mt_dist = gk_to_mate.r();
        if ( mt_dist > 0.01 )  // avoid division by zero (mate at ball_pos is impossible here)
        {
            for ( auto & opp : wm.opponents() )
            {
                // Simple check: is opponent between GK and teammate?
                const Vector2D gk_to_opp = opp.pos() - ball_pos;
                const double proj_dist = gk_to_opp.innerProduct( gk_to_mate )
                                         / mt_dist;
                if ( proj_dist > 0 && proj_dist < dist )
                {
                    // Opponent is between GK and teammate
                    const double perp_dist = ( gk_to_opp
                        - ( gk_to_mate / mt_dist ) * proj_dist ).r();
                    if ( perp_dist < 3.0 )
                    {
                        lane_blocked = true;
                        break;
                    }
                }
            }
        }
        if ( lane_blocked ) continue;

        // Score: prefer closer teammates, prefer CB over SB
        double score = ( 25.0 - dist ) / 25.0;
        if ( mate_unum <= 3 ) score *= 1.2; // CB bonus
        if ( mate_unum == 6 ) score *= 0.9;  // DM slight penalty (riskier)

        if ( score > best_mate_score )
        {
            best_mate_score = score;
            best_mate = mate_unum;
            best_mate_pos = mate.pos();
        }
    }

    // Try short pass if found and short pass probability check passes
    if ( best_mate > 0
         && best_mate_score > 0.3 )
    {
        dlog.addText( Logger::ROLE,
                      __FILE__": (doKick) short pass to #%d (score=%.2f)",
                      best_mate, best_mate_score );
        agent->debugClient().addMessage( "GK_ShortPass#%d", best_mate );
        Body_KickOneStep( best_mate_pos,
                          1.0  // moderate speed for safe short pass
                          ).execute( agent );
        agent->setNeckAction( new Neck_ScanField() );
        return;
    }

    // ─── Step 2: Situational clearance ───
    //    Losing → aggressive long pass; Leading → safe clearance
    if ( aggression > 0.6 )
    {
        // High aggression (losing): try a longer kick toward forwards
        Vector2D target_point;
        double pass_speed = 0.0;
        if ( Body_Pass::get_best_pass( wm, &target_point, &pass_speed, NULL )
             && target_point.x > 0.0 ) // must go forward
        {
            dlog.addText( Logger::ROLE,
                          __FILE__": (doKick) aggressive pass to (%.1f,%.1f)",
                          target_point.x, target_point.y );
            agent->debugClient().addMessage( "GK_AggressivePass" );
            Body_KickOneStep( target_point, pass_speed ).execute( agent );
            agent->setNeckAction( new Neck_ScanField() );
            return;
        }
    }

    // ─── Step 3: Default — clear the ball ───
    Body_ClearBall().execute( agent );
    agent->setNeckAction( new Neck_ScanField() );
}

/*-------------------------------------------------------------------*/
/*!
  \brief 多状态门将移动系统

  状态优先级:
    1. 出击拦截 — 空球/对手慢速带球进入禁区, GK 能先到 → 出击
    2. 动态站位 — 站在球与球门中心的连线上, 根据球距调整出击深度
    3. 基础移动 — 回退到 Bhv_GoalieBasicMove
*/
void
RoleGoalie::doMove( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();
    const Vector2D ball_pos = wm.ball().pos();
    const Vector2D self_pos = wm.self().pos();
    const Vector2D our_goal( -ServerParam::i().pitchHalfLength(), 0.0 );

    const int self_min = wm.interceptTable()->selfReachCycle();
    const int mate_min = wm.interceptTable()->teammateReachCycle();
    const int opp_min  = wm.interceptTable()->opponentReachCycle();

    // ============================================================
    // State 1: 出击拦截 — GK 能先到球且球在禁区附近
    // ============================================================
    // 条件: GK 能先到球 (self_min <= opp_min && self_min <= mate_min + 1)
    //       且球在禁区范围内 (ball_x < -36)
    //       或球在 GK 前方 5m 以内 (近距离空球)
    if ( ! wm.existKickableTeammate()
         && self_min <= opp_min
         && self_min <= mate_min + 1
         && self_min <= 3 )
    {
        const Vector2D intercept_est = wm.ball().inertiaPoint( self_min );

        // 出击条件: 球在禁区附近 或 GK 能在 2 步内到达
        if ( intercept_est.x < -30.0
             || self_min <= 2 )
        {
            dlog.addText( Logger::ROLE,
                          __FILE__": (doMove) RUSH: self_min=%d int_pt=(%.1f,%.1f)",
                          self_min, intercept_est.x, intercept_est.y );
            agent->debugClient().addMessage( "GK_Rush" );

            Body_Intercept().execute( agent );
            agent->setNeckAction( new Neck_TurnToBall() );
            return;
        }
    }

    // ============================================================
    // State 1b: Bhv_GoalieChaseBall 的原始条件 (后备)
    // ============================================================
    if ( Bhv_GoalieChaseBall::is_ball_chase_situation( agent ) )
    {
        dlog.addText( Logger::ROLE,
                      __FILE__": (doMove) ChaseBall" );
        agent->debugClient().addMessage( "GK_Chase" );
        Bhv_GoalieChaseBall().execute( agent );
        return;
    }

    // ============================================================
    // State 2: 动态站位 — 站在球与球门中心的连线上
    // ============================================================
    {
        // 球门中心
        const Vector2D goal_center( our_goal.x, 0.0 );

        // 球到球门的连线
        const Vector2D ball_to_goal = goal_center - ball_pos;
        const double ball_to_goal_dist = ball_to_goal.r();

        // GK 站位深度: 根据球距调整
        // 球远 (> 30m): GK 站在球门线上 (保守)
        // 球近 (< 15m): GK 出击到点球点附近 (积极)
        double gk_advance_ratio = 0.0;
        if ( ball_to_goal_dist > 0.1 )
        {
            // 球越近, 出击越深
            if ( ball_to_goal_dist < 15.0 )
                gk_advance_ratio = 0.6; // 球很近, 出击到 60% 位置
            else if ( ball_to_goal_dist < 25.0 )
                gk_advance_ratio = 0.3; // 中等距离
            else
                gk_advance_ratio = 0.1; // 远距离, 几乎站在门线上
        }

        // 目标点: 球门线上 + 向球方向偏移
        Vector2D target_pos = goal_center + ( ball_to_goal / ball_to_goal_dist )
                              * ( ball_to_goal_dist * gk_advance_ratio );

        // 但 GK 不能离球门线太远 (限制在禁区内)
        const double max_gk_x = our_goal.x + ServerParam::i().penaltyAreaLength() - 2.0;
        if ( target_pos.x > max_gk_x )
        {
            target_pos.x = max_gk_x;
        }

        // Y: 在球门柱之间 (-7 ~ +7), 偏向球 Y
        // 使用球 Y 的 50% 跟随
        double target_y = ball_pos.y * 0.5;
        const double goal_half_width = ServerParam::i().goalHalfWidth(); // 7.0
        target_y = std::max( -goal_half_width + 0.5,
                             std::min( goal_half_width - 0.5, target_y ) );
        target_pos.y = target_y;

        // X: 不能比球更靠前 (防止被吊射)
        if ( target_pos.x > ball_pos.x )
        {
            target_pos.x = ball_pos.x;
        }

        // 不能太靠近边柱 (保持 1m 余量)
        if ( target_pos.x < our_goal.x + 1.0 )
        {
            target_pos.x = our_goal.x + 1.0;
        }

        dlog.addText( Logger::ROLE,
                      __FILE__": (doMove) DynamicPos: target=(%.1f,%.1f) ball_dist=%.1f adv=%.2f",
                      target_pos.x, target_pos.y,
                      ball_to_goal_dist, gk_advance_ratio );
        agent->debugClient().addMessage( "GK_DynPos" );
        agent->debugClient().setTarget( target_pos );

        // 冲刺力度: 距离近用中等, 距离远用全力
        double dash_power = ServerParam::i().maxDashPower();
        const double dist_to_target = self_pos.dist( target_pos );
        if ( dist_to_target < 2.0 )
        {
            dash_power *= 0.3; // 很近了, 小碎步调整
        }
        else if ( dist_to_target < 5.0 )
        {
            dash_power *= 0.6;
        }

        if ( ! Body_GoToPoint( target_pos, 0.5, dash_power ).execute( agent ) )
        {
            Body_TurnToBall().execute( agent );
        }
        agent->setNeckAction( new Neck_TurnToBall() );
        return;
    }
}
