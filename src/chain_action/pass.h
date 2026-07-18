// -*-c++-*-

/*!
  \file pass.h
  \brief 传球动作（Pass）协同对象头文件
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
 *本文件作用：定义具体的"传球"协同动作类 Pass，继承自 CooperativeAction，描述一次
 *           把球传给某接球者的请求（动作链中 Pass 类别节点）。
 *所属子系统：chain_action 动作链决策系统。
 *关键类：rcsc::Pass——构造函数参数：passer 传球者号码、receiver 接球者号码、
 *           receive_point 接球点、ball_speed 首拍球速、duration_step 动作持续步数、
 *           kick_count 踢球次数、final_action 是否为动作链终局动作、description 调试描述。
 *关键设计点：传球发起者/接球者号码、接球点、球速等全部以字段保存，数据来源于本地
 *           WorldModel 感知（去中心化，严禁使用全局球/世界模型单例）。
 */

/////////////////////////////////////////////////////////////////////

#ifndef PASS_H
#define PASS_H

#include "cooperative_action.h"

namespace rcsc {

// ! concrete Pass cooperative action class: describes a pass request
// 中文：! 具体的"传球"协同动作类（Pass 类别），描述一次传球请求
class Pass
    : public CooperativeAction {
private:

public:

    // ! construct a pass action
    // 中文：! 构造一次传球动作
    // ! \param passer passer (initiator) number
    // 中文：! \param passer 传球者（发起者）号码
    // ! \param receiver receiver number
    // 中文：! \param receiver 接球者号码
    // ! \param receive_point receive point (target point)
    // 中文：! \param receive_point 接球点（目标点）
    // ! \param ball_speed initial ball speed
    // 中文：! \param ball_speed 首拍球速
    // ! \param duration_step action duration in steps
    // 中文：! \param duration_step 动作持续步数
    // ! \param kick_count number of kicks
    // 中文：! \param kick_count 踢球次数
    // ! \param final_action whether this is the last step of the action chain
    // 中文：! \param final_action 是否为动作链的最后一步
    // ! \param description debug description string
    // 中文：! \param description 调试用描述字符串
    Pass( const int passer,
          const int receiver,
          const Vector2D & receive_point,
          const double & ball_speed,
          const int duration_step,
          const int kick_count,
          const bool final_action,
          const char * description );

};

}

#endif
