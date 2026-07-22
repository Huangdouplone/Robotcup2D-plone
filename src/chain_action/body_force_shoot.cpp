// -*-c++-*-

/*!
  \file body_force_shoot.cpp
  \brief kick ball to goal by force
*/
// 中文：文件 body_force_shoot.cpp；以最大力量将球踢向对方球门（强行射门）。
/*
 *Copyright:

 Copyright (C) Hiroki SHIMORA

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
 * 文件：body_force_shoot.cpp
 * 所属子系统：chain_action（动作链决策系统）中的底层动作原语（Body_*）
 * 作用：实现 Body_ForceShoot，即"强行射门"。当没有正常的射门线路时，仍然
 *       强制把球往对方球门方向踢，作为最后的进攻尝试。它优先尝试常规射门，
 *       失败后再依次用一步踢、智能踢等方式强行出球。
 * 关键类：Body_ForceShoot（动作执行体，提供 execute 方法）
 * 关键设计点：
 *   1) 先尝试 rcsc 的 Bhv_Shoot（常规射门决策），成功则直接返回。
 *   2) 若紧邻可踢球对手，先用一步踢(Body_KickOneStep)力争快速出球。
 *   3) 否则用 Body_SmartKick 智能踢把球踢向球门，再用一步踢兜底。
 *   4) 目标点统一为对方球门中心（ServerParam::i().theirTeamGoalPos()）。
 */
// English: File: body_force_shoot.cpp. Subsystem: chain_action (action-chain decision system), a low-level Body_* action primitive. Implements Body_ForceShoot, i.e. "force shoot": when no normal shooting lane exists, it still forces the ball toward the opponent's goal as a last attacking attempt. It first tries a normal shot, then falls back to one-step kick / smart kick to force the ball out.
/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "body_force_shoot.h"

#include <rcsc/player/player_agent.h>
#include <rcsc/common/server_param.h>
#include <rcsc/common/logger.h>

#include <rcsc/action/bhv_shoot.h>
#include <rcsc/action/body_smart_kick.h>
#include <rcsc/action/body_kick_one_step.h>

/*-------------------------------------------------------------------*/
/*!
 * 构造函数：Body_ForceShoot 无特殊成员，仅做默认初始化。
*/
// English: Constructor: Body_ForceShoot has no special members and only performs default initialization.
Body_ForceShoot::Body_ForceShoot()
{
}

/*-------------------------------------------------------------------*/
/*!
 * 功能：执行强行射门动作。
 * 参数：agent - 球员智能体（提供世界模型 world() 与动作执行 effector）
 * 返回：true 表示动作已发起（本函数始终返回 true，即尽力出球）。
 * 关键步骤：
 *   1) 先尝试常规 Bhv_Shoot，成功即返回。
 *   2) 若身旁有可踢球对手，用一步踢争取立刻脱困射门。
 *   3) 否则用智能踢(Body_SmartKick)把球踢向对方球门，再用一步踢兜底。
 */
// English: Function: execute the force-shoot action. Parameter: agent - the player agent (provides the world model world() and the action effector). Returns true once the action is initiated (this function always returns true, i.e. it tries its best to release the ball). Key steps: 1) first try the normal Bhv_Shoot; return on success. 2) if a kickable opponent is nearby, use a one-step kick to escape and shoot immediately. 3) otherwise use Body_SmartKick to kick the ball toward the opponent's goal, with a one-step kick as fallback.
bool
Body_ForceShoot::execute( rcsc::PlayerAgent * agent )
{
    rcsc::dlog.addText( rcsc::Logger::ACTION,
                        __FILE__": execute()" );
    agent->debugClient().addMessage( "ForceShoot" );

    if ( rcsc::Bhv_Shoot().execute( agent ) )
    {
        rcsc::dlog.addText( rcsc::Logger::ACTION,
                            __FILE__": ForceShoot -> Body_Shoot2008" );

        return true;
    }

    const rcsc::ServerParam & param = rcsc::ServerParam::i();

    const rcsc::Vector2D target = param.theirTeamGoalPos();

    rcsc::dlog.addText( rcsc::Logger::ACTION,
                        __FILE__": no course, force kick" );
    agent->debugClient().setTarget( target );

    if ( agent->world().existKickableOpponent() )
    {
        if ( rcsc::Body_KickOneStep( target, param.ballSpeedMax() )
             .execute( agent ) )
        {
            return true;
        }
    }

    if ( rcsc::Body_SmartKick( target,
                               param.ballSpeedMax(),
                               param.ballSpeedMax() * 0.96,
                               3 ).execute( agent ) )
    {
        return true;
    }

    if ( rcsc::Body_KickOneStep( target, param.ballSpeedMax() )
         .execute( agent ) )
    {
        return true;
    }

    return true;
}
