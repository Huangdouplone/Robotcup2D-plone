// -*-c++-*-

/*!
  \file keepaway_communication.cpp
  \brief keepaway（抢圈）模式的通信规划器 源文件
*/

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
 * 文件：keepaway_communication.cpp
 * 作用：实现 keepaway（抢圈/控球）模式下的通信规划器。
 * 所属子系统：通信子系统（communication），属于 keepaway / trainer 备用模式。
 * 关键类/函数：KeepawayCommunication（继承 Communication）。
 *   - execute()：每个决策周期执行通信逻辑（说话 + 注意力分配）。
 *   - sayPlan()：播报本队的战术计划（当前未实现，返回 false）。
 *   - attentiontoSomeone()：根据本地 WorldModel 的截球表，把注意力集中到
 *     关键队友身上，确保能看到关键信息。
 * 关键设计点：去中心化，所有信息来自本地 wm（agent->world()）；
 *   通过 attentionto（关注指令）让队员重点关注持球/最近球的队友，提升态势感知。
 *   多数 keepaway 代码为备用/历史代码，但结构需可读。
 */

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "keepaway_communication.h"

#include "strategy.h"

#include <rcsc/formation/formation.h>
#include <rcsc/player/player_agent.h>
#include <rcsc/player/intercept_table.h>
#include <rcsc/player/say_message_builder.h>
#include <rcsc/player/freeform_parser.h>

#include <rcsc/common/logger.h>
#include <rcsc/common/server_param.h>
#include <rcsc/common/player_param.h>
#include <rcsc/common/audio_memory.h>
#include <rcsc/common/say_message_parser.h>

using namespace rcsc;

/*-------------------------------------------------------------------*/
/*!
  \brief 默认构造函数。
 */
KeepawayCommunication::KeepawayCommunication()
{

}

/*-------------------------------------------------------------------*/
/*!
  \brief 析构函数。本类不持有需要释放的资源，函数体为空。
 */
KeepawayCommunication::~KeepawayCommunication()
{

}

/*-------------------------------------------------------------------*/
/*!
  \brief 每个决策周期执行的通信主逻辑。
  \param agent 指向球员 Agent 自身的指针。
  \return 当未启用通信或比赛不处于 PlayOn 时返回 false；否则执行通信并返回 true。
 */
bool
KeepawayCommunication::execute( PlayerAgent * agent )
{
    // Communicate only when communication is enabled and play is in PlayOn
    // 中文：仅在“启用通信”且“比赛处于 PlayOn（正常进行）”时才进行通信
    if ( ! agent->config().useCommunication()
         || agent->world().gameMode().type() != GameMode::PlayOn )
    {
        return false;
    }

    // Broadcast team tactical plan (currently empty, always returns false)
    // 中文：播报本队战术计划（当前实现为空，恒返回 false）
    sayPlan( agent );

    // Focus attention on key teammates by local situation
    // 中文：根据本地态势把注意力集中到关键队友身上
    attentiontoSomeone( agent );

    return true;
}

/*-------------------------------------------------------------------*/
/*!
  \brief 播报本队战术计划（keepaway 模式下未实现）。
  \param agent 指向球员 Agent 自身的指针（当前未使用）。
  \return 恒返回 false，表示未发送任何计划信息。
 */
bool
KeepawayCommunication::sayPlan( PlayerAgent * )
{
    return false;
}

/*-------------------------------------------------------------------*/
/*!
  \brief 根据本地 WorldModel 的截球表，把注意力集中到关键队友身上。
  \param agent 指向球员 Agent 自身的指针。

  设计点（去中心化）：本函数仅依赖本地 wm 中的截球表（interceptTable）与
  最近球队友信息，不使用任何全知全局单例。
  优先关注“最快到达球的队友”（持球者），其次关注“最近球的队友”；
  若都不满足，则关闭注意力（doAttentiontoOff），转而扫描全场。
 */
