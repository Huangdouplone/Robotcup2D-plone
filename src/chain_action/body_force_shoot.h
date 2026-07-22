// -*-c++-*-

/*!
  \file body_force_shoot.h
  \brief 以最大力量将球强行踢向对方球门.
*/
// English: File body_force_shoot.h; kick the ball forcibly toward the opponent's goal with maximum power (force shoot).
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
 *本文件作用：定义 Body_ForceShoot 行为动作，以最大力量将球直接踢向对方球门（强行射门），
 *           用于明显射门机会下、忽略精度而追求球速与穿透力的场景。
 *所属子系统：chain_action 动作链决策系统 → Body_*（rcsc 底层动作原语层）。
 *关键类：Body_ForceShoot——继承自 rcsc::BodyAction，重写 execute(agent) 执行强力射门。
 *关键设计点：
 *  - 作为动作链中"射门"动作的底层执行体，由上层行为（如 Bhv_ChainAction）在决策射门后
 *    调用；执行完全依赖本机 WorldModel（wm，来自本地感知），严禁使用 Ball::i()/
 *    WorldModel::i() 等全局单例。
 *  - execute() 始终返回 true（动作必然执行）。
 */
// English: This file defines the Body_ForceShoot action, which kicks the ball directly toward the opponent's goal with maximum power (force shoot), used when there is an obvious shooting chance and speed/penetration matter more than accuracy. Subsystem: chain_action action-chain decision system -> Body_* (rcsc low-level action primitive layer). Key class: Body_ForceShoot, inheriting from rcsc::BodyAction and overriding execute(agent) to perform the force shoot. Design notes: - as the low-level executor of the "shoot" action in the action chain, it is called by upper behaviors (e.g. Bhv_ChainAction) after deciding to shoot; it relies entirely on the local WorldModel (wm, from local perception) and must NOT use global singletons such as Ball::i()/WorldModel::i(). - execute() always returns true (the action is always performed).
/////////////////////////////////////////////////////////////////////

#ifndef BODY_FORCE_SHOOT_H
#define BODY_FORCE_SHOOT_H

#include <rcsc/player/soccer_action.h>

/*!
  \class Body_ForceShoot
  \brief 以最大力量将球直接踢向对方球门（强行射门）
*/
// English: Class Body_ForceShoot: kick the ball directly toward the opponent's goal with maximum power (force shoot).
class Body_ForceShoot
    : public rcsc::BodyAction {

public:
    /*!
      \brief 构造函数
     */
    // English: Constructor.
    Body_ForceShoot();

    /*!
      \brief 执行射门动作
      \param agent 指向智能体自身的指针
      \return 始终返回 true
     */
    // English: Execute the shooting action. \param agent pointer to the agent itself. \return always returns true.
    bool execute( rcsc::PlayerAgent * agent );
};

#endif
