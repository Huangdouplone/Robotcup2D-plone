// -*-c++-*-

/*!
  \file keepaway_communication.h
  \brief keepaway（抢圈）模式的通信规划器 头文件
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
 * 文件：keepaway_communication.h
 * 作用：声明 keepaway 模式下的通信规划器类 KeepawayCommunication。
 * 所属子系统：通信子系统（communication），属于 keepaway / trainer 备用模式。
 * 关键类/函数：KeepawayCommunication（继承 Communication），提供
 *   execute()（通信主逻辑）、sayPlan()（播报计划）、attentiontoSomeone()
 *   （注意力分配）。详见对应 .cpp。
 * 关键设计点：所有信息均来自本地 WorldModel（agent->world()）。
 */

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
class KeepawayCommunication
    : public Communication {
public:

    /*!
      \brief 默认构造函数。
     */
    KeepawayCommunication();
    /*!
      \brief 析构函数。
     */
    ~KeepawayCommunication();

    /*!
      \brief 通信主逻辑：在 PlayOn 下执行说话与注意力分配。
      \param agent 指向球员 Agent 自身的指针。
      \return 是否成功执行通信逻辑。
     */
    virtual
    bool execute( rcsc::PlayerAgent * agent );

private:

    /*!
      \brief 播报本队战术计划（当前未实现）。
      \param agent 指向球员 Agent 自身的指针。
     */
    bool sayPlan( rcsc::PlayerAgent * agent );

    /*!
      \brief 根据本地态势把注意力集中到关键队友身上。
      \param agent 指向球员 Agent 自身的指针。
     */
    void attentiontoSomeone( rcsc::PlayerAgent * agent );
};

#endif
