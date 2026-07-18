// -*-c++-*-

/*!
  \file dribble.h
  \brief 带球（Dribble）协同动作对象头文件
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
 *本文件作用：定义具体的"带球（运球）"协同动作类 Dribble，继承自 CooperativeAction，
 *           描述一次带球向目标点推进的请求（动作链中 Dribble 类别节点）。
 *所属子系统：chain_action 动作链决策系统。
 *关键类：rcsc::Dribble——构造参数：dribbler 带球者号码、target_point 目标点、
 *           ball_speed 球速、kick_count 踢球次数、turn_count 转向次数、dash_count
 *           冲刺次数、description 调试描述（默认 0）。
 *关键设计点：动作信息（带球者、目标点、各动作计数等）均来自本地 WorldModel 感知
 *           （去中心化，严禁使用全局球/世界模型单例）。
 */

/////////////////////////////////////////////////////////////////////

#ifndef DRIBBLE_H
#define DRIBBLE_H

#include "cooperative_action.h"

#include <rcsc/geom/vector_2d.h>
#include <rcsc/game_time.h>
#include <rcsc/types.h>

#include <boost/shared_ptr.hpp>

namespace rcsc {

// ! concrete Dribble cooperative action class: describes a dribble request
// 中文：! 具体的"带球（运球）"协同动作类（Dribble 类别），描述一次带球请求
class Dribble
    : public CooperativeAction {
private:

public:

    // ! construct a dribble action
    // 中文：! 构造一次带球动作
    // ! \param dribbler dribbler (initiator) number
    // 中文：! \param dribbler 带球者（发起者）号码
    // ! \param target_point dribble advance target point
    // 中文：! \param target_point 带球推进的目标点
    // ! \param ball_speed initial ball speed
    // 中文：! \param ball_speed 首拍球速
    // ! \param kick_count number of kicks
    // 中文：! \param kick_count 踢球次数
    // ! \param turn_count number of turns
    // 中文：! \param turn_count 转向次数
    // ! \param dash_count number of dashes
    // 中文：! \param dash_count 冲刺次数
    // ! \param description debug description string (default 0)
    // 中文：! \param description 调试用描述字符串（默认 0）
    Dribble( const int dribbler,
             const rcsc::Vector2D & target_point,
             const double & ball_speed,
             const int kick_count,
             const int turn_count,
             const int dash_count,
             const char * description = 0 );

};

}

#endif
