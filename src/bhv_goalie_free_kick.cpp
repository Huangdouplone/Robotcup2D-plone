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
 * 文件：bhv_goalie_free_kick.cpp
 * 作用：实现 Bhv_GoalieFreeKick 门将主罚任意球行为：门将作为开球者时，先
 *       等待接球稳定，再移动到踢球点，最后选择“安全短传给后卫 / 标准传球
 *       / 大脚解围”之一执行。
 * 所属子系统：行为层（门将专用行为 bhv_goalie*，定位球分支）。
 * 关键函数：execute() 主入口（状态机：等待→首次移动→二次移动→开球）；
 *           getKickPoint() 在候选点中选避开对手密集的踢球点；
 *           doKick() 决定短传/传球/解围；doWait() 等待并转向球。
 * 关键设计点：① 含新增的“战术感知短传”逻辑（P0）：优先将球安全短传给
 *            就近且不被逼抢的后卫，减少盲目大脚失误；② 全部基于本地 wm
 *            （队友/对手位置、传球线路遮挡），去中心化决策。
 */

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "bhv_goalie_free_kick.h"

#include "bhv_goalie_basic_move.h"
#include "fm_params.h"

#include <rcsc/action/body_clear_ball.h>
#include <rcsc/action/body_pass.h>
#include <rcsc/action/body_kick_one_step.h>
#include <rcsc/action/basic_actions.h>
#include <rcsc/action/neck_scan_field.h>

#include <rcsc/player/player_agent.h>
#include <rcsc/player/debug_client.h>

#include <rcsc/common/logger.h>
#include <rcsc/common/server_param.h>
#include <rcsc/geom/rect_2d.h>

/*-------------------------------------------------------------------*/
/*!
  \brief 门将主罚任意球主入口：按“等待→首次移动→二次移动→开球”状态机执行。
*/
bool
Bhv_GoalieFreeKick::execute( rcsc::PlayerAgent * agent )
{
    static bool s_first_move = false;
    static bool s_second_move = false;
    static int s_second_wait_count = 0;

    rcsc::dlog.addText( rcsc::Logger::TEAM,
                        __FILE__": Bhf_GoalieFreeKick" );
    if ( agent->world().gameMode().type() != rcsc::GameMode::GoalieCatch_
         || agent->world().gameMode().side() != agent->world().ourSide()
         || ! agent->world().self().isKickable() )
    {
        rcsc::dlog.addText( rcsc::Logger::TEAM,
                            __FILE__": Bhv_GoalieFreeKick. Not a goalie catch mode" );

        Bhv_GoalieBasicMove().execute( agent );
        return true;
    }


    const long time_diff
        = agent->world().time().cycle()
        - agent->effector().getCatchTime().cycle();
    //- M_catch_time.cycle();

    // reset flags & wait
    // 中文：重置标志并等待
    if ( time_diff <= 2 )
    {
        s_first_move = false;
        s_second_move = false;
        s_second_wait_count = 0;

        doWait( agent );
        return true;
    }

    // First move
    // 中文：首次移动
    if ( ! s_first_move )
    {
        rcsc::Vector2D move_target( rcsc::ServerParam::i().ourPenaltyAreaLineX() - 1.5,
                                    agent->world().ball().pos().y > 0.0 ? -13.0 : 13.0 );
        //rcsc::Vector2D move_target( -45.0, 0.0 );
        s_first_move = true;
        s_second_move = false;
        s_second_wait_count = 0;
        agent->doMove( move_target.x, move_target.y );
        agent->setNeckAction( new rcsc::Neck_ScanField );
        return true;
    }

    // After first move
    // 中文：首次移动之后
    // wait for stamina recovery or teammate support
    // 中文：等待体力恢复或等待队友接应
    rcsc::Rect2D our_pen( rcsc::Vector2D( -52.5, -40.0 ),
                          rcsc::Vector2D( -36.0, 40.0 ) );
    if ( time_diff < 20
         || agent->world().setplayCount() < 3
         || ( time_diff < rcsc::ServerParam::i().dropBallTime() - 15
              && ( agent->world().self().stamina() < rcsc::ServerParam::i().staminaMax() * 0.9
                   || agent->world().existTeammateIn( our_pen, 20, true )
                   )
              )
         )
    {
        doWait( agent );
        return true;
    }

    // Secondary move
    // 中文：二次移动
    if ( ! s_second_move )
    {
        rcsc::Vector2D kick_point = getKickPoint( agent );
        agent->doMove( kick_point.x, kick_point.y );
        agent->setNeckAction( new rcsc::Neck_ScanField );
        s_second_move = true;
        s_second_wait_count = 0;
        return true;
    }

    s_second_wait_count++;

    // After secondary move
    // 中文：二次移动之后
    // wait for observation (see synced with time)
    // 中文：等待观察信息（see 与 time 同步）
    if ( s_second_wait_count < 5
         || agent->world().seeTime() != agent->world().time() )
    {
        doWait( agent );
        return true;
    }

    s_first_move = false;
    s_second_move = false;
    s_second_wait_count = 0;

    // Register kickoff intent
    // 中文：登记开球意图
    doKick( agent );

    return true;
}

