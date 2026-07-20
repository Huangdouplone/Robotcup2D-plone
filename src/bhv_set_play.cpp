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
 * 文件：bhv_set_play.cpp
 * 作用：死球（set play）决策的总入口与公共工具。
 * 所属子系统：行为层（bhv_* / 决策分层中的死球总调度）。
 * 关键类/函数：
 *   - Bhv_SetPlay::execute()：按当前 GameMode 把死球分派给开球/界外球/角球/球门球/
 *     间接任意球/对方死球移动等具体行为；门将走 Bhv_GoalieFreeKick 或间接任意球分支。
 *   - get_set_play_dash_power()：根据是否我方死球、体力、相对球/阵型位位置计算冲刺力度。
 *   - get_avoid_circle_point()：计算绕开"以球为圆心的保护圆"的走位子目标（对方死球时
 *     占位常用），在匿名命名空间内实现 can_go_to() 做线段-圆相交可行性判断。
 *   - is_kicker()：基于本地 WorldModel 判定当前球员是否为最近踢球者（含第二候选比较，
 *     优先使用实际球员位置而非阵型位）。
 *   - is_delaying_tactics_situation()：判断是否处于"拖延战术"情境（领先且临近终场或刚被
 *     对方恢复球权），此时我方死球可不急于开球。
 *   - doBasicTheirSetPlayMove()：对方死球时按阵型位走位，并绕开球/越位线。
 * 关键设计点：
 *   - 完全去中心化：所有判定只依赖本地 wm，不依赖任何全知全局单例。
 *   - 门将不在普通死球分派里，单独处理。
 */

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "bhv_set_play.h"

#include "strategy.h"
#include "tactical_context.h"
// v5.1: for findMarkTarget in set play defense
// 中文：v5.1：用于定位球防守中的 findMarkTarget

#include "bhv_goalie_free_kick.h"
#include "bhv_set_play_free_kick.h"
#include "bhv_set_play_goal_kick.h"
#include "bhv_set_play_kick_off.h"
#include "bhv_set_play_kick_in.h"
#include "bhv_set_play_corner_kick.h"
#include "bhv_set_play_indirect_free_kick.h"
#include "bhv_their_goal_kick_move.h"

#include <rcsc/action/basic_actions.h>
#include <rcsc/action/bhv_before_kick_off.h>
#include <rcsc/action/bhv_scan_field.h>
#include <rcsc/action/body_go_to_point.h>
#include <rcsc/action/neck_scan_field.h>
#include <rcsc/action/neck_turn_to_ball_or_scan.h>

#include <rcsc/player/player_agent.h>
#include <rcsc/player/debug_client.h>

#include <rcsc/common/audio_memory.h>
#include <rcsc/common/logger.h>
#include <rcsc/common/server_param.h>
#include <rcsc/geom/circle_2d.h>
#include <rcsc/geom/line_2d.h>
#include <rcsc/geom/segment_2d.h>

#include <vector>
#include <algorithm>
#include <limits>
#include <cstdio>

// #define DEBUG_PRINT

using namespace rcsc;

/*-------------------------------------------------------------------*/
/*!
  死球总入口：依据当前比赛模式（GameMode）分派给对应的具体死球行为；
  门将单独走门将分支。始终返回 true（表示已接管该周期决策）。
 */
