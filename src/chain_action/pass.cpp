// -*-c++-*-

/*!
  \file pass.cpp
  \brief pass object Source File.
*/
// 中文：文件 pass.cpp；传球(pass)动作对象的源文件。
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
 * 文件：pass.cpp
 * 所属子系统：chain_action（动作链决策系统）/ rcsc 协作动作
 * 作用：实现 Pass 协作动作对象，表示一次"传球(pass)"。传球指把球从一名球员
 *       踢向另一名队友（或某个接球点），是组织进攻的核心动作之一。
 * 关键类：Pass（继承自 CooperativeAction，动作类型为 Pass）
 * 关键设计点：
 *   - 目标球员设接球者(receiver)，首球速设为给定球速。
 *   - 可标记该传球是否为最终动作(final_action)，例如致命一传。
 */
// English: File: pass.cpp. Subsystem: chain_action (action-chain decision system) / rcsc cooperative action. Implements the Pass cooperative action object, representing a "pass": kicking the ball from one player toward a teammate (or a receiving point), one of the core actions in organizing an attack. Key class: Pass (inherits from CooperativeAction, action type Pass). Design notes: - the target player is set to the receiver, and the first ball speed is set to the given speed. - the pass can be marked as a final action (final_action), e.g. a killer pass.
#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "pass.h"

#include <rcsc/common/server_param.h>
#include <rcsc/math_util.h>

namespace rcsc {

/*-------------------------------------------------------------------*/
/*!
 * 构造函数：构造一个传球(pass)协作动作。
 * 参数：
 *   passer        - 传球者号码
 *   receiver      - 接球者号码（目标球员）
 *   receive_point - 接球点（目标点）
 *   ball_speed    - 出球速度
 *   duration_step - 动作持续步数
 *   kick_count    - 踢球次数
 *   final_action  - 是否为最终动作（如致命传球）
 *   description   - 动作描述字符串
 * 说明：动作类型固定为 CooperativeAction::Pass。
 */
// English: Constructor: constructs a "pass" cooperative action. Parameters: passer - the passer's number; receiver - the receiver's number (target player); receive_point - the receiving point (target point); ball_speed - ball release speed; duration_step - number of steps the action lasts; kick_count - number of kicks; final_action - whether this is a final action (e.g. a killer pass); description - action description string. Note: the action type is fixed to CooperativeAction::Pass.
Pass::Pass( const int passer,
            const int receiver,
            const Vector2D & receive_point,
            const double & ball_speed,
            const int duration_step,
            const int kick_count,
            const bool final_action,
            const char * description )
    : CooperativeAction( CooperativeAction::Pass,
                         passer,
                         receive_point,
                         duration_step,
                         description )
{
    setTargetPlayerUnum( receiver );
    setFirstBallSpeed( ball_speed );
    setKickCount( kick_count );
    setFinalAction( final_action );
}

}
