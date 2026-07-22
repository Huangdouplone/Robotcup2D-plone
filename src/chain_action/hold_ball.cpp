// -*-c++-*-

/*!
  \file hold_ball.cpp
  \brief hold ball object Source File.
*/
// 中文：文件 hold_ball.cpp；护球/控球(hold ball)动作对象的源文件。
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
 * 文件：hold_ball.cpp
 * 所属子系统：chain_action（动作链决策系统）/ rcsc 协作动作
 * 作用：实现 HoldBall 协作动作对象，表示"护球/控球(hold ball)"。持球者原地
 *       护住球、用身体挡住逼抢者，等待更好的传球或突破时机，是一种拖延/控制
 *       型动作。
 * 关键类：HoldBall（继承自 CooperativeAction，动作类型为 Hold）
 * 关键设计点：
 *   - 首球速设为 0（不主动踢球，仅护球），目标球员设为自己。
 *   - 固定 kick=1、turn=0、dash=0，表示仅做一次控球动作而非移动。
 */
// English: File: hold_ball.cpp. Subsystem: chain_action (action-chain decision system) / rcsc cooperative action. Implements the HoldBall cooperative action object, representing "hold ball": the ball holder shields the ball in place, using the body to block the presser, waiting for a better pass or breakthrough opportunity; it is a stalling/control type of action. Key class: HoldBall (inherits from CooperativeAction, action type Hold). Design notes: - first ball speed is set to 0 (does not actively kick, only holds), and the target player is set to self. - fixed kick=1, turn=0, dash=0, meaning only one ball-control action is performed rather than moving.
#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "hold_ball.h"

namespace rcsc {

/*-------------------------------------------------------------------*/
/*!
 * 构造函数：构造一个护球/控球(hold ball)协作动作。
 * 参数：
 *   player        - 控球者号码
 *   target_point  - 控球停留的目标点
 *   duration_step - 动作持续步数
 *   description   - 动作描述字符串
 * 说明：动作类型固定为 CooperativeAction::Hold；首球速为 0，仅做控球不移动。
 */
// English: Constructor: constructs a "hold ball" cooperative action. Parameters: player - the ball holder's number; target_point - the target point where the ball is held; duration_step - number of steps the action lasts; description - action description string. Note: the action type is fixed to CooperativeAction::Hold; the first ball speed is 0, performing only ball control without moving.
HoldBall::HoldBall( const int player,
                    const Vector2D & target_point,
                    const int duration_step,
                    const char * description )
    : CooperativeAction( CooperativeAction::Hold,
                         player,
                         target_point,
                         duration_step,
                         description )
{
    setTargetPlayerUnum( player );
    setFirstBallSpeed( 0.0 );
    setKickCount( 1 );
    setTurnCount( 0 );
    setDashCount( 0 );
}

}