bool
Bhv_SetPlay::execute( PlayerAgent * agent )
{
    dlog.addText( Logger::TEAM,
                  __FILE__": Bhv_SetPlay" );

    const WorldModel & wm = agent->world();

#ifdef DEBUG_PRINT
    Vector2D home_pos = Strategy::i().getPosition( wm.self().unum() );
    if ( ! home_pos.isValid() )
    {
        std::cerr << agent->config().teamName() << ": "
                  << wm.self().unum()
                  << " ***ERROR*** illegal home position."
                  << std::endl;
        home_pos.assign( 0.0, 0.0 );
    }

    dlog.addCircle( Logger::TEAM,
                    home_pos, 0.5, "#0000ff", true );
#endif


    if ( wm.self().goalie() )
    {
        if ( wm.gameMode().type() != GameMode::BackPass_
             && wm.gameMode().type() != GameMode::IndFreeKick_ )
        {
            Bhv_GoalieFreeKick().execute( agent );
        }
        else
        {
            Bhv_SetPlayIndirectFreeKick().execute( agent );
        }

        return true;
    }

    switch ( wm.gameMode().type() ) {
    case GameMode::KickOff_:
        if ( wm.gameMode().side() == wm.ourSide() )
        {
            return Bhv_SetPlayKickOff().execute( agent );
        }
        else
        {
            doBasicTheirSetPlayMove( agent );
            return true;
        }
        break;
    case GameMode::KickIn_:
        if ( wm.gameMode().side() == wm.ourSide() )
        {
            return Bhv_SetPlayKickIn().execute( agent );
        }
        else
        {
            doBasicTheirSetPlayMove( agent );
            return true;
        }
        break;
    case GameMode::CornerKick_:
        if ( wm.gameMode().side() == wm.ourSide() )
        {
            return Bhv_SetPlayCornerKick().execute( agent );
        }
        else
        {
            doBasicTheirSetPlayMove( agent );
            return true;
        }
        break;
    case GameMode::GoalKick_:
        if ( wm.gameMode().side() == wm.ourSide() )
        {
            return Bhv_SetPlayGoalKick().execute( agent );
        }
        else
        {
            return Bhv_TheirGoalKickMove().execute( agent );
        }
        break;
    case GameMode::BackPass_:
    case GameMode::IndFreeKick_:
        return Bhv_SetPlayIndirectFreeKick().execute( agent );
        break;
    case GameMode::FoulCharge_:
    case GameMode::FoulPush_:
        if ( wm.ball().pos().x < ServerParam::i().ourPenaltyAreaLineX() + 1.0
             && wm.ball().pos().absY() < ServerParam::i().penaltyAreaHalfWidth() + 1.0 )
        {
            return Bhv_SetPlayIndirectFreeKick().execute( agent );
        }
        else if ( wm.ball().pos().x > ServerParam::i().theirPenaltyAreaLineX() - 1.0
                  && wm.ball().pos().absY() < ServerParam::i().penaltyAreaHalfWidth() + 1.0 )
        {
            return Bhv_SetPlayIndirectFreeKick().execute( agent );
        }
        break;
#if 0
    case GameMode::FreeKick_:
    case GameMode::CornerKick_:
    case GameMode::GoalieCatch_:
    // after catch
    // 中文：接球后
    case GameMode::Offside_:
    case GameMode::FreeKickFault_:
    case GameMode::CatchFault_:
#endif
    default:
        break;
    }

    if ( wm.gameMode().isOurSetPlay( wm.ourSide() ) )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": our set play" );
        return Bhv_SetPlayFreeKick().execute( agent );
    }
    else
    {
        doBasicTheirSetPlayMove( agent );
        return true;
    }

    return false;
}

