// -*-c++-*-

/*!
  \file hold_ball.cpp
  \brief hold ball object Source File.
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