/*-------------------------------------------------------------------*/
/*!
  \brief 在若干候选踢球点中，选择“对手密集度（距离倒数之和）最低”的点作为门将开球点。
*/
rcsc::Vector2D
Bhv_GoalieFreeKick::getKickPoint( const rcsc::PlayerAgent * agent )
{
    static const double base_x = -43.0;
    static const double base_y = 10.0;

    std::vector< std::pair< rcsc::Vector2D, double > > candidates;
    candidates.reserve( 4 );
    candidates.push_back( std::make_pair( rcsc::Vector2D( base_x, base_y ), 0.0 ) );
    candidates.push_back( std::make_pair( rcsc::Vector2D( base_x, -base_y ), 0.0 ) );
    candidates.push_back( std::make_pair( rcsc::Vector2D( base_x, 0.0 ), 0.0 ) );

    const rcsc::PlayerPtrCont::const_iterator opps_end
        = agent->world().opponentsFromSelf().end();
    for ( rcsc::PlayerPtrCont::const_iterator o
              = agent->world().opponentsFromSelf().begin();
          o != opps_end;
          ++o )
    {
        for ( std::vector< std::pair< rcsc::Vector2D, double > >::iterator it = candidates.begin();
              it != candidates.end();
              ++it )
        {
            const double d2 = (*o)->pos().dist2( it->first );
            it->second += 1.0 / std::max( d2, 0.0001 );
        }
    }

    rcsc::Vector2D best_pos = candidates.front().first;
    double min_cong = 10000.0;
    for ( std::vector< std::pair< rcsc::Vector2D, double > >::iterator it = candidates.begin();
          it != candidates.end();
          ++it )
    {
        if ( it->second < min_cong )
        {
            best_pos = it->first;
            min_cong = it->second;
        }
    }

    return best_pos;
}