/*-------------------------------------------------------------------*/
/*!
  \brief 求定位球冲刺功率：依是否我方死球、体力、相对球/阵型位置计算安全力度。
*/
double
Bhv_SetPlay::get_set_play_dash_power( const PlayerAgent * agent )
{
#if 1
    const WorldModel & wm = agent->world();

    if ( ! wm.gameMode().isOurSetPlay( wm.ourSide() ) )
    {
        Vector2D target_point = Strategy::i().getPosition( wm.self().unum() );
        if ( target_point.x > wm.self().pos().x )
        {
            if ( wm.ball().pos().x < -30.0
                 && target_point.x < wm.ball().pos().x )
            {
                return wm.self().getSafetyDashPower( ServerParam::i().maxDashPower() );
            }

            double rate = 0.0;
            if ( wm.self().stamina() > ServerParam::i().staminaMax() * 0.8 )
            {
                rate = 1.5 * wm.self().stamina() / ServerParam::i().staminaMax();
            }
            else
            {
                rate = 0.9
                    * ( wm.self().stamina() - ServerParam::i().recoverDecThrValue() )
                    / ServerParam::i().staminaMax();
                rate = std::max( 0.0, rate );
            }

            return ( wm.self().playerType().staminaIncMax()
                     * wm.self().recovery()
                     * rate );
        }
    }

    return wm.self().getSafetyDashPower( ServerParam::i().maxDashPower() );
#else
    if ( agent->world().gameMode().type() == GameMode::PenaltySetup_ )
    {
        return agent->world().self().getSafetyDashPower( ServerParam::i().maxDashPower() );
    }

    double rate;
    if ( agent->world().self().stamina() > ServerParam::i().staminaMax() * 0.8 )
    {
        rate = 1.5
            * agent->world().self().stamina()
            / ServerParam::i().staminaMax();
    }
    else
    {
        rate = 0.9
            * ( agent->world().self().stamina()
                - ServerParam::i().recoverDecThrValue() )
            / ServerParam::i().staminaMax();
        rate = std::max( 0.0, rate );
    }

    return ( agent->world().self().playerType().staminaIncMax()
             * agent->world().self().recovery()
             * rate );
#endif
}

namespace {

bool
can_go_to( const int count,
           const WorldModel & wm,
           const Circle2D & ball_circle,
           const Vector2D & target_point )
{
    Segment2D move_line( wm.self().pos(), target_point );

    int n_intersection = ball_circle.intersection( move_line, nullptr, nullptr );

    dlog.addText( Logger::TEAM,
                  "%d: (can_go_to) check target=(%.2f %.2f) intersection=%d",
                  count, target_point.x, target_point.y,
                  n_intersection );
    dlog.addLine( Logger::TEAM,
                  wm.self().pos(), target_point,
                  "#0000ff" );
    char num[8];
    snprintf( num, 8, "%d", count );
    dlog.addMessage( Logger::TEAM,
                     target_point, num,
                     "#0000ff" );

    if ( n_intersection == 0 )
    {
        dlog.addText( Logger::TEAM,
                      "%d: (can_go_to) ok(1)", count );
        return true;
    }

    if ( n_intersection == 1 )
    {
        AngleDeg angle = ( target_point - wm.self().pos() ).th();

        dlog.addText( Logger::TEAM,
                      "%d: (can_go_to) intersection=1 angle_diff=%.1f",
                      count,
                      ( angle - wm.ball().angleFromSelf() ).abs() );
        if ( ( angle - wm.ball().angleFromSelf() ).abs() > 80.0 )
        {
            dlog.addText( Logger::TEAM,
                          "%d: (can_go_to) ok(2)", count );
            return true;
        }
    }

    return false;
}

}
// end noname namespace
// 中文：结束匿名命名空间

/*-------------------------------------------------------------------*/
/*!
  计算绕开"以球为圆心保护圆"的走位子目标点：若目标点可直接到达则原样返回，
  否则以球为中心按角度方向搜索一个不与球圆相交、且不越界的落点。基于本地 wm。
 */
Vector2D
Bhv_SetPlay::get_avoid_circle_point( const WorldModel & wm,
                                     const Vector2D & target_point )
{
    const ServerParam & SP = ServerParam::i();

    const double avoid_radius
        = SP.centerCircleR()
        + wm.self().playerType().playerSize();
    const Circle2D ball_circle( wm.ball().pos(), avoid_radius );

#ifdef DEBUG_PRINT
    dlog.addText( Logger::TEAM,
                  __FILE__": (get_avoid_circle_point) first_target=(%.2f %.2f)",
                  target_point.x, target_point.y );
    dlog.addCircle( Logger::TEAM,
                    wm.ball().pos(), avoid_radius,
                    "#ffffff" );
#endif

    if ( can_go_to( -1, wm, ball_circle, target_point ) )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (get_avoid_circle_point) ok, first point" );
        return target_point;
    }

    AngleDeg target_angle = ( target_point - wm.self().pos() ).th();
    if ( target_point == wm.self().pos() )
    {
        target_angle = ( target_point - wm.ball().pos() ).th();
    }
    AngleDeg ball_target_angle = ( target_point - wm.ball().pos() ).th();
    bool ball_is_left = wm.ball().angleFromSelf().isLeftOf( target_angle );

    const int ANGLE_DIVS = 6;
    std::vector< Vector2D > subtargets;
    subtargets.reserve( ANGLE_DIVS );

    const int angle_step = ( ball_is_left ? 1 : -1 );

    int count = 0;
    int a = angle_step;

