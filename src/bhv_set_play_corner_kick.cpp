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

/*
 * 文件：bhv_set_play_corner_kick.cpp
 * 作用：我方角球（corner kick）的踢球者与跑位者行为。
 * 所属子系统：行为层（bhv_*）/ 死球分支（角球）。
 * 关键类/函数：
 *   - Bhv_SetPlayCornerKick::execute()：is_kicker() 为真则 doKick()，否则 doMove()。
 *   - doKick()：走到球旁后，依据本地可见信息在"近柱/远柱传中"与"短角球"间选择战术，
 *     一步踢球并注册踢球后等待意图。
 *   - doKickWait()：等待队友落位（前几周期转身面向场内、扫描），超时/僵局则强制开球。
 *   - doMove()：非踢球者按阵型位跑位，贴近对方球员时用伪随机横向偏移避免被预判，并钳制
 *     在越位线内。
 *   - 匿名命名空间辅助：countOpponentsNear()（统计柱区附近可见对方数）、
 *     findShortCornerMate()（寻找身边可做短传的 SB/OH 队友）、laneClear()（传球线路是否被
 *     可见对方封堵）。
 * 关键设计点：
 *   - 仅使用本地可见、posCount 较小的对手/队友数据，绝不依赖全知全局信息。
 *   - 短角球仅在"身边有可见 SB/OH 队友 + 传球线路畅通 + 直接传中被严重盯防"时启用。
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
  统计某个点附近（本地可见的）对方球员数量——用于判断近柱/远柱区域被盯防的程度。
  只信任最近看到（posCount 较小）的对手，绝不依赖过时或全知数据。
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
        if ( (*it)->posCount() > 10 ) continue;
        // Unreliably visible (not seen for too long)
        // 中文：不可靠可见（太久没看到）
        if ( (*it)->pos().dist( point ) < radius ) ++n;
    }
    return n;
}

/*---------------------------------------------------------------*/
/*!
  为短角球寻找身边（SideBack/OffensiveHalf）的队友。
  只使用本地可见的队友数据（ourPlayer + posCount 检查）。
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
        // Only SideBack(4/5) and OffensiveHalf(7/8) are short-corner support options
        // 中文：仅 SideBack(4/5) 与 OffensiveHalf(7/8) 可作为短角球接应选项
        if ( unum != 4 && unum != 5 && unum != 7 && unum != 8 ) continue;

        const AbstractPlayerObject * p = wm.ourPlayer( unum );
        if ( ! p ) continue;
        if ( p->posCount() > 10 ) continue;
        // Not visible (not seen for too long)
        // 中文：不可见（太久没看到）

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
  针对可见对手的简单传球线路畅通性检测。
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
  执行动作：若本球员为踢球者则执行 doKick()，否则执行 doMove()。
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
  角球踢球者主逻辑：走到球旁后，依据本地可见信息在"近柱/远柱传中"与"短角球"间
  选择战术，一步踢球并注册踢球后等待意图。基于本地 wm。
 */
void
Bhv_SetPlayCornerKick::doKick( PlayerAgent * agent )
{
    dlog.addText( Logger::TEAM,
                  __FILE__": (doKick)" );

    const WorldModel & wm = agent->world();

    //
    // Go to ball position (approach from inside field, kick inward)
    // 中文：走到球的位置（从场内一侧接近，向场内踢）
    //
    if ( Bhv_GoToStaticBall( 0.0 ).execute( agent ) )
    {
        return;
    }

    //
    // wait for teammate to enter box and settle (unless forced kickoff)
    // 中文：等待队友进入禁区落位（除非被强制开球）
    //
    if ( doKickWait( agent ) )
    {
        return;
    }

    const double max_ball_speed = wm.self().kickRate() * ServerParam::i().maxPower();

    //
    // ----- corner kick tactic selection (visible data only) -----
    // 中文：----- 角球战术选择（仅使用可见数据）-----
    //
    const Vector2D ball_pos = wm.ball().pos();
    const double goal_x = ServerParam::i().pitchHalfLength();   // 52.5
    // Near post = goal post on ball side; far post = opposite goal post
    // 中文：近柱 = 与球同侧的门柱；远柱 = 相反一侧的门柱
    const double post_y = ( ball_pos.y > 0.0 ? 6.0 : -6.0 );
    // v12.4 SP1: was 7.5. Narrowed to 6.0 to ensure within goal frame (half-width 7.32m).
    // 中文：v12.4 SP1: 原 7.5。收到 6.0 确保在门框内（半宽 7.32m）。
    const double far_post_y = -post_y;

    Vector2D near_post_target( goal_x - 3.0, post_y );
    // v12.4 SP1: was goal_x-4.0. Closer to goal (3m) for more dangerous delivery.
    // 中文：v12.4 SP1: 原 goal_x-4.0。更近门柱（3m）增加威胁。
    Vector2D far_post_target( goal_x - 3.0, far_post_y );

    Vector2D target_point;
    double ball_speed = 0.0;
    std::string tactic = "NearPost";

    //
    // 3 short corner: visible SB/OH teammate nearby and passing lane is clear,
    // 中文：③ 短角球：身边有可见的 SB/OH 队友、传球线路畅通，
    // and used when a direct cross is heavily marked.
    // 中文：且直接传中被严重盯防时采用。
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

        // Moderate ball speed for teammate to trap and control
        // 中文：适中的球速，便于队友停球控制
        double d = ball_pos.dist( target_point );
        int reach = std::max( 8, static_cast< int >( std::ceil( d / 8.0 ) ) );
        ball_speed = calc_first_term_geom_series( d,
                                                  ServerParam::i().ballDecay(),
                                                  reach );
    }
    else
    {
        //
        // 1 / 2 near-post or far-post cross: pick the side with less marking
        // 中文：① / ② 近柱或远柱传中：选择被盯防较少的一侧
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

        // Quick cross into penalty area
        // 中文：快速传中进入禁区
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
  角球等待逻辑：等待队友落位（前几周期转身面向场内、扫描），超时/僵局则强制开球。
  基于本地 wm。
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

    // corner kick: give attackers extra cycles to enter box and settle
    // 中文：角球：给进攻球员额外几个周期进入禁区落位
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
  角球非踢球者跑位：按阵型位跑位，贴近对方球员时用伪随机横向偏移避免被预判，
  并钳制在越位线内。基于本地 wm。
 */
void
Bhv_SetPlayCornerKick::doMove( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();

    dlog.addText( Logger::TEAM,
                  __FILE__": (doMove)" );

    Vector2D target_point = Strategy::i().getPosition( wm.self().unum() );

    //
    // if opponent player close in front, apply small pseudo-random lateral offset so corner positioning is unpredictable
    // 中文：若对方球员紧贴身前，则做小幅伪随机横向偏移，使角球落位不可被完全预判
    // (consistent with existing throw-in/free-kick avoidance).
    // 中文：（与现有的界外球/任意球躲避模式一致）。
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
