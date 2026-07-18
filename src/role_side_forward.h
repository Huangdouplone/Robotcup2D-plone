// -*-c++-*-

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
 * 文件：role_side_forward.h
 * 作用：声明边锋（SideForward）战术角色类 RoleSideForward。
 * 子系统：决策分层中的"角色层"（role_*.cpp/h），隶属于 Plone（基于 HELIOS agent2d）去中心化架构。
 * 关键类/函数：
 *   - RoleSideForward : public SoccerRole —— 边锋角色，每周期基于本地 WorldModel(wm) 决策。
 *   - NAME —— 角色注册名（"SideForward"），与阵型文件中的角色名对应（通常 unum 9 左、11 右）。
 *   - execute() —— 角色入口，按是否可踢球分发到 doKick / doMove。
 *   - create() / name() —— 工厂方法与名称访问（供 Strategy 注册与查找）。
 *   - doKick() / doMove() —— 持球射门/传中/内切与无球边路进攻跑位两套行为。
 * 关键设计点：
 *   - 完全去中心化：仅通过 agent->world() 获取球/对手/队友信息，严禁全知全局单例。
 *   - 角色由 Strategy::createRole 按阵型文件角色名分发；本文件仅声明，实现见 role_side_forward.cpp。
 *   - 边锋强调内切、套边(OVERLAP)、终结(FINISH)与反击套边冲刺。
 */

/////////////////////////////////////////////////////////////////////

#ifndef ROLE_SIDE_FORWARD_H
#define ROLE_SIDE_FORWARD_H

#include "soccer_role.h"

/*
 * 边锋角色（SideForward）：球队边路进攻利器（通常 unum 9 左边、11 右边）。
 * 负责内切射门、传中、套边插上与反击冲刺。
 */
class RoleSideForward
    : public SoccerRole {
private:

public:

    // Role name constant: "SideForward", used for SoccerRole registration and Strategy lookup
    // 中文：角色名常量：值为 "SideForward"，用于 SoccerRole 注册与 Strategy 查找
    static const std::string NAME;

    // Default constructor
    // 中文：默认构造函数
    RoleSideForward()
      { }

    // Destructor
    // 中文：析构函数
    ~RoleSideForward()
      { }

    // Per-cycle role entry: check if kickable, dispatch to doKick / doMove
    // 中文：角色每周期入口：判断自己是否可踢球，分发到 doKick / doMove
    virtual
    bool execute( rcsc::PlayerAgent * agent );

    // Return role name (const ref of NAME) for registry and logging
    // 中文：返回角色名（NAME 的常量引用），供注册表与日志使用
    static
    const
    std::string & name()
      {
          return NAME;
      }

    // Factory method: construct RoleSideForward instance and return as SoccerRole::Ptr
    // 中文：工厂方法：构造 RoleSideForward 实例并以 SoccerRole::Ptr 智能指针返回
    static
    SoccerRole::Ptr create()
      {
          SoccerRole::Ptr ptr( new RoleSideForward() );
          return ptr;
      }
private:

    // Ball-in-possession distribution: prefer chain action (shoot/cross/pass/dribble unified), else basic attacking kick
    // 中文：持球时出球决策：优先 chain action（射门/传中/传球/盘带统一规划），否则基础进攻踢
    void doKick( rcsc::PlayerAgent * agent );
    // Off-ball flank attacking movement: cut inside, dynamic positioning, OVERLAP/FINISH/SUPPORT/BALL_CHASER/PRESSER offsets, counter overlap
    // 中文：无球时边路进攻跑位：内切、动态站位、OVERLAP/FINISH/SUPPORT/BALL_CHASER/PRESSER 偏移、反击套边
    void doMove( rcsc::PlayerAgent * agent );
};


#endif