#ifdef DEBUG_PRINT
    dlog.addText( Logger::TEAM,
                  __FILE__": (get_avoid_circle_point) ball_target_angle=%.1f angle_step=%d",
                  ball_target_angle.degree(), angle_step );
#endif

    for ( int i = 1; i < ANGLE_DIVS; ++i, a += angle_step, ++count )
    {
        AngleDeg angle = ball_target_angle + (180.0/ANGLE_DIVS)*a;
        Vector2D new_target = wm.ball().pos()
            + Vector2D::from_polar( avoid_radius + 1.0, angle );

        dlog.addText( Logger::TEAM,
                      "%d: a=%d angle=%.1f (%.2f %.2f)",
                      count, a, angle.degree(),
                      new_target.x, new_target.y );

        if ( new_target.absX() > SP.pitchHalfLength() + SP.pitchMargin() - 1.0
             || new_target.absY() > SP.pitchHalfWidth() + SP.pitchMargin() - 1.0 )
        {
            dlog.addText( Logger::TEAM,
                          "%d: out of field",
                          count );
            break;
        }

        if ( can_go_to( count, wm, ball_circle, new_target ) )
        {
            return new_target;
        }
    }

    a = -angle_step;
    for ( int i = 1; i < ANGLE_DIVS*2; ++i, a -= angle_step, ++count )
    {
        AngleDeg angle = ball_target_angle + (180.0/ANGLE_DIVS)*a;
        Vector2D new_target = wm.ball().pos()
            + Vector2D::from_polar( avoid_radius + 1.0, angle );

#ifdef DEBUG_PRINT
        dlog.addText( Logger::TEAM,
                      "%d: a=%d angle=%.1f (%.2f %.2f)",
                      count, a, angle.degree(),
                      new_target.x, new_target.y );
#endif
        if ( new_target.absX() > SP.pitchHalfLength() + SP.pitchMargin() - 1.0
             || new_target.absY() > SP.pitchHalfWidth() + SP.pitchMargin() - 1.0 )
        {
#ifdef DEBUG_PRINT
            dlog.addText( Logger::TEAM,
                          "%d: out of field",
                          count );
#endif
            break;
        }

        if ( can_go_to( count, wm, ball_circle, new_target ) )
        {
            return new_target;
        }
    }

    return target_point;
}

/*-------------------------------------------------------------------*/
/*!
  基于本地 WorldModel 判定当前球员是否为最近的踢球者：比较所有非门将队友到球的
  距离选出最近（kicker）与第二近（second_kicker），结合自身是否在二者之中，以及
  与对方球员的相对距离做最终判定。优先使用实际可见位置而非阵型位。
 */
