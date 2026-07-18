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
 * 文件：role_offensive_half.h
 * 作用：声明进攻型中场/前腰（OffensiveHalf）战术角色类 RoleOffensiveHalf。
 * 子系统：决策分层中的"角色层"（role_*.cpp/h），隶属于 Plone（基于 HELIOS agent2d）去中心化架构。
 * 关键类/函数：
 *   - RoleOffensiveHalf : public SoccerRole —— 前腰/组织核心角色，每周期基于本地 WorldModel(wm) 决策。
 *   - NAME —— 角色注册名（"OffensiveHalf"），与阵型文件中的角色名对应。
 *   - execute() —— 角色入口，按是否可踢球分发到 doKick / doMove。
 *   - create() / name() —— 工厂方法与名称访问（供 Strategy 注册与查找）。
 *   - doKick() / doMove() —— 持球组织出球与无球 box-to-box 跑位两套行为。
 * 关键设计点：
 *   - 完全去中心化：仅通过 agent->world() 获取球/对手/队友信息，严禁全知全局单例。
 *   - 角色由 Strategy::createRole 按阵型文件角色名分发；本文件仅声明，实现见 role_offensive_half.cpp。
 *   - 前腰是中前场串联核心：负责进攻组织（playmaker）、前插(RUNNER)、套边(OVERLAP)与回撤补位(COVER)。
 */

/////////////////////////////////////////////////////////////////////

#ifndef ROLE_OFFENSIVE_HALF_H
#define ROLE_OFFENSIVE_HALF_H

#include "soccer_role.h"

/*
 * 进攻型中场/前腰角色（OffensiveHalf）：球队中前场组织核心（playmaker）。
 * 负责进攻组织、前插、套边与回撤补位，覆盖 box-to-box 跑动。
 */
class RoleOffensiveHalf
    : public SoccerRole {
private:

public:

    // role name constant: 'OffensiveHalf', for SoccerRole registration & Strategy lookup
    // 中文：角色名常量：值为 "OffensiveHalf"，用于 SoccerRole 注册与 Strategy 查找
    static const std::string NAME;

    // Default constructor
    // 中文：默认构造函数
    RoleOffensiveHalf()
      { }

    // Destructor
    // 中文：析构函数
    ~RoleOffensiveHalf()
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

    // Factory method: construct RoleOffensiveHalf instance and return as SoccerRole::Ptr
    // 中文：工厂方法：构造 RoleOffensiveHalf 实例并以 SoccerRole::Ptr 智能指针返回
    static
    SoccerRole::Ptr create()
      {
          SoccerRole::Ptr ptr( new RoleOffensiveHalf() );
          return ptr;
      }

private:

    // Ball-in-possession distribution: prefer chain action (shoot/through-ball/dribble unified), else basic attack kick
    // 中文：持球时组织出球决策：优先 chain action（射门/直塞/盘带统一规划），否则基础进攻踢
    void doKick( rcsc::PlayerAgent * agent );
    // Off-ball box-to-box movement: dynamic positioning, RUNNER/OVERLAP/COVER roles, support and normal movement
    // 中文：无球时 box-to-box 跑位：动态站位、RUNNER/OVERLAP/COVER 战术角色、支援跑位与正常跑位
    void doMove( rcsc::PlayerAgent * agent );
};

#endif
