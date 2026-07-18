// -*-c++-*-

/*!
  \file hold_ball.h
  \brief 控球（HoldBall）协同动作对象头文件
*/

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
 *本文件作用：定义具体的"控球/护球"协同动作类 HoldBall，继承自 CooperativeAction，
 *           描述一次保持控球（带球护球或原地等待）并向目标点移动的请求（Hold 类别）。
 *所属子系统：chain_action 动作链决策系统。
 *关键类：rcsc::HoldBall——构造参数：player 控球者号码、target_point 目标点、
 *           duration_step 动作持续步数、description 调试描述（默认 0）。
 *关键设计点：动作信息（控球者、目标点等）均来自本地 WorldModel 感知
 *           （去中心化，严禁使用全局球/世界模型单例）。
 */

/////////////////////////////////////////////////////////////////////

#ifndef HOLD_BALL_H
#define HOLD_BALL_H

#include "cooperative_action.h"

namespace rcsc {

// ! concrete Hold cooperative action class: describes a ball-holding request
// 中文：! 具体的"控球/护球"协同动作类（Hold 类别），描述一次保持控球的请求
class HoldBall
    : public CooperativeAction {
private:

public:

    // ! construct a ball-hold action
    // 中文：! 构造一次控球动作
    // ! \param player ball holder (initiator) number
    // 中文：! \param player 控球者（发起者）号码
    // ! \param target_point ball-control move target point
    // 中文：! \param target_point 控球移动的目标点
    // ! \param duration_step action duration in steps
    // 中文：! \param duration_step 动作持续步数
    // ! \param description debug description string (default 0)
    // 中文：! \param description 调试用描述字符串（默认 0）
    HoldBall( const int player,
              const Vector2D & target_point,
              const int duration_step,
              const char * description = 0 );
};

}

#endif
