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
 * 文件：role_goalie.h
 * 作用：声明门将（Goalie）战术角色类 RoleGoalie。
 * 子系统：决策分层中的"角色层"（role_*.cpp/h），隶属于 Plone（基于 HELIOS agent2d）去中心化架构。
 * 关键类/函数：
 *   - RoleGoalie : public SoccerRole —— 门将角色，每周期基于本地 WorldModel(wm) 决策。
 *   - NAME —— 角色注册名（"Goalie"），与阵型文件中的角色名对应。
 *   - execute() —— 角色入口：可接球则接，可踢则 doKick，否则 doMove。
 *   - create() / name() —— 工厂方法与名称访问（供 Strategy 注册与查找）。
 *   - doKick() / doMove() —— 门将出球（短传/长传/解围）与多状态移动（出击/追球/站位）。
 * 关键设计点：
 *   - 完全去中心化：仅通过 agent->world() 获取球/对手信息，严禁全知全局单例。
 *   - 引入"门将高反应机制"（GKReflex），冲刺力度绕过常规体力策略，随威胁动态提升。
 *   - 多状态移动：出击拦截 / 追球 / 动态站位（小禁区常态、防守态扩大到大禁区），并钳制在场地内避免追出。
 */

/////////////////////////////////////////////////////////////////////

#ifndef AGENT2D_ROLE_GOALIE_H
#define AGENT2D_ROLE_GOALIE_H

#include <rcsc/game_time.h>

#include "soccer_role.h"

/*
 * 门将角色（Goalie）：最后一道防线，负责接球/出击/站位与出球组织。
 * 具有独立的高反应机制，根据球与对手威胁动态调整站位范围与冲刺力度。
 */
class RoleGoalie
    : public SoccerRole {
private:

public:

    // role name constant: 'Goalie', for SoccerRole registration & Strategy lookup
    // 中文：角色名常量：值为 "Goalie"，用于 SoccerRole 注册与 Strategy 查找
    static const std::string NAME;

    // Default constructor
    // 中文：默认构造函数
    RoleGoalie()
      { }

    // Destructor (keeps debug cerr output, commented off by default)
    // 中文：析构函数（保留调试用的 cerr 输出，默认注释关闭）
    ~RoleGoalie()
      {
          //std::cerr << "delete RoleGoalie" << std::endl;
      }

    // Per-cycle role entry: receive if possible, doKick if kickable, else doMove
    // 中文：角色每周期入口：可接球则接，可踢球则 doKick，否则 doMove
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

    // Factory method: construct RoleGoalie instance and return as SoccerRole::Ptr
    // 中文：工厂方法：构造 RoleGoalie 实例并以 SoccerRole::Ptr 智能指针返回
    static
    SoccerRole::Ptr create()
      {
          SoccerRole::Ptr ptr( new RoleGoalie() );
          return ptr;
      }

private:
    // Ball-in-possession distribution: prefer safe short pass to defenders; long forward pass if trailing; else clear
    // 中文：持球时出球决策：优先安全短传给后卫；落后时尝试前场长传；否则清球解围
    void doKick( rcsc::PlayerAgent * agent );
    // Off-ball multi-state movement: intercept / chase ball / dynamic positioning (high-reactivity mechanism sets dash effort)
    // 中文：无球时多状态移动：出击拦截 / 追球 / 动态站位（高反应机制决定冲刺力度）
    void doMove( rcsc::PlayerAgent * agent );
};


#endif