bool
Bhv_SetPlay::is_kicker( const PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();

    //if ( setplayCount() < 1 )
    //     if ( wm.lastSetPlayStartTime().cycle() > wm.time().cycle() - 2 )
    //     {
    //         return false;
    //     }

    if ( wm.gameMode().type() == GameMode::GoalieCatch_
         && wm.gameMode().side() == wm.ourSide()
         && ! wm.self().goalie() )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (is_kicker) goalie free kick" );
        return false;
    }

    int kicker_unum = 0;
    double min_dist2 = std::numeric_limits< double >::max();
    int second_kicker_unum = 0;
    double second_min_dist2 = std::numeric_limits< double >::max();
    for ( int unum = 1; unum <= 11; ++unum )
    {
        if ( unum == wm.ourGoalieUnum() ) continue;

        // Prefer actual player positions over formation positions to avoid picking far-away players
        // 中文：优先使用实际球员位置（而非阵型位），避免选到阵型位近但实际很远的球员
        Vector2D player_pos;
        const AbstractPlayerObject * p = wm.ourPlayer( unum );
        if ( p && p->pos().isValid() && p->posCount() <= 5 )
        {
            player_pos = p->pos();
        }
        else
        {
            player_pos = Strategy::i().getPosition( unum );
        }
        if ( ! player_pos.isValid() ) continue;

        double d2 = player_pos.dist2( wm.ball().pos() );
        if ( d2 < second_min_dist2 )
        {
            second_kicker_unum = unum;
            second_min_dist2 = d2;

            if ( second_min_dist2 < min_dist2 )
            {
                std::swap( second_kicker_unum, kicker_unum );
                std::swap( second_min_dist2, min_dist2 );
            }
        }
    }

    dlog.addText( Logger::TEAM,
                  __FILE__": (is_kicker) kicker_unum=%d second_kicker_unum=%d",
                  kicker_unum, second_kicker_unum );

    const AbstractPlayerObject * kicker = nullptr;
    const AbstractPlayerObject * second_kicker = nullptr;

    if ( kicker_unum != 0 )
    {
        kicker = wm.ourPlayer( kicker_unum );
    }

    if ( second_kicker_unum != 0 )
    {
        second_kicker = wm.ourPlayer( second_kicker_unum );
    }

    if ( ! kicker )
    {
        if ( ! wm.teammatesFromBall().empty()
             && wm.teammatesFromBall().front()->distFromBall() < wm.ball().distFromSelf() * 0.9 )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": (is_kicker) first kicker #%d (second=%d)",
                          kicker_unum, second_kicker_unum );
            return false;
        }

        dlog.addText( Logger::TEAM,
                      __FILE__": (is_kicker) self(1)" );
        return true;
    }

    if ( kicker
         && second_kicker
         && ( kicker->unum() == wm.self().unum()
              || second_kicker->unum() == wm.self().unum() ) )
    {
        if ( std::sqrt( min_dist2 ) < std::sqrt( second_min_dist2 ) * 0.95 )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": (is_kicker) kicker->unum=%d  (1)",
                          kicker->unum() );
            return ( kicker->unum() == wm.self().unum() );
        }
        else if ( kicker->distFromBall() < second_kicker->distFromBall() * 0.95 )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": (is_kicker) kicker->unum=%d  (2)",
                          kicker->unum() );
            return ( kicker->unum() == wm.self().unum() );
        }
        else if ( second_kicker->distFromBall() < kicker->distFromBall() * 0.95 )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": (is_kicker) kicker->unum=%d  (3)",
                          kicker->unum() );
            return ( second_kicker->unum() == wm.self().unum() );
        }
        else  if ( ! wm.teammatesFromBall().empty()
                   && wm.teammatesFromBall().front()->distFromBall() < wm.self().distFromBall() * 0.95 )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": (is_kicker) other kicker",
                          kicker->unum() );
            return false;
        }
        else
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": (is_kicker) self(2)" );
            return true;
        }
    }

    dlog.addText( Logger::TEAM,
                  __FILE__": (is_kicker) kicker->unum=%d",
                  kicker->unum() );

    return ( kicker->unum() == wm.self().unum() );
}

/*-------------------------------------------------------------------*/
/*!
  判断是否处于"拖延战术"情境：领先且净胜球不超过 1、临近终场（或刚被对方恢复球权
  且我方领先）时返回 true，提示我方死球可不必急于开球。基于本地 wm。
 */
