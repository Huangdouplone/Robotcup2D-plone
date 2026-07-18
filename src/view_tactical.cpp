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

// ============================================================
// Implement the tactical view (View) behavior
// 中文：中文说明：本文件实现「战术视野（View）」行为
// 【Purpose】each cycle decides "how wide the player turns its neck/view",
// 中文：【作用】每个周期决定「球员把脖子/视野转向多宽」，
// Trade off seeing ball/teammates vs. not missing key areas.
// 中文：以在「看清球/队友」与「不漏看关键区域」间取舍。
// 【Three view widths】WIDE (wide angle, whole field) / NORMAL (medium) / NARROW (narrow, focus one point)
// 中文：【三档视野】WIDE(广角,看全场) / NORMAL(中) / NARROW(窄,盯一点)
// 【Core logic】ball lost -> immediately WIDE rescan; ball far -> NORMAL;
// 中文：【核心逻辑】球丢了→立刻 WIDE 重新扫描；球远→NORMAL；
// GK: if ball-track angle too large, relax; else SYNCH (sync to ball).
// 中文：门将盯球角度过大→放宽；其余→SYNCH(同步跟球)。
// 【This is the vehicle for the 07-08 fix】doDefault forces WIDE when posCount>=3/>=2,
// 中文：【这是 07-08 修复的载体】doDefault 里 posCount≥3/≥2 强制 WIDE，
// Fixes the old bug of ball drifting on prediction after leaving FOV and never being recovered.
// 中文：根治了「球出视野锥后一直靠预测漂移、永远找不回球」的老问题。
// ============================================================

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "view_tactical.h"

#include <rcsc/action/basic_actions.h>
#include <rcsc/action/view_synch.h>

#include <rcsc/player/player_agent.h>
#include <rcsc/player/intercept_table.h>

#include <rcsc/common/server_param.h>
#include <rcsc/common/logger.h>

using namespace rcsc;

/*-------------------------------------------------------------------*/
/*!

 */
// 【Tactical view main entry】dispatches by match mode: dead ball -> WIDE, penalty -> SYNCH,
// 中文：【战术视野主入口】按比赛模式分发：死球→WIDE、点球→SYNCH、
// Our GK kick-off -> doOurGoalieFreeKick, others -> doDefault
// 中文：我方门将开球→doOurGoalieFreeKick、其余→doDefault
bool
View_Tactical::execute( PlayerAgent * agent )
{
    dlog.addText( Logger::TEAM,
                  __FILE__": View_Tactical" );

    // Under dead-ball modes (kick-off/free kick etc.), set view width to WIDE
    // 中文：开球/任意球等死球模式下，视野宽度设为 WIDE（广角）
    switch ( agent->world().gameMode().type() ) {
    case GameMode::BeforeKickOff:
    case GameMode::AfterGoal_:
    case GameMode::PenaltySetup_:
    case GameMode::PenaltyReady_:
    case GameMode::PenaltyMiss_:
    case GameMode::PenaltyScore_:
        dlog.addText( Logger::TEAM,
                      __FILE__": doNormalChange. wide view" );
        return View_Wide().execute( agent );

    case GameMode::PenaltyTaken_:
        return View_Synch().execute( agent );

    case GameMode::GoalieCatch_:
        // Our GK kick-off
        // 中文：我方门将开球
        if ( agent->world().gameMode().side() == agent->world().ourSide() )
        {
            return doOurGoalieFreeKick( agent );
        }

    case GameMode::BackPass_:
    case GameMode::FreeKickFault_:
    case GameMode::CatchFault_:
    case GameMode::GoalKick_:
    case GameMode::KickOff_:
    case GameMode::KickIn_:
    case GameMode::CornerKick_:
    case GameMode::FreeKick_:
    case GameMode::OffSide_:
    case GameMode::IndFreeKick_:
    default:
        break;
    }

    return doDefault( agent );
}

/*-------------------------------------------------------------------*/
/*!

 */
