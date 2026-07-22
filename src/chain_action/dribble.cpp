// -*-c++-*-

/*!
  \file dribble.cpp
  \brief dribble object Source File.
*/
// 中文：文件 dribble.cpp；盘带(dribble)动作对象的源文件。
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
 * 文件：dribble.cpp
 * 所属子系统：chain_action（动作链决策系统）/ rcsc 协作动作
 * 作用：实现 Dribble 协作动作对象，表示一个"带球(dribble)"合作行为。它是
 *       CooperativeAction 的具体子类，带球指持球者带着球一起移动到目标点。
 * 关键类：Dribble（继承自 CooperativeAction，构造函数中设定动作类型、持球者、
 *         目标点以及 kick/turn/dash 各子动作计数）
 * 关键设计点：
 *   - 动作总耗时 = kick 次数 + turn 次数 + dash 次数。
 *   - 目标球员设为自己（setTargetPlayerUnum = dribbler），首球速设为给定球速。
 */
// English: File: dribble.cpp. Subsystem: chain_action (action-chain decision system) / rcsc cooperative action. Implements the Dribble cooperative action object, representing a "dribble" cooperative behavior: the ball holder moves with the ball to the target point. Dribble is a concrete subclass of CooperativeAction. Key class: Dribble (inherits from CooperativeAction; its constructor sets the action type, the dribbler, the target point, and the kick/turn/dash sub-action counts). Design notes: - total duration = kick count + turn count + dash count. - the target player is set to self (setTargetPlayerUnum = dribbler) and the first ball speed is set to the given speed.
#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "dribble.h"

#include <rcsc/common/server_param.h>
#include <rcsc/math_util.h>

namespace rcsc {

/*-------------------------------------------------------------------*/
/*!
 * 构造函数：构造一个带球(dribble)协作动作。
 * 参数：
 *   dribbler      - 带球者（也是目标球员，自己带球）的号码
 *   target_point  - 带球要到达的目标点
 *   ball_speed    - 首次触球后的出球速度
 *   kick_count    - 踢球次数
 *   turn_count    - 转向次数
 *   dash_count    - 冲刺(dash)次数
 *   description   - 动作描述字符串
 * 说明：动作类型固定为 CooperativeAction::Dribble；总耗时(duration)为三者之和。
 */
// English: Constructor: constructs a "dribble" cooperative action. Parameters: dribbler - the dribbler's number (also the target player, dribbling by self); target_point - the target point to reach while dribbling; ball_speed - ball speed after the first touch; kick_count - number of kicks; turn_count - number of turns; dash_count - number of dashes; description - action description string. Note: the action type is fixed to CooperativeAction::Dribble; the total duration is the sum of the three counts.
Dribble::Dribble( const int dribbler,
                  const rcsc::Vector2D & target_point,
                  const double & ball_speed,
                  const int kick_count,
                  const int turn_count,
                  const int dash_count,
                  const char * description )
    : CooperativeAction( CooperativeAction::Dribble,
                         dribbler,
                         target_point,
                         kick_count + turn_count + dash_count,
                         description )
{
    setTargetPlayerUnum( dribbler );
    setFirstBallSpeed( ball_speed );
    setKickCount( kick_count );
    setTurnCount( turn_count );
    setDashCount( dash_count );
}

}
