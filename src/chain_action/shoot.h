// -*-c++-*-

/*!
  \file shoot.h
  \brief 射门（Shoot）协同动作对象头文件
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
 *本文件作用：定义具体的"射门"协同动作类 Shoot，继承自 CooperativeAction，描述一次
 *           射门（把球踢向对方球门）的请求（动作链中 Shoot 类别节点，通常为终局动作）。
 *所属子系统：chain_action 动作链决策系统。
 *关键类：rcsc::Shoot——构造参数：shooter 射门者号码、target_point 射门目标点（通常为
 *           球门）、ball_speed 球速、duration_step 持续步数、kick_count 踢球次数、
 *           description 调试描述（默认 0）。
 *关键设计点：动作信息（射门者、目标点、球速等）均来自本地 WorldModel 感知
 *           （去中心化，严禁使用全局球/世界模型单例）。
 */

/////////////////////////////////////////////////////////////////////

#ifndef SHOOT_H
#define SHOOT_H

#include "cooperative_action.h"

namespace rcsc {

// ! concrete Shoot cooperative action class: describes a shoot request (usually action-chain terminal)
// 中文：! 具体的"射门"协同动作类（Shoot 类别），描述一次射门请求（通常为动作链终局）
class Shoot
    : public CooperativeAction {
private:

public:

    // ! construct a shoot action
    // 中文：! 构造一次射门动作
    // ! \param shooter shooter (initiator) number
    // 中文：! \param shooter 射门者（发起者）号码
    // ! \param target_point shoot target point (usually opponent goal)
    // 中文：! \param target_point 射门目标点（通常是对方球门）
    // ! \param ball_speed ball speed
    // 中文：! \param ball_speed 球速
    // ! \param duration_step action duration in steps
    // 中文：! \param duration_step 动作持续步数
    // ! \param kick_count number of kicks
    // 中文：! \param kick_count 踢球次数
    // ! \param description debug description string (default 0)
    // 中文：! \param description 调试用描述字符串（默认 0）
    Shoot( const int shooter,
           const Vector2D & target_point,
           const double & ball_speed,
           const int duration_step,
           const int kick_count,
           const char * description = 0 );

};

}

#endif