bool
Bhv_SetPlay::is_delaying_tactics_situation( const PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();

#if 1
    const int real_set_play_count = wm.time().cycle() - wm.lastSetPlayStartTime().cycle();
    const int wait_buf = ( wm.gameMode().type() == GameMode::GoalKick_
                           ? 15
                           : 2 );

    if ( real_set_play_count >= ServerParam::i().dropBallTime() - wait_buf )
    {
        return false;
    }
#endif

    int our_score = ( wm.ourSide() == LEFT
                      ? wm.gameMode().scoreLeft()
                      : wm.gameMode().scoreRight() );
    int opp_score = ( wm.ourSide() == LEFT
                      ? wm.gameMode().scoreRight()
                      : wm.gameMode().scoreLeft() );

#if 1
    if ( wm.audioMemory().recoveryTime().cycle() >= wm.time().cycle() - 10 )
    {
        if ( our_score > opp_score )
        {
            return true;
        }
    }
#endif

    long cycle_thr = std::max( 0,
                               ServerParam::i().nrNormalHalfs()
                               * ( ServerParam::i().halfTime() * 10 )
                               - 500 );

    if ( wm.time().cycle() < cycle_thr )
    {
        return false;
    }

    if ( our_score > opp_score
         && our_score - opp_score <= 1 )
    {
        return true;
    }

    return false;
}

/*-------------------------------------------------------------------*/
/*!
  执行动作：对方死球时，按阵型位走位并绕开以球为圆心的保护圆与越位线
  （开球时额外避免越位）。到位后转身朝向球。基于本地 wm。
 */
