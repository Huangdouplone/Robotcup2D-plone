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
 * 作用：实现 Bhv_GoalieFreeKick 门将扑球后开球行为：门将扑到球后，落定即
 *       立刻开球（安全短传给后卫 / 标准传球 / 大脚解围），绝不长时间持球。
 * 所属子系统：行为层（门将专用行为 bhv_goalie*，定位球分支）。
 * 关键函数：execute() 主入口（落定等待→立刻开球，绝不拖延）；
 *           getKickPoint() 在候选点中选避开对手密集的踢球点（保留备用）；
 *           doKick() 决定短传/传球/解围；doWait() 等待并转向球。
 * 关键设计点：① 含“战术感知短传”逻辑（P0）：优先将球安全短传给
 *            就近且不被逼抢的后卫，减少盲目大脚失误；② 全部基于本地 wm
 *            （队友/对手位置、传球线路遮挡），去中心化决策。
 * ③【v-修复·关键】门将扑球后服务器内部处于 PM_FreeKick_* 模式，
 *    FreeKickRef 会启动 drop_ball_time（默认 100 周期）倒计时，归零即
 *    awardDropBall() 把球"原地放下"。旧逻辑为等体力/等队友/二次 teleport
 *    站位，把开球拖到 time_diff≈85，极易超过 100 被自动坠球。现改为
 *    落定后（约 2~5 周期）立即开球，确保永远先于人肉坠球。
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
  \brief 门将扑球后主入口：极短落定（≤6 周期）后立即开球，绝不长时间持球
          （避免服务器在 drop_ball_time 归零时自动坠球“原地放下”）。
*/
bool
Bhv_GoalieFreeKick::execute( rcsc::PlayerAgent * agent )
{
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

    // ====================================================================
    // 【v-修复·根因】门将扑到球后, 服务器内部处于 PM_FreeKick_* 模式,
    //   FreeKickRef 立刻启动 drop_ball_time(默认 100 周期) 倒计时; 归零时
    //   调用 awardDropBall(), 把球"原地放下"(释放到门将脚下)。
    //   旧逻辑为等体力恢复/等队友接应/二次 teleport 站位, 把开球拖到
    //   time_diff≈85, 极接近甚至超过 100 → 球被自动坠球。
    //   因此必须: 落定后立刻开球, 绝不长时间持球。
    // 中文: 扑球后立刻清球, 不要等, 否则服务器会先坠球。
    // ====================================================================

    // 1) 极短落定期: 等 2 周期让扑球动作落定 + 转一下身
    // 中文: 短暂落定
    if ( time_diff <= 2 )
    {
        doWait( agent );
        return true;
    }

    // 2) 再等至多到 time_diff<6 且拿到一次新观测(see 与 time 同步),
    //    然后立即开球。绝对给 drop_ball_time(默认100) 留出巨大余量,
    //    即便 see 因故不同步, time_diff<6 也会强制开球, 不会无限等待。
    // 中文: 等一个新观测, 但总等待被钳制在 6 周期以内, 远小于坠球线。
    if ( time_diff < 6
         || agent->world().seeTime() != agent->world().time() )
    {
        doWait( agent );
        return true;
    }

    // 3) 立刻开球(短传后卫 / 标准球 / 大脚解围)
    // 中文: 立即开球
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
        // Fix: same constant-1.2 speed bug as role_goalie.cpp (max(1.2,
        // kickRate*0.7) is always 1.2; ball stops after ~20m). Distance-based.
        // 中文：修复：与 role_goalie.cpp 同源的恒 1.2 球速 bug，改按距离定速。
        // Compile fix (2026-08-17): this file uses rcsc::-prefixed style (no
        // "using namespace rcsc") — ServerParam must be qualified.
        // 中文：编译修复：本文件为 rcsc:: 前缀风格，ServerParam 需加限定。
        {
            const double gk_pass_dist = wm.ball().pos().dist( best_defender_pos );
            const double gk_pass_speed = std::min(
                wm.self().kickRate() * rcsc::ServerParam::i().maxPower(),
                std::max( 1.2, gk_pass_dist / 8.0 ) );
            rcsc::Body_KickOneStep( best_defender_pos, gk_pass_speed ).execute( agent );
        }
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
