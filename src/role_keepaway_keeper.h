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
 * 文件：role_keepaway_keeper.h
 * 作用：声明 keepaway（抢圈/控球训练）模式下"持球方"角色类 RoleKeepawayKeeper。
 * 子系统：决策分层中的"角色层"（role_*.cpp/h），隶属于 Plone（基于 HELIOS agent2d）去中心化架构。
 * 关键类/函数：
 *   - RoleKeepawayKeeper : public SoccerRole —— 控球保持者角色，每周期基于本地 WorldModel(wm) 决策。
 *   - NAME —— 角色注册名（"KeepawayKeeper"），与阵型文件中的角色名对应。
 *   - execute() —— 角色入口，按是否可踢球分发到 doKick / doMove。
 *   - create() / name() —— 工厂方法与名称访问（供 Strategy 注册与查找）。
 *   - doKick() / doMove() —— 持球控球出球与无球牵制跑位两套行为。
 * 关键设计点：
 *   - 完全去中心化：仅通过 agent->world() 获取球/对手信息，严禁全知全局单例。
 *   - keepaway 是保持控球的训练场景：Keeper 一方尽量长时间持球不被抢断。
 *   - 角色由 Strategy::createRole 按阵型文件角色名分发；本文件仅声明，实现见 role_keepaway_keeper.cpp。
 */

/////////////////////////////////////////////////////////////////////

#ifndef ROLE_KEEPAWAY_KEEPER_H
#define ROLE_KEEPAWAY_KEEPER_H

#include "soccer_role.h"

/*
 * keepaway 控球方角色（KeepawayKeeper）：训练场景中尽量保持球权的一方。
 * 目标是通过合理的出球与跑位，让对手（Taker）难以抢断。
 */
class RoleKeepawayKeeper
    : public SoccerRole {
private:

public:

    // role name constant: 'KeepawayKeeper', for SoccerRole registration & Strategy lookup
    // 中文：角色名常量：值为 "KeepawayKeeper"，用于 SoccerRole 注册与 Strategy 查找
    static const std::string NAME;

    // Default constructor
    // 中文：默认构造函数
    RoleKeepawayKeeper()
      { }

    // Destructor
    // 中文：析构函数
    ~RoleKeepawayKeeper()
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

    // Factory method: construct RoleKeepawayKeeper instance and return as SoccerRole::Ptr
    // 中文：工厂方法：构造 RoleKeepawayKeeper 实例并以 SoccerRole::Ptr 智能指针返回
    static
    SoccerRole::Ptr create()
      {
          SoccerRole::Ptr ptr( new RoleKeepawayKeeper() );
          return ptr;
      }

private:

    // Ball-in-possession distribution: prefer pass to safest teammate, keep possession from being tackled
    // 中文：持球时控球出球决策：优先传向最安全的队友，保持球权不被抢断
    void doKick( rcsc::PlayerAgent * agent );
    // Off-ball decoy movement: open gaps, support teammates, maintain possession
    // 中文：无球时牵制跑位：拉开空当、接应队友，维持控球局面
    void doMove( rcsc::PlayerAgent * agent );
};


#endif