void
Bhv_SetPlay::doBasicTheirSetPlayMove( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();

    Vector2D target_point = Strategy::i().getPosition( wm.self().unum() );

    dlog.addText( Logger::TEAM,
                  __FILE__": their set play. HomePosition=(%.2f, %.2f)",
                  target_point.x, target_point.y );

    // v5.1: Set play defense — marking and zonal assignments
    // 中文：v5.1: 定位球防守 — 盯人与区域分配
    {
        const int unum = wm.self().unum();
        const Vector2D our_goal = ServerParam::i().ourTeamGoalPos();
        const Rect2D our_pen = ServerParam::i().ourPenaltyArea();
        bool mark_done = false;

        if ( unum == 2 || unum == 3 )
        {
            // CB: mark nearest opponent in our penalty area (goal-side 1m)
            // 中文：CB: 盯禁区内最近对手 (球门方向偏移 1m)
            double nearest_dist = 999.0;
            Vector2D nearest_opp_pos;
            bool found = false;
            for ( const auto & opp : wm.opponents() )
            {
                if ( opp.unum() == 1 ) continue;
                if ( ! our_pen.contains( opp.pos() ) ) continue;
                double d = opp.pos().dist( our_goal );
                if ( d < nearest_dist ) { nearest_dist = d; nearest_opp_pos = opp.pos(); found = true; }
            }
            if ( found )
            {
                Vector2D goal_dir = ( our_goal - nearest_opp_pos );
                double gl = goal_dir.r();
                if ( gl > 0.1 ) target_point = nearest_opp_pos + ( goal_dir / gl ) * 1.0;
                else target_point = nearest_opp_pos;
                mark_done = true;
            }
        }
        else if ( unum == 6 )
        {
            // DM: cover penalty arc top
            // 中文：DM: 站禁区弧顶
            target_point = Vector2D( ServerParam::i().ourPenaltyAreaLineX() + 2.0, 0.0 );
            mark_done = true;
        }
        else if ( unum == 4 || unum == 5 )
        {
            // SB: cover near/far post
            // 中文：SB: 封近/远门柱
            double post_y = ( unum == 4 )
                ? -ServerParam::i().goalHalfWidth()
                : ServerParam::i().goalHalfWidth();
            target_point = Vector2D( our_goal.x + 1.0, post_y );
            mark_done = true;
        }
        else if ( unum == 7 || unum == 8 )
        {
            // OH: mark nearest opponent outside box (midfield support)
            // 中文：OH: 盯禁区外最近对手 (中场接应者)
            double nearest_dist = 999.0;
            Vector2D nearest_opp_pos;
            bool found = false;
            for ( const auto & opp : wm.opponents() )
            {
                if ( opp.unum() == 1 ) continue;
                if ( our_pen.contains( opp.pos() ) ) continue;
                // skip in-box (CB handles)
                // 中文：禁区内跳过（由中后卫处理）
                if ( opp.pos().x > 0.0 ) continue;
                // skip opponents in their half
                // 中文：跳过对方半场的对手
                double d = wm.self().pos().dist( opp.pos() );
                if ( d < nearest_dist && d < 20.0 ) { nearest_dist = d; nearest_opp_pos = opp.pos(); found = true; }
            }
            if ( found )
            {
                Vector2D goal_dir = ( our_goal - nearest_opp_pos );
                double gl = goal_dir.r();
                if ( gl > 0.1 ) target_point = nearest_opp_pos + ( goal_dir / gl ) * 1.5;
                else target_point = nearest_opp_pos;
                mark_done = true;
            }
        }

        if ( mark_done )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": set play defense mark. unum=%d target=(%.1f,%.1f)",
                          unum, target_point.x, target_point.y );
            agent->debugClient().addMessage( "SetPlayMark" );
        }
    }

    double dash_power = Bhv_SetPlay::get_set_play_dash_power( agent );

    Vector2D ball_to_target = target_point - wm.ball().pos();

    if ( ball_to_target.r() < 11.0 )
    {
        double under = std::pow( 11.0, 2 ) - std::pow( ball_to_target.y, 2 );
        double xdiff = std::sqrt( std::max( 0.0, under ) );
        target_point.x = wm.ball().pos().x - xdiff;

        dlog.addText( Logger::TEAM,
                      __FILE__": avoid circle(1). adjust x. x_diff=%.1f newPos=(%.2f %.2f)",
                      xdiff,
                      target_point.x, target_point.y );

        if ( target_point.x < -45.0 )
        {
            target_point = wm.ball().pos();
            target_point += ball_to_target.setLengthVector( 11.0 );

            dlog.addText( Logger::TEAM,
                          __FILE__": avoid circle(2). adjust len. new_pos=(%.2f %.2f)",
                          target_point.x, target_point.y );
        }
    }

    //
    // Avoid offside at kick-off
    // 中文：避免开球越位
    //
    if ( wm.gameMode().type() == GameMode::KickOff_
         && ServerParam::i().kickoffOffside() )
    {
        target_point.x = std::min( -1.0e-5, target_point.x );

        dlog.addText( Logger::TEAM,
                      __FILE__": avoid kickoff offside. (%.2f %.2f)",
                      target_point.x, target_point.y );
    }

    //
    // Find sub-goal point around the ball
    // 中文：寻找绕球的子目标点
    //
    dlog.addText( Logger::TEAM,
                  __FILE__": find sub target to avoid ball circle" );
    Vector2D adjusted_point = get_avoid_circle_point( wm, target_point );

    //
    // Go to target point
    // 中文：走到目标点
    //
    double dist_thr = wm.ball().distFromSelf() * 0.1;
    if ( dist_thr < 0.7 ) dist_thr = 0.7;

    if ( adjusted_point != target_point
         && wm.ball().pos().dist( target_point ) > 10.0
         && wm.self().inertiaFinalPoint().dist( adjusted_point ) < dist_thr )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": reverted to the first target point" );
        adjusted_point = target_point;
    }

    //agent->debugClient().addMessage( "GoTo" );
    agent->debugClient().setTarget( target_point );
    agent->debugClient().addCircle( target_point, dist_thr );

    if ( ! Body_GoToPoint( adjusted_point,
                           dist_thr,
                           dash_power
                           ).execute( agent ) )
    {
        // Already positioned
        // 中文：已经就位
        AngleDeg body_angle = wm.ball().angleFromSelf();
        if ( body_angle.degree() < 0.0 ) body_angle -= 90.0;
        else body_angle += 90.0;

        Body_TurnToAngle( body_angle ).execute( agent );
    }

    agent->setNeckAction( new Neck_TurnToBall() );
}
