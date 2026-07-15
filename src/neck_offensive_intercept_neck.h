// -*-c++-*-

/*!
  \file neck_offensive_intercept_neck.h
  \brief 进攻型截球场景下的转头（视线）行为 头文件
*/

/*
 *Copyright:

 Copyright (C) Hidehisa AKIYAMA

 This code is free software; you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation; either version 3, or (at your option)
 any later version.

 This code is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.

 You should have received a copy of the GNU General Public License
 along with this code; see the file COPYING.  If not, write to
 the Free Software Foundation, 675 Mass Ave, Cambridge, MA 02139, USA.

 *EndCopyright:
 */

/*
 * 文件：neck_offensive_intercept_neck.h
 * 作用：声明“进攻型截球”场景下的转头/视线行为类 Neck_OffensiveInterceptNeck。
 * 所属子系统：neck_*（视线/转头行为）。
 * 关键类/函数：Neck_OffensiveInterceptNeck（继承 rcsc::NeckAction），提供
 *   execute()、clone()、doTurnNeckToShootPoint()。详见对应 .cpp。
 * 关键设计点：所有信息来自本地 WorldModel（agent->world()）与本地 effector 预测；
 *   射门候选取自 ShootGenerator 单例。
 */

/////////////////////////////////////////////////////////////////////

#ifndef NECK_OFFENSIVE_INTERCEPT_NECK_H
#define NECK_OFFENSIVE_INTERCEPT_NECK_H

#include <rcsc/player/soccer_action.h>

namespace rcsc {
class PlayerAgent;
class ViewAction;
}

/*!
  \class Neck_OffensiveInterceptNeck
  \brief 进攻型截球场景下的转头（视线）行为类
*/
class Neck_OffensiveInterceptNeck
    : public rcsc::NeckAction {
public:
    /*!
      \brief 默认构造函数。
     */
    Neck_OffensiveInterceptNeck()
      { }

    /*!
      \brief 进攻型截球场景下的视线决策。
      \param agent 指向球员 Agent 自身的指针。
      \return 成功执行返回 true，否则返回 false。
     */
    bool execute( rcsc::PlayerAgent * agent );

    /*!
      \brief 创建本对象的副本。
      \return 本对象的拷贝指针。
    */
    rcsc::NeckAction * clone() const
      {
          return new Neck_OffensiveInterceptNeck();
      }

private:

    /*!
      \brief 若存在射门机会，则把视线对准最优射门点。
      \param agent 指向球员 Agent 自身的指针。
     */
    bool doTurnNeckToShootPoint( rcsc::PlayerAgent * agent );
};

#endif
