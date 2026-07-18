// -*-c++-*-

/*
 *Copyright:

 Copyright (C) Hidehisa AKIYAMA

 This code is free software; you can redistribute it and/or
 modify it under the terms of the GNU Lesser General Public
 License as published by the Free Software Foundation; either
 version 3 of the License, or (at your option) any later version.

 This library is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 Lesser General Public License for more details.

 You should have received a copy of the GNU Lesser General Public
 License along with this library; if not, write to the Free Software
 Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA

 *EndCopyright:
 */

/*
 * 文件：bhv_custom_before_kick_off.cpp
 * 作用：实现 Bhv_CustomBeforeKickOff 开球前（before_kick_off）站位移动行为：
 *       依据比赛模式与半场计数确定本方开球侧，并修正目标站位点（避免越位、
 *       避开中圈），随后移动到该点。
 * 所属子系统：行为层（behavior），比赛开球前布阵。
 * 关键函数：execute( agent ) 主入口。
 * 关键设计点：① 仅用本地 wm（gameMode、time、self.pos）与 ServerParam
 *           （kickoffOffside、centerCircleR 等）决策，不依赖全局单例；
 *            ② 周期 0 且几乎停止时转身待命；进球后/开球前把球员摆到正确
 *            位置并扫描场地。
 */

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "bhv_custom_before_kick_off.h"

#include <rcsc/action/bhv_scan_field.h>
#include <rcsc/action/neck_turn_to_relative.h>

#include <rcsc/player/player_agent.h>
#include <rcsc/common/server_param.h>
#include <rcsc/common/logger.h>

#include <cmath> // std::isnan, std::isinf

using namespace rcsc;

// #define DEBUG_PRINT

