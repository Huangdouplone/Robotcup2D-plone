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
 * 文件：role_center_back.h
 * 作用：声明中后卫（CenterBack）战术角色类 RoleCenterBack。
 * 子系统：决策分层中的"角色层"（role_*.cpp/h），隶属于 Plone（基于 HELIOS agent2d）去中心化架构。
 * 关键类/函数：
 *   - RoleCenterBack : public SoccerRole —— 中后卫角色，每周期基于本地 WorldModel(wm) 决策。
 *   - NAME —— 角色注册名（"CenterBack"），与阵型文件中的角色名对应。
 *   - execute() —— 角色入口，按是否可踢球分发到 doKick / doMove。
 *   - create() / name() —— 工厂方法与名称访问（供 Strategy 注册与查找）。
 *   - doKick() / doMove() —— 持球出球与无球防守跑位两套行为。
 * 关键设计点：
 *   - 完全去中心化：仅通过 agent->world() 获取球/对手/队友信息，严禁全知全局单例。
 *   - 角色由 Strategy::createRole 按阵型文件角色名分发；本文件仅声明，实现见 role_center_back.cpp。
 *   - create() 返回 SoccerRole::Ptr 智能指针，统一生命周期管理。
 */

/////////////////////////////////////////////////////////////////////

#ifndef ROLE_CENTER_BACK_H
#define ROLE_CENTER_BACK_H

#include "soccer_role.h"

#include <rcsc/geom/vector_2d.h>

/*
 * 中后卫角色（CenterBack）：球队最后一道防线核心。
 * 负责禁区前沿拦截、护球、清球解围，以及根据战术角色做防守跑位与补位。
 */
class RoleCenterBack
    : public SoccerRole {
private:

public:

    // role name constant: 'CenterBack', for SoccerRole registration & Strategy lookup
    // 中文：角色名常量：值为 "CenterBack"，用于 SoccerRole 注册与 Strategy 查找
    static const std::string NAME;

    // Default constructor
    // 中文：默认构造函数
    RoleCenterBack()
      { }

    // Destructor
    // 中文：析构函数
    ~RoleCenterBack()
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

    // Factory method: construct RoleCenterBack instance and return as SoccerRole::Ptr
    // 中文：工厂方法：构造 RoleCenterBack 实例并以 SoccerRole::Ptr 智能指针返回
    static
    SoccerRole::Ptr create()
      {
          SoccerRole::Ptr ptr( new RoleCenterBack() );
          return ptr;
      }

private:

    // Ball-in-possession distribution: prefer chain action; protect ball if close opponent; else basic attack kick (clear/pass)
    // 中文：持球时出球决策：优先 chain action；近身对手则护球；否则基础进攻踢（清/传）
    void doKick( rcsc::PlayerAgent * agent );
    // Off-ball defensive movement: tackle/intercept, unified line positioning, role offset, Voronoi spacing and formation coverage
    // 中文：无球时防守跑位：抢断/拦截、统一防线定位、战术角色偏移、Voronoi 间距与阵型覆盖
    void doMove( rcsc::PlayerAgent * agent );

};

#endif
