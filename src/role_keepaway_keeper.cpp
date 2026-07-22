// -*-c++-*-
// 中文：Emacs 模式行，声明本文件以 C++ 语法解析。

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
 * 文件：role_keepaway_keeper.cpp
 * 作用：实现 keepaway（抢圈/控球训练）模式下"持球方"角色的每周期决策逻辑。
 */
// File: role_keepaway_keeper.cpp
// Purpose: Implements the per-cycle decision logic of the "ball holder" role in
//   keepaway (possession-drill) mode.

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "role_keepaway_keeper.h"

#include "strategy.h"

#include "bhv_chain_action.h"

#include <rcsc/action/body_go_to_point.h>
#include <rcsc/action/body_intercept.h>
#include <rcsc/action/body_turn_to_ball.h>

#include <rcsc/action/neck_turn_to_ball_or_scan.h>
#include <rcsc/action/neck_scan_field.h>

#include <rcsc/player/player_agent.h>
#include <rcsc/player/intercept_table.h>

#include <rcsc/common/logger.h>
#include <rcsc/common/server_param.h>

using namespace rcsc;

const std::string RoleKeepawayKeeper::NAME( "KeepawayKeeper" );

/*-------------------------------------------------------------------*/
/*!
  \brief 角色自动注册：把 RoleKeepawayKeeper 注册到 SoccerRole 工厂（按 NAME 查找）
 */
// English: Automatic role registration: registers RoleKeepawayKeeper into the
//   SoccerRole factory (looked up by NAME).
namespace {
rcss::RegHolder role = SoccerRole::creators().autoReg( &RoleKeepawayKeeper::create,
                                                       RoleKeepawayKeeper::NAME );
}

/*-------------------------------------------------------------------*/
/*!
  \brief 每周期决策入口：可踢球则 doKick，否则 doMove
 */
bool
RoleKeepawayKeeper::execute( PlayerAgent * agent )
{

    bool kickable = agent->world().self().isKickable();
    if ( agent->world().existKickableTeammate()
         && ! agent->world().teammatesFromBall().empty()
         && agent->world().teammatesFromBall().front()->distFromBall()
         < agent->world().ball().distFromSelf() )
    {
        kickable = false;
    }

    if ( kickable )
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
  \brief 持球出球（控球方）：交给 chain action 统一规划安全出球以保持球权
 */
// English: Ball-out play (ball holder): delegates to chain action for a unified
//   safe pass plan to keep possession.
void
RoleKeepawayKeeper::doKick( PlayerAgent * agent )
{
    if ( Bhv_ChainAction().execute( agent ) )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (execute) do chain action" );
        agent->debugClient().addMessage( "ChainAction" );
    }
}

/*-------------------------------------------------------------------*/
/*!
  \brief 无球跑位（控球方）：能先于队友断球则拦截，否则回到阵型 home 位置并扫场观察
 */
// English: Off-ball positioning (ball holder): intercept if able to reach the ball
//   before teammates, otherwise return to the home formation position and scan.
void
RoleKeepawayKeeper::doMove( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();

    const int self_min = wm.interceptTable()->selfReachCycle();
    const int mate_min = wm.interceptTable()->teammateReachCycle();

    if ( ! wm.existKickableTeammate()
         && self_min <= mate_min + 1 )
    {
        Vector2D face_point( 0.0, 0.0 );
        Body_Intercept( true, face_point ).execute( agent );
        agent->setNeckAction( new Neck_TurnToBallOrScan() );
        return;
    }

    const Vector2D home_pos = Strategy::i().getPosition( wm.self().unum() );


    if ( ! Body_GoToPoint( home_pos,
                           0.5,
                           ServerParam::i().maxDashPower() ).execute( agent ) )
    {
        Body_TurnToBall().execute( agent );
    }

    agent->setNeckAction( new Neck_TurnToBallOrScan() );
}
