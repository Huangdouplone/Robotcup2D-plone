// -*-c++-*-

/*!
  \file bhv_normal_dribble.h
  \brief 普通带球（normal dribble）行为
*/

/*
 *Copyright:

 Copyright (C) Hidehisa AKIYAMA

 This code is free software; you can redistribute it and/or
 modify it under the terms of the GNU Lesser General Public
 License as published by the Free Software Foundation; either
 version 2.1 of the License, or (at your option) any later version.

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
 *本文件作用：定义行为 Bhv_NormalDribble，将动作链给出的一个"普通带球"协同动作
 *           （CooperativeAction 的 Dribble 类别）落实为具体的 rcsc 底层动作序列（带球
 *           推进），并可附带颈部/视角动作。
 *所属子系统：chain_action 动作链决策系统（行为层，连接协同动作与 rcsc Body_* 原语）。
 *关键类：Bhv_NormalDribble（继承自 rcsc::SoccerBehavior；从 CooperativeAction 提取
 *           目标点、首拍球速/转向力矩/冲刺力量与角度、各动作步数，以及可选的颈部与视角
 *           动作）。
 *关键设计点：行为由 agent 驱动，依据本地 WorldModel（wm，来自本机感知）执行；动作的
 *           全部参数来自动作链给出的协同动作，符合本队去中心化约束。
 */

/////////////////////////////////////////////////////////////////////

#ifndef BHV_NORMAL_DRIBBLE_H
#define BHV_NORMAL_DRIBBLE_H

#include "cooperative_action.h"

#include <rcsc/player/soccer_action.h>
#include <rcsc/geom/vector_2d.h>

/*!
  \class Bhv_NormalDribble
  \brief 普通带球行为：把"带球"协同动作落实为底层动作序列
*/
class Bhv_NormalDribble
    : public rcsc::SoccerBehavior {
private:
    rcsc::Vector2D M_target_point;
    //!< !< dribble advance target point
    //!< 中文：带球推进目标点

    double M_first_ball_speed;
    //!< !< ball speed after first kick
    //!< 中文：首拍球速
    double M_first_turn_moment;
    //!< !< first-turn moment (torque)
    //!< 中文：首拍转向力矩
    double M_first_dash_power;
    //!< !< first-dash power
    //!< 中文：首拍冲刺力量
    rcsc::AngleDeg M_first_dash_angle;
    //!< !< first-dash angle (relative to body)
    //!< 中文：首拍冲刺角度（相对身体）

    int M_total_step;
    //!< !< total number of steps
    //!< 中文：总步数
    int M_kick_step;
    //!< !< number of kick steps
    //!< 中文：踢球步数
    int M_turn_step;
    //!< !< number of turn steps
    //!< 中文：转向步数
    int M_dash_step;
    //!< !< Number of dash steps
    //!< 中文：冲刺步数

    rcsc::NeckAction::Ptr M_neck_action;
    //!< !< attached neck action (nullable)
    //!< 中文：附带颈部动作（可空）
    rcsc::ViewAction::Ptr M_view_action;
    //!< !< attached view action (nullable)
    //!< 中文：附带视角动作（可空）

public:

    Bhv_NormalDribble( const CooperativeAction & action,
                       rcsc::NeckAction::Ptr neck = rcsc::NeckAction::Ptr(),
                       rcsc::ViewAction::Ptr view = rcsc::ViewAction::Ptr() );

    /*!
      \brief do dribble
      \param agent agent pointer to the agent itself
      \return true with action, false if can't do dribble
     */
    bool execute( rcsc::PlayerAgent * agent );
};

#endif
