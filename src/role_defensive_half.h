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
 * 文件：role_defensive_half.h
 * 作用：声明防守型中场/后腰（DefensiveHalf）战术角色类 RoleDefensiveHalf。
 * 子系统：决策分层中的"角色层"（role_*.cpp/h），隶属于 Plone（基于 HELIOS agent2d）去中心化架构。
 * 关键类/函数：
 *   - RoleDefensiveHalf : public SoccerRole —— 后腰角色，每周期基于本地 WorldModel(wm) 决策。
 *   - NAME —— 角色注册名（"DefensiveHalf"），与阵型文件中的角色名对应。
 *   - execute() —— 角色入口，按是否可踢球分发到 doKick / doMove。
 *   - create() / name() —— 工厂方法与名称访问（供 Strategy 注册与查找）。
 *   - doKick() / doMove() —— 持球出球与无球中场屏障跑位两套行为。
 * 关键设计点：
 *   - 完全去中心化：仅通过 agent->world() 获取球/对手/队友信息，严禁全知全局单例。
 *   - 角色由 Strategy::createRole 按阵型文件角色名分发；本文件仅声明，实现见 role_defensive_half.cpp。
 *   - 后腰作为"中场屏障"，使用与后卫同一套防线公式但前移 5m，并负责定向解围。
 */

/////////////////////////////////////////////////////////////////////

#ifndef ROLE_DEFENSIVE_HALF_H
#define ROLE_DEFENSIVE_HALF_H

#include "soccer_role.h"

/*
 * 防守型中场/后腰角色（DefensiveHalf）：球队中场屏障，第一道拦截线。
 * 负责保护防线身前、抢断拦截、护球与定向解围。
 */
class RoleDefensiveHalf
    : public SoccerRole {
private:

public:

    // role name constant: 'DefensiveHalf', for SoccerRole registration & Strategy lookup
    // 中文：角色名常量：值为 "DefensiveHalf"，用于 SoccerRole 注册与 Strategy 查找
    static const std::string NAME;

    // Default constructor
    // 中文：默认构造函数
    RoleDefensiveHalf()
      { }

    // Destructor
    // 中文：析构函数
    ~RoleDefensiveHalf()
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

    // Factory method: construct RoleDefensiveHalf instance and return as SoccerRole::Ptr
    // 中文：工厂方法：构造 RoleDefensiveHalf 实例并以 SoccerRole::Ptr 智能指针返回
    static
    SoccerRole::Ptr create()
      {
          SoccerRole::Ptr ptr( new RoleDefensiveHalf() );
          return ptr;
      }

private:

    // Ball-in-possession distribution: prefer chain action; protect ball if close; basic attack kick; directional long clear if deep in our half
    // 中文：持球时出球决策：优先 chain action；近身护球；基础进攻踢；我方半场深处则定向大脚解围
    void doKick( rcsc::PlayerAgent * agent );
    // Off-ball midfield shield movement: tackle/intercept, unified line push, role offset, Voronoi spacing and formation coverage
    // 中文：无球时中场屏障跑位：抢断/拦截、统一防线前移、战术角色偏移、Voronoi 间距与阵型覆盖
    void doMove( rcsc::PlayerAgent * agent );

};


#endif
