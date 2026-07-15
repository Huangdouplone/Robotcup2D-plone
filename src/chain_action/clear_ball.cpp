// -*-c++-*-

/*!
  \file clear_ball.cpp
  \brief clar ball action object Source File.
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
 * 文件：clear_ball.cpp
 * 所属子系统：chain_action（动作链决策系统）/ rcsc 协作动作
 * 作用：实现 ClearBall 协作动作对象，表示一次"大脚解围(clear ball)"。把球用力
 *       踢向目标点以解除门前险情，通常是一个终结性(final)动作。
 * 关键类：ClearBall（继承自 CooperativeAction，动作类型为 Clear）
 * 关键设计点：
 *   - 目标球员设为自己（解围者本人）。
 *   - 通过 setFinalAction(true) 标记为最终动作，动作链到此结束。
 */

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "clear_ball.h"

namespace rcsc {

/*-------------------------------------------------------------------*/
/*!
 * 构造函数：构造一个大脚解围(clear ball)协作动作。
 * 参数：
 *   kicker        - 解围者（踢球者）号码
 *   target_point  - 解围目标点（通常踢向中前场空当）
 *   ball_speed    - 出球速度
 *   duration_step - 动作持续步数
 *   kick_count    - 踢球次数
 *   description   - 动作描述字符串
 * 说明：动作类型固定为 CooperativeAction::Clear，并标记为最终动作(final)。
 */
ClearBall::ClearBall( const int kicker,
                      const Vector2D & target_point,
                      const double & ball_speed,
                      const int duration_step,
                      const int kick_count,
                      const char * description )
    : CooperativeAction( CooperativeAction::Clear,
                         kicker,
                         target_point,
                         duration_step,
                         description )
{
    setTargetPlayerUnum( kicker );
    setFirstBallSpeed( ball_speed );
    setKickCount( kick_count );

    setFinalAction( true );
}

}
