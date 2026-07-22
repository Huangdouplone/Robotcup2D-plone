// -*-c++-*-

/*!
  \file keepaway_communication.h
  \brief keepaway（抢圈）模式的通信规划器 头文件
*/

// English: File: keepaway_communication.h. Brief: header file for the communication planner used in the keepaway (keep-away / rondo) training mode.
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
 * 文件：keepaway_communication.h
 * 作用：声明 keepaway 模式下的通信规划器类 KeepawayCommunication。
 * 所属子系统：通信子系统（communication），属于 keepaway / trainer 备用模式。
 * 关键类/函数：KeepawayCommunication（继承 Communication），提供
 *   execute()（通信主逻辑）、sayPlan()（播报计划）、attentiontoSomeone()
 *   （注意力分配）。详见对应 .cpp。
 * 关键设计点：所有信息均来自本地 WorldModel（agent->world()）。
 */

// English: File: keepaway_communication.h. Purpose: declares the KeepawayCommunication class, the communication planner for the keepaway mode. Subsystem: the communication subsystem (communication), belonging to the keepaway / trainer fallback mode. Key class/function: KeepawayCommunication (inherits Communication), providing execute() (main communication logic), sayPlan() (broadcast plan) and attentiontoSomeone() (attention allocation). See the corresponding .cpp for details. Key design point: all information comes from the local WorldModel (agent->world()).
/////////////////////////////////////////////////////////////////////

#ifndef KEEPAWAY_COMMUNICATION_H
#define KEEPAWAY_COMMUNICATION_H

#include "communication.h"

#include <rcsc/game_time.h>
#include <rcsc/types.h>

namespace rcsc {
class WorldModel;
}

/*!
  \class KeepawayCommunication
  \brief keepaway 模式下的通信规划器，决定“说什么”和“关注谁”。
 */
// English: Class: KeepawayCommunication. Brief: the communication planner for the keepaway mode, which decides 'what to say' and 'whom to pay attention to'.
class KeepawayCommunication
    : public Communication {
public:

    /*!
      \brief 默认构造函数。
     */
// English: Brief: default constructor.
    KeepawayCommunication();
    /*!
      \brief 析构函数。
     */
// English: Brief: destructor.
    ~KeepawayCommunication();

    /*!
      \brief 通信主逻辑：在 PlayOn 下执行说话与注意力分配。
      \param agent 指向球员 Agent 自身的指针。
      \return 是否成功执行通信逻辑。
     */
// English: Brief: main communication logic: performs speaking and attention allocation during PlayOn. \param agent pointer to the player agent itself. \return whether the communication logic was executed successfully.
    virtual
    bool execute( rcsc::PlayerAgent * agent );

private:

    /*!
      \brief 播报本队战术计划（当前未实现）。
      \param agent 指向球员 Agent 自身的指针。
     */
// English: Brief: broadcasts the team's tactical plan (currently not implemented). \param agent pointer to the player agent itself.
    bool sayPlan( rcsc::PlayerAgent * agent );

    /*!
      \brief 根据本地态势把注意力集中到关键队友身上。
      \param agent 指向球员 Agent 自身的指针。
     */
// English: Brief: focuses attention on key teammates based on the local game situation. \param agent pointer to the player agent itself.
    void attentiontoSomeone( rcsc::PlayerAgent * agent );
};

#endif