void
KeepawayCommunication::attentiontoSomeone( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();

    // Get local intercept table: fastest teammate to ball, and shortest intercept cycles for us/teammates/opponents
    // 中文：取本地截球表：最快到达球的队友、以及我方/队友/对手的最短截球周期
    const PlayerObject * fastest_teammate = wm.interceptTable()->fastestTeammate();
    const int self_min = wm.interceptTable()->selfReachCycle();
    const int mate_min = wm.interceptTable()->teammateReachCycle();
    const int opp_min = wm.interceptTable()->opponentReachCycle();

    // Case 1: if fastest teammate to ball is faster than self and not much slower than opp, watch that ball holder
    // 中文：情况1：若最快到达球的队友比自己更快、且不会明显慢于对手，则关注该持球队友
    if ( fastest_teammate
         && fastest_teammate->unum() != Unum_Unknown )
    {
        if ( mate_min < self_min
             && mate_min <= opp_min + 1
             && mate_min <= 5 + std::min( 4, fastest_teammate->posCount() )
             && wm.ball().inertiaPoint( mate_min ).dist2( agent->effector().queuedNextSelfPos() )
             < std::pow( 35.0, 2 ) )
        {
            // Focus attention on teammate nearest to ball (ball holder)
            // 中文：将注意力集中到离球最近的队友（持球者）身上
            agent->debugClient().addMessage( "AttBallOwner%d", fastest_teammate->unum() );
            agent->doAttentionto( wm.ourSide(), fastest_teammate->unum() );
            return;
        }
    }

    // Get the teammate closest to the ball (search radius: 5 cycles)
    // 中文：取离球最近的队友（搜索半径 5 个周期）
    const PlayerObject * nearest_teammate = wm.getTeammateNearestToBall( 5 );

    // Case 2: opp approaching (<=3 cycles) and we/teammate faster, reasonable distance -> watch nearest teammate
    // 中文：情况2：对手逼近（≤3 周期）且我方/队友更快，且距离合理 → 关注最近球队友
    if ( nearest_teammate
         && nearest_teammate->unum() != Unum_Unknown
         && opp_min <= 3
         && opp_min <= mate_min
         && opp_min <= self_min
         && nearest_teammate->distFromSelf() < 45.0
         && nearest_teammate->distFromBall() < 20.0 )
    {
        agent->debugClient().addMessage( "AttBallNearest(1)%d", nearest_teammate->unum() );
        agent->doAttentionto( wm.ourSide(), nearest_teammate->unum() );
        return;
    }

    // Case 3: ball unseen for a while (posCount>=3) and nearest teammate near ball -> watch
    // 中文：情况3：球已较长时间未被看到（posCount>=3），且最近球队友离球较近 → 关注
    if ( nearest_teammate
         && nearest_teammate->unum() != Unum_Unknown
         && wm.ball().posCount() >= 3
         && nearest_teammate->distFromBall() < 20.0 )
    {
        agent->debugClient().addMessage( "AttBallNearest(2)%d", nearest_teammate->unum() );
        agent->doAttentionto( wm.ourSide(), nearest_teammate->unum() );
        return;
    }

    // Case 4: nearest teammate extremely close to ball (<2.0) -> watch
    // 中文：情况4：最近球队友离球极近（<2.0）→ 关注
    if ( nearest_teammate
         && nearest_teammate->unum() != Unum_Unknown
         && nearest_teammate->distFromSelf() < 45.0
         && nearest_teammate->distFromBall() < 2.0 )
    {
        agent->debugClient().addMessage( "AttBallNearest(3)%d", nearest_teammate->unum() );
        agent->doAttentionto( wm.ourSide(), nearest_teammate->unum() );
        return;
    }

    // Otherwise: turn off attention (stop focusing a specific teammate), rely on view scan for info
    // 中文：其他情况：关闭注意力（不再聚焦特定队友），转由视线扫描获取信息
    agent->debugClient().addMessage( "AttOff" );
    agent->doAttentiontoOff();
}
