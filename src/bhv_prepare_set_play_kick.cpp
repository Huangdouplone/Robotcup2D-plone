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
 * 文件：bhv_prepare_set_play_kick.cpp
 * 作用：实现 Bhv_PrepareSetPlayKick 定位球开球前的“准备”行为：先走到球旁，
 *       再按 M_wait_cycle 等待开球时机（恢复体力 / 等待队友 / 转身看球）。
 * 所属子系统：行为层（定位球 bhv_set_play* 的准备阶段）。
 * 关键函数：execute( agent ) 主入口。
 * 关键设计点：静态变量 s_rest_wait_cycle 跟踪剩余等待周期；先借助
 *           Bhv_GoToStaticBall 以期望朝向接近球，到位后根据本地 wm 判断是
 *            否仍需等待（体力不足 / 尚未看到球 / 需拖延），否则返回 false
 *            交给具体定位球 bhv 开球。
 */

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "bhv_prepare_set_play_kick.h"

#include "bhv_go_to_static_ball.h"
#include "bhv_set_play.h"

#include <rcsc/action/basic_actions.h>
#include <rcsc/action/neck_scan_field.h>
#include <rcsc/action/body_go_to_point.h>

#include <rcsc/player/player_agent.h>

#include <rcsc/common/logger.h>
#include <rcsc/common/server_param.h>

using namespace rcsc;

/*-------------------------------------------------------------------*/
/*!
  \brief 定位球开球前准备：先借助 Bhv_GoToStaticBall 走到球旁（按期望朝向），
         到位后按剩余等待周期恢复体力 / 等待队友 / 转身看球，必要时拖延开球。
         返回 false 表示准备完成，交由具体定位球 bhv 开球。
 */
bool
Bhv_PrepareSetPlayKick::execute( PlayerAgent * agent )
{
    static int s_rest_wait_cycle = -1;

    // Not yet reached the ball
    // 中文：尚未到达球旁
    if ( Bhv_GoToStaticBall( M_ball_place_angle ).execute( agent ) )
    {
        return true;
    }

    // Reached the ball
    // 中文：已到达球旁

    if ( s_rest_wait_cycle < 0 )
    {
        s_rest_wait_cycle = M_wait_cycle;
    }

    if ( s_rest_wait_cycle == 0 )
    {
        if ( agent->world().self().stamina() < ServerParam::i().staminaMax() * 0.9
             || agent->world().seeTime() != agent->world().time() )
        {
            s_rest_wait_cycle = 1;
        }
    }

    if ( s_rest_wait_cycle > 0 )
    {
        if ( agent->world().gameMode().type() == GameMode::KickOff_ )
        {
            AngleDeg moment( ServerParam::i().visibleAngle() );
            agent->doTurn( moment );
        }
        else
        {
            Body_TurnToBall().execute( agent );
        }

        agent->setNeckAction( new Neck_ScanField() );
        s_rest_wait_cycle--;

        dlog.addText( Logger::TEAM,
                      __FILE__": wait. rest cycles=%d",
                      s_rest_wait_cycle );
        return true;
    }

    s_rest_wait_cycle = -1;

    return false;
}
