// -*-c++-*-

/*!
  \file bhv_strict_check_shoot.h
  \brief 使用 ShootGenerator 的严格校验射门行为.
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
 *本文件作用：定义 Bhv_StrictCheckShoot 行为，使用 ShootGenerator 生成多条射门候选，经
 *           严格拦截校验后挑选最优射门并执行（含射门前转头确认射门点）。
 *所属子系统：chain_action 动作链决策系统 → 角色(role)层调用的具体行为。
 *关键类：Bhv_StrictCheckShoot——继承自 rcsc::SoccerBehavior；execute(agent) 执行射门行为。
 *关键设计点：
 *  - 行为完全依赖本机 WorldModel（wm，来自本地感知），严禁 Ball::i()/WorldModel::i() 等
 *    全局单例；射门候选来源于本地 ShootGenerator 单例（本队允许的单例之一）。
 *  - 先以 ShootGenerator 计算并取最优射门，doTurnNeckToShootPoint 在踢球前转头确认射门点
 *    以避免误判。
 */

/////////////////////////////////////////////////////////////////////

#ifndef BHV_STRICT_CHECK_SHOOT_H
#define BHV_STRICT_CHECK_SHOOT_H

#include <rcsc/player/soccer_action.h>
#include <rcsc/geom/vector_2d.h>

/*!
  \class Bhv_StrictCheckShoot
  \brief 严格校验射门行为：用 ShootGenerator 选最优射门并执行
 */
class Bhv_StrictCheckShoot
    : public rcsc::SoccerBehavior {
private:

public:
    /*!
      \brief 可被全局访问的构造函数.
     */
    Bhv_StrictCheckShoot()
      { }

    /*!
      \brief 执行射门行为
      \param agent 指向智能体自身的指针
      \return 若执行了动作则返回 true
     */
    bool execute( rcsc::PlayerAgent * agent );

private:

    // ! Turn head toward the shoot point before kicking, to confirm shoot direction and any blocking
    // 中文：! 踢球前转头朝向射门点，确认射门方向与是否有封堵
    bool doTurnNeckToShootPoint( rcsc::PlayerAgent * agent,
                                 const rcsc::Vector2D & shoot_point );
};

#endif
