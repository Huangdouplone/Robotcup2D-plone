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
 * 文件：role_keepaway_taker.cpp
 * 作用：实现 keepaway（抢圈/控球训练）模式下"抢球方"角色的每周期决策逻辑。
 */

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "role_keepaway_taker.h"


#include <rcsc/action/body_intercept.h>
#include <rcsc/action/body_clear_ball.h>

#include <rcsc/action/neck_scan_field.h>
#include <rcsc/action/neck_turn_to_ball.h>

#include <rcsc/player/player_agent.h>
#include <rcsc/player/intercept_table.h>

#include <rcsc/common/logger.h>

using namespace rcsc;

const std::string RoleKeepawayTaker::NAME( "KeepawayTaker" );

/*-------------------------------------------------------------------*/
/*!
  \brief 角色自动注册：把 RoleKeepawayTaker 注册到 SoccerRole 工厂（按 NAME 查找）
 */
namespace {
rcss::RegHolder role = SoccerRole::creators().autoReg( &RoleKeepawayTaker::create,
                                                       RoleKeepawayTaker::NAME );
}

/*-------------------------------------------------------------------*/
/*!
  \brief 每周期决策入口：可踢球则 doKick，否则 doMove
 */
bool
RoleKeepawayTaker::execute( PlayerAgent * agent )
{

    //////////////////////////////////////////////////////////////
    // Match in play (play_on)
    // 中文：比赛进行中（play_on）
    if ( agent->world().self().isKickable() )
    {
        // Kick ball
        // 中文：踢球
        doKick( agent );
    }
    else
    {
        // Off-the-ball movement
        // 中文：跑位
        doMove( agent );
    }

    return true;
}

/*-------------------------------------------------------------------*/
/*!
  \brief 抢断成功后出球（抢球方）：直接清球解围并扫场观察
 */
void
RoleKeepawayTaker::doKick( PlayerAgent * agent )
{
    Body_ClearBall().execute( agent );
    agent->setNeckAction( new Neck_ScanField() );
}

/*-------------------------------------------------------------------*/
/*!
  \brief 无球跑位（抢球方）：直接拦截来球并盯球
 */
void
RoleKeepawayTaker::doMove( PlayerAgent * agent )
{
    Body_Intercept().execute( agent );
    agent->setNeckAction( new Neck_TurnToBall() );
}
