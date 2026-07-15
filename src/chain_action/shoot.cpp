// -*-c++-*-

/*!
  \file shoot.cpp
  \brief shoot object Source File.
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

// 文件说明（中文注释，仅用于帮助阅读，未改动任何代码逻辑）
// 文件名：shoot.cpp
// 所属子系统：chain_action（动作链决策系统）—— 协作动作（CooperativeAction）子类
// 功能概述：
//   实现 Shoot 协作动作，表示"射门"这一最终进攻动作。Shoot 继承自
//   CooperativeAction，用于描述由某名射手(shooter)朝目标点(target_point)
//   以指定球速(ball_speed)完成一次射门。
// 关键设计点：
//   - Shoot 总是被标记为最终动作（setFinalAction(true)），表示动作链到此结束；
//   - 目标球员设为自己（setTargetPlayerUnum(shooter)），即射门由射手本人执行；
//   - 动作耗时 duration_step 个周期，kick_count 次踢球，无转身/冲刺。
// 注意：本文件数据来自构造参数，不依赖世界模型；真正的射门可行性评估在
//       bhv_strict_check_shoot / shoot_generator 等处完成。

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "shoot.h"

namespace rcsc {

/*-------------------------------------------------------------------*/
/*!
  \brief Shoot 构造函数（中文注释）
  构造一个射门协作动作：将目标球员设为自己、记录首球速与踢球次数、
  并标记为最终动作（finalAction=true，表示动作链在此结束）。
 */
Shoot::Shoot( const int shooter,
              const Vector2D & target_point,
              const double & ball_speed,
              const int duration_step,
              const int kick_count,
              const char * description )
    : CooperativeAction( CooperativeAction::Shoot,
                         shooter,
                         target_point,
                         duration_step,
                         description )
{
    setTargetPlayerUnum( shooter );
    setFirstBallSpeed( ball_speed );
    setKickCount( kick_count );
    setTurnCount( 0 );
    setDashCount( 0 );
    setFinalAction( true );
}

}