/*-------------------------------------------------------------------*/
/*!
  \brief 开球前布阵主入口：处理周期 0 待命、进球后转身，并依据比赛模式
         与半场计数确定开球侧、修正目标站位点后移动到该点。
*/
bool
Bhv_CustomBeforeKickOff::execute( PlayerAgent * agent )
{
    const ServerParam & SP = ServerParam::i();
    const WorldModel & wm = agent->world();

    // --- Guard: fall back to safe position when coordinates are invalid ---
    // 中文：─── 防护: 坐标非法时退回安全位 ───
    if ( ! M_move_point.isValid()
         || std::isnan( M_move_point.x ) || std::isnan( M_move_point.y )
         || std::isinf( M_move_point.x ) || std::isinf( M_move_point.y ) )
    {
        M_move_point.assign( 0.0, 0.0 );
    }
    // Field clamp
    // 中文：场地钳位
    if ( M_move_point.absX() > SP.pitchHalfLength() + 2.0 )
        M_move_point.x = ( M_move_point.x > 0 ? SP.pitchHalfLength() : -SP.pitchHalfLength() );
    if ( M_move_point.absY() > SP.pitchHalfWidth() + 2.0 )
        M_move_point.y = ( M_move_point.y > 0 ? SP.pitchHalfWidth() : -SP.pitchHalfWidth() );

    // --- Ball coordinate guard ---
    // 中文：─── 球坐标防护 ───
    const Vector2D ball_pos = wm.ball().pos();
    if ( ! ball_pos.isValid()
         || std::isnan( ball_pos.x ) || std::isnan( ball_pos.y )
         || std::isinf( ball_pos.x ) || std::isinf( ball_pos.y ) )
    {
        // Invalid ball coordinate -> go straight to target position
        // 中文：球坐标非法→直接走向目标位
        agent->doMove( M_move_point.x, M_move_point.y );
        agent->setNeckAction( new Neck_TurnToRelative( 0.0 ) );
        return true;
    }

    if ( wm.time().cycle() == 0
         && wm.time().stopped() < 5 )
    {
        agent->doTurn( 0.0 );
        agent->setNeckAction( new Neck_TurnToRelative( 0.0 ) );
        return false;
    }

    if ( wm.gameMode().type() == GameMode::AfterGoal_
         && wm.self().vel().r() > 0.05 )
    {
        agent->doTurn( 180.0 );
        agent->setNeckAction( new Neck_TurnToRelative( 0.0 ) );
        return true;
    }

    // Determine own kickoff side from center circle
    // 中文：根据中圈判断本方开球侧
    SideID kickoff_side = NEUTRAL;

    if ( wm.gameMode().type() == GameMode::AfterGoal_ )
    {
        // After we concede (opponent kick-off)
        // 中文：我方被进球后（对方开球）
        if ( wm.gameMode().side() != wm.ourSide() )
        {
            kickoff_side = wm.ourSide();
        }
        else
        {
            kickoff_side = ( wm.ourSide() == LEFT
                             ? RIGHT
                             : LEFT );
        }
    }
    else
    // Before kick-off (not after goal)
    // 中文：开球前（非进球后）
    {
        // Determine kickoff side from half-count
        // 中文：根据半场计数判断开球侧
        if ( SP.halfTime() > 0 )
        {
            int half_time = SP.halfTime() * 10;
            int extra_half_time = SP.extraHalfTime() * 10;
            int normal_time = half_time * SP.nrNormalHalfs();
            int extra_time = extra_half_time * SP.nrExtraHalfs();
#ifdef DEBUG_PRINT
            dlog.addText( Logger::ACTION,
                          __FILE__": half_time=%d nr_normal_halfs=%d normal_time=%d",
                          half_time, SP.nrNormalHalfs(),
                          normal_time );
            dlog.addText( Logger::ACTION,
                          __FILE__": extra_half_time=%d nr_extra_halfs=%d extra_time=%d",
                          extra_half_time, SP.nrExtraHalfs(),
                          extra_time );
            dlog.addText( Logger::ACTION,
                          __FILE__": total_time=%d",
                          normal_time + extra_time );
#endif
            int time_flag = 0;

            if ( wm.time().cycle() <= normal_time )
            {
                time_flag = ( wm.time().cycle() / half_time ) % 2;
#ifdef DEBUG_PRINT
                dlog.addText( Logger::ACTION,
                              __FILE__": time=%d time/half_time=%d flag=%d",
                              wm.time().cycle(),
                              wm.time().cycle() / half_time,
                              time_flag );
#endif
            }
            else if ( wm.time().cycle() <= normal_time + extra_time )
            {
                int overtime = wm.time().cycle() - normal_time;
                time_flag = ( overtime / extra_half_time ) % 2;
#ifdef DEBUG_PRINT
                dlog.addText( Logger::ACTION,
                              __FILE__": overtime=%d overttime/extra_half_time=%d flag=%d",
                              overtime,
                              wm.time().cycle() / extra_half_time,
                              time_flag );
#endif
            }

            kickoff_side = ( time_flag == 0
                             ? LEFT
                             : RIGHT );
        }
        else
        {
            kickoff_side = LEFT;
        }
    }

    //
    // Correct the moving target point
    // 中文：修正移动目标点
    //
#ifdef DEBUG_PRINT
    dlog.addText( Logger::ACTION,
                  __FILE__": move_pos=(%.2f %.2f)",
                  M_move_point.x, M_move_point.y );
#endif
    if ( SP.kickoffOffside()
         && M_move_point.x >= 0.0 )
    {
        M_move_point.x = -0.001;
#ifdef DEBUG_PRINT
        dlog.addText( Logger::ACTION,
                      __FILE__": avoid kick off offside" );
#endif
    }

    if ( kickoff_side != wm.ourSide()
         && M_move_point.r() > 1.0e-3
         && M_move_point.r() < ServerParam::i().centerCircleR() + 0.1 )
    {
        M_move_point *= ( ServerParam::i().centerCircleR() + 0.5 ) / M_move_point.r();
#ifdef DEBUG_PRINT
        dlog.addText( Logger::ACTION,
                      __FILE__": avoid center circle. new pos=(%.2f %.2f)",
                      M_move_point.x, M_move_point.y );
#endif
    }

    // move to target point
    // 中文：移动到目标点
    double tmpr = ( M_move_point - wm.self().pos() ).r();
    if ( tmpr > 1.0 )
    {
        agent->doMove( M_move_point.x, M_move_point.y );
        agent->setNeckAction( new Neck_TurnToRelative( 0.0 ) );
        return true;
    }

    // In position: scan field
    // 中文：已就位：扫描场地
    return Bhv_ScanField().execute( agent );
}