// 【Default view decision】ball lost / too far / GK's ball-tracking angle too large -> widen view;
// 中文：【默认视野决策】球丢失/过远/门将盯球角度过大→放宽视野；
// Rest -> SYNCH (synch follow ball)
// 中文：其余→SYNCH 同步跟球
bool
View_Tactical::doDefault( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();

    if ( ! wm.ball().posValid() )
    {
        // For full-field scan
        // 中文：用于全场扫描
        return agent->doChangeView( ViewWidth::WIDE );
    }

    int self_min = wm.interceptTable()->selfReachCycle();
    int mate_min = wm.interceptTable()->teammateReachCycle();
    int opp_min = wm.interceptTable()->opponentReachCycle();
    int ball_reach_cycle = std::min( self_min, std::min( mate_min, opp_min ) );

    const Vector2D ball_pos = wm.ball().inertiaPoint( ball_reach_cycle );
    const double ball_dist = agent->effector().queuedNextSelfPos().dist( ball_pos );

    // Ball localization accuracy:
    // 中文：球定位精度：
    // if ball just left view cone (posCount >= 2) & still in relevant range,
    // 中文：若球刚掉出视野锥（posCount >= 2）且仍在相关范围内，
    // Then widen the view to re-include it in the cone as fast as possible; otherwise ball position is only predicted
    // 中文：则放宽视野把它重新纳入锥角越快越好；否则球位只剩预测值、
    // Keeps drifting every cycle, never finds the real ball again.
    // 中文：每周期继续漂移、永远找不回真球。
    // (from ballDecay; accumulated drift per cycle)
    // 中文：（由 ballDecay 推算、逐周期累积漂移）
    if ( wm.ball().posCount() >= 3 )
    {
        // Ball lost 3+ cycles -- position estimate unreliable regardless of (predicted) distance
        // 中文：球已丢失 3+ 周期——无论（预测）距离多远，位置估计都不可靠
        // Force WIDE re-scan, re-acquire visual lock ASAP;
        // 中文：强制 WIDE 重新扫描、尽快重新目视锁定；
        // if still using NARROW/NORMAL, keep missing ball & cannot recover.
        // 中文：若仍用 NARROW/NORMAL 会一直漏看、找不回球。
        dlog.addText( Logger::TEAM,
                      __FILE__": ball lost(posCount=%d) force wide to rescan",
                      wm.ball().posCount() );
        return agent->doChangeView( ViewWidth::WIDE );
    }

    if ( wm.ball().posCount() >= 2
         && ball_dist <= 25.0 )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": ball lost(posCount=%d) dist=%.2f wide to reacquire",
                      wm.ball().posCount(), ball_dist );
        return agent->doChangeView( ViewWidth::WIDE );
    }

    if ( wm.self().goalie()
         && ! wm.self().isKickable() )
    {
        const Vector2D goal_pos( - ServerParam::i().pitchHalfLength(), 0.0 );
        if ( ball_dist > 10.0
             || ball_pos.x > ServerParam::i().ourPenaltyAreaLineX()
             || ball_pos.dist( goal_pos ) > 20.0 )
        {
            AngleDeg ball_angle
                = agent->effector().queuedNextAngleFromBody( agent->effector().queuedNextBallPos() );
            double angle_diff = ball_angle.abs() - ServerParam::i().maxNeckAngle();
            if ( angle_diff > ViewWidth::width( ViewWidth::NORMAL ) * 0.5 - 3.0 )
            {
                dlog.addText( Logger::TEAM,
                              __FILE__": (goalie) ball_angle=%.1f angle_diff=%.1f change to wide",
                              ball_angle.degree(), angle_diff );
                return agent->doChangeView( ViewWidth::WIDE );
            }
            else if ( angle_diff > ViewWidth::width( ViewWidth::NARROW ) * 0.5 - 3.0 )
            {
                dlog.addText( Logger::TEAM,
                              __FILE__": (goalie) ball_angle=%.1f angle_diff=%.1f change to normal",
                              ball_angle.degree(), angle_diff );
                return agent->doChangeView( ViewWidth::NORMAL );
            }

            dlog.addText( Logger::TEAM,
                          __FILE__": (goalie) ball_angle=%.1f angle_diff=%.1f default",
                          ball_angle.degree(), angle_diff );
        }
    }

    // Ball too far
    // 中文：球距离太远
    if ( ball_dist > 40.0 )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": far ball_dist=%.2f wide",
                      ball_dist );
        return agent->doChangeView( ViewWidth::WIDE );
    }

    if ( ball_dist > 20.0 )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": far ball_dist=%.2f normal",
                      ball_dist );
        return agent->doChangeView( ViewWidth::NORMAL );
    }

    if ( ball_dist > 10.0 )
    {
        AngleDeg ball_angle
            = agent->effector().queuedNextAngleFromBody( agent->effector().queuedNextBallPos() );
        if ( ball_angle.abs() > 120.0 )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": big angle_diff=%.1f wide",
                          ball_angle.abs() );
            return agent->doChangeView( ViewWidth::WIDE );
        }
    }

    // Deprecated: kept for reference (early check for kickable teammate/opponent)
    // 中文：已弃用：保留作参考（早期判定「是否有可踢球队友/对手」）
    //const bool teammate_kickable = agent->world().existKickableTeammate();
    //const bool opponent_kickable = agent->world().existKickableOpponent();

    double teammate_ball_dist = 1000.0;
    double opponent_ball_dist = 1000.0;

    if ( ! agent->world().teammatesFromBall().empty() )
    {
        teammate_ball_dist
            = agent->world().teammatesFromBall().front()->distFromBall();
    }

    if ( ! agent->world().opponentsFromBall().empty() )
    {
        opponent_ball_dist
            = agent->world().opponentsFromBall().front()->distFromBall();
    }

    if ( ! wm.self().goalie()
         && teammate_ball_dist > 5.0
         && opponent_ball_dist > 5.0
         && ball_dist > 10.0
         && wm.ball().distFromSelf() > 10.0 )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": teammate_dist=%.2f opponent_dist=%.2f normal",
                      teammate_ball_dist, opponent_ball_dist );
        return agent->doChangeView( ViewWidth::NORMAL );
    }

    dlog.addText( Logger::TEAM,
                  __FILE__": default synch" );
    return View_Synch().execute( agent );

}

/*-------------------------------------------------------------------*/
/*!

 */
bool
View_Tactical::doOurGoalieFreeKick( PlayerAgent * agent )
{
    if ( agent->world().self().goalie() )
    {
        return View_Wide().execute( agent );
    }

    return doDefault( agent );
}
