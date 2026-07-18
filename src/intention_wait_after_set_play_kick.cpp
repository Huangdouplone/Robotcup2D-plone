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
 * 文件：intention_wait_after_set_play_kick.cpp
 * 作用：实现“定位球（set play）开球后原地等待”的意图（Intention）。
 * 所属子系统：意图系统（intention_*），位于 角色/chain_action → Body_* 的决策协调层。
 * 关键类/函数：IntentionWaitAfterSetPlayKick（继承自 rcsc::SoccerIntention）。
 *   - finished()：判断本意图是否已结束。
 *   - execute()：每周期执行的具体动作。
 * 关键设计点：去中心化，所有信息均来自本地 WorldModel（agent->world()）。
 *   在定位球开出后，本意图让球员保持面向球（NeckBodyToBall），直到球被可踢、
 *   或被对方可踢、或自身不再可踢时结束，从而协调整队的后续动作。
 */

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "intention_wait_after_set_play_kick.h"


#include <rcsc/action/bhv_neck_body_to_ball.h>

#include <rcsc/player/player_agent.h>
#include <rcsc/player/debug_client.h>

#include <rcsc/common/logger.h>

using namespace rcsc;

/*-------------------------------------------------------------------*/
/*!
  \brief 默认构造函数，不持有任何状态。
 */
IntentionWaitAfterSetPlayKick::IntentionWaitAfterSetPlayKick()
{

}

/*-------------------------------------------------------------------*/
/*!
  \brief 判断本意图是否已结束。
  \param agent 指向球员 Agent 自身的指针。
  \return 当存在可踢球的对手、或自身不可踢球时返回 true（结束）；否则返回 false。
 */
bool
IntentionWaitAfterSetPlayKick::finished( const PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();

    if ( wm.existKickableOpponent() )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": finished. exist kickable opponent" );
        return true;
    }

    if ( ! wm.self().isKickable() )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": finished. no kickable" );
        return true;
    }

    return false;
}

/*-------------------------------------------------------------------*/
/*!
  \brief 每周期执行的具体动作：原地等待并保持面向球。
  \param agent 指向球员 Agent 自身的指针。
  \return 始终返回 true，表示本周期已执行动作。
 */
bool
IntentionWaitAfterSetPlayKick::execute( PlayerAgent * agent )
{
    // Log debug: executing "wait after set-play kick-off" intent
    // 中文：记录调试日志：执行“定位球开球后等待”意图
    dlog.addText( Logger::TEAM,
                  __FILE__": (execute) wait after set play kick" );

    agent->debugClient().addMessage( "Intention:Wait" );

    // Turn body and neck to the ball to keep seeing it
    // 中文：使身体与脖子都转向球，确保持续看到球
    Bhv_NeckBodyToBall().execute( agent );

    return true;
}