/*-------------------------------------------------------------------*/
/*!
  \brief 决定门将开球方式：优先“战术感知短传”给就近后卫，否则标准传球或解围。
*/
void
Bhv_GoalieFreeKick::doKick( rcsc::PlayerAgent * agent )
{
    const rcsc::WorldModel & wm = agent->world();
    const rcsc::Vector2D ball_pos = wm.ball().pos();

    // P0: tactical-perception-based short-pass options
    // 中文：─── P0：基于战术感知的短传选项 ───
    // Before a standard Body_Pass, first look for a safe short pass to a nearby defender (CB/SB).
    // 中文：在尝试标准 Body_Pass 之前，先寻找一个安全的短传给就近后卫（CB/SB）。
    // This reduces errors from blind long clears and builds possession from the back.
    // 中文：这能减少盲目大脚导致的失误，从后场开始组织控球。

    const double short_pass_max_dist = 30.0;
    int best_defender = 0;
    rcsc::Vector2D best_defender_pos;
    double best_defender_score = -1.0;

    for ( auto & mate : wm.teammates() )
    {
        int unum = mate.unum();
        if ( unum < 2 || unum > 6 ) continue;
        // only defenders
        // 中文：仅防守球员
        if ( mate.posCount() > 10 ) continue;

        double dist = mate.pos().dist( ball_pos );
        if ( dist > short_pass_max_dist ) continue;

        // Check if teammate is pressured by opponent
        // 中文：检查队友是否被对手逼抢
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

        // Check if pass lane is blocked by opponent
        // 中文：检查传球线路是否被对手封堵
        bool lane_blocked = false;
        rcsc::Vector2D gk_to_mate = mate.pos() - ball_pos;
        double mt_dist = gk_to_mate.r();
        if ( mt_dist > 0.01 )
        // avoid division by zero
        // 中文：避免除以零
        {
            for ( auto & opp : wm.opponents() )
            {
                rcsc::Vector2D gk_to_opp = opp.pos() - ball_pos;
                double proj = gk_to_opp.innerProduct( gk_to_mate ) / mt_dist;
                if ( proj > 0 && proj < mt_dist )
                {
                    rcsc::Vector2D perp = gk_to_opp - ( gk_to_mate / mt_dist ) * proj;
                    if ( perp.r() < 3.0 )
                    {
                        lane_blocked = true;
                        break;
                    }
                }
            }
        }
        if ( lane_blocked ) continue;

        double score = ( short_pass_max_dist - dist ) / short_pass_max_dist;
        if ( unum <= 3 ) score *= 1.2;
        // Center back (CB) weighting bonus
        // 中文：中后卫（CB）加权加成

        if ( score > best_defender_score )
        {
            best_defender_score = score;
            best_defender = unum;
            best_defender_pos = mate.pos();
        }
    }

    // If suitable target found, execute short pass
    // 中文：找到合适目标则执行短传
    if ( best_defender > 0 && best_defender_score > 0.3 )
    {
        agent->debugClient().addMessage( "GK_Short#%d", best_defender );
        rcsc::dlog.addText( rcsc::Logger::TEAM,
                            __FILE__": short pass to #%d (score=%.2f)",
                            best_defender, best_defender_score );
        rcsc::Body_KickOneStep( best_defender_pos,
                                std::max( 1.2, wm.self().kickRate() * 0.7 )
                                ).execute( agent );
        agent->setNeckAction( new rcsc::Neck_ScanField() );
        return;
    }

    // --- Standard ball distribution: Body_Pass or ClearBall ---
    // 中文：─── 标准出球方式：Body_Pass 或 ClearBall ───
    rcsc::Vector2D target_point;
    double pass_speed = 0.0;

    if  ( rcsc::Body_Pass::get_best_pass( agent->world(), &target_point, &pass_speed, NULL )
          && target_point.dist( rcsc::Vector2D( -50.0, 0.0 ) ) > 20.0 )
    {
        double opp_dist = 100.0;
        const rcsc::PlayerObject * opp
            = agent->world().getOpponentNearestTo( target_point, 20, &opp_dist );
        agent->debugClient().addMessage( "GKickOppDist%.1f", opp ? opp_dist : 1000.0 );
        if ( ! opp || opp_dist > 3.0 )
        {
            rcsc::Body_KickOneStep( target_point,
                                    pass_speed ).execute( agent );
            rcsc::dlog.addText( rcsc::Logger::TEAM,
                                __FILE__": register goalie kick intention. to (%.1f, %.1f)",
                                target_point.x,
                                target_point.y );
            agent->setNeckAction( new rcsc::Neck_ScanField() );
            return;
        }
    }

    rcsc::Body_ClearBall().execute( agent );
    agent->setNeckAction( new rcsc::Neck_ScanField() );
}

/*-------------------------------------------------------------------*/
/*!
  \brief 等待时机：转身面向球门线方向（必要时面向球）并扫描场地。
*/
void
Bhv_GoalieFreeKick::doWait( rcsc::PlayerAgent * agent )
{
    const rcsc::WorldModel & wm = agent->world();
    rcsc::Vector2D face_target( 0.0, 0.0 );

    if ( wm.self().pos().x > rcsc::ServerParam::i().ourPenaltyAreaLineX()
         - rcsc::ServerParam::i().ballSize()
         - wm.self().playerType().playerSize()
         - 0.5 )
    {
        face_target.assign( rcsc::ServerParam::i().ourPenaltyAreaLineX() - 1.0,
                            0.0 );
    }

    rcsc::Body_TurnToPoint( face_target ).execute( agent );
    agent->setNeckAction( new rcsc::Neck_ScanField() );
}
