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
 * 文件：role_side_back.h
 * 作用：声明边后卫（SideBack）战术角色类 RoleSideBack。
 * 子系统：决策分层中的"角色层"（role_*.cpp/h），隶属于 Plone（基于 HELIOS agent2d）去中心化架构。
 * 关键类/函数：
 *   - RoleSideBack : public SoccerRole —— 边后卫角色，每周期基于本地 WorldModel(wm) 决策。
 *   - NAME —— 角色注册名（"SideBack"），与阵型文件中的角色名对应（通常 unum 4 左、5 右）。
 *   - execute() —— 角色入口，按是否可踢球分发到 doKick / doMove。
 *   - create() / name() —— 工厂方法与名称访问（供 Strategy 注册与查找）。
 *   - doKick() / doMove() —— 持球出球与无球边路防守跑位两套行为。
 * 关键设计点：
 *   - 完全去中心化：仅通过 agent->world() 获取球/对手/队友信息，严禁全知全局单例。
 *   - 角色由 Strategy::createRole 按阵型文件角色名分发；本文件仅声明，实现见 role_side_back.cpp。
 *   - 边后卫与中后卫共用同一防线公式，另含弱侧内收、边路逼抢、套边(OVERLAP)与盯人(MARK)。
 */

/////////////////////////////////////////////////////////////////////

#ifndef ROLE_SIDE_BACK_H
#define ROLE_SIDE_BACK_H

#include "soccer_role.h"

/*
 * 边后卫角色（SideBack）：球队边路防守核心（通常 unum 4 左边、5 右边）。
 * 负责边路拦截、盯人、护球出球，以及进攻时的套边插上。
 */
class RoleSideBack
    : public SoccerRole {
private:

public:

    // Role name constant: "SideBack", used for SoccerRole registration and Strategy lookup
    // 中文：角色名常量：值为 "SideBack"，用于 SoccerRole 注册与 Strategy 查找
    static const std::string NAME;

    // Default constructor
    // 中文：默认构造函数
    RoleSideBack()
      { }

    // Destructor
    // 中文：析构函数
    ~RoleSideBack()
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

    // Factory method: construct RoleSideBack instance and return as SoccerRole::Ptr
    // 中文：工厂方法：构造 RoleSideBack 实例并以 SoccerRole::Ptr 智能指针返回
    static
    SoccerRole::Ptr create()
      {
          SoccerRole::Ptr ptr( new RoleSideBack() );
          return ptr;
      }
private:

    // Ball-in-possession distribution: prefer chain action; protect ball if close opponent; else basic attack kick (clear/pass)
    // 中文：持球时出球决策：优先 chain action；近身对手则护球；否则基础进攻踢（清/传）
    void doKick( rcsc::PlayerAgent * agent );
    // Off-ball flank defensive movement: tackle/intercept, unified line, PRESSER/COVER/MARK/OVERLAP/BALL_CHASER offsets, support
    // 中文：无球时边路防守跑位：抢断/拦截、统一防线、PRESSER/COVER/MARK/OVERLAP/BALL_CHASER 偏移、支援
    void doMove( rcsc::PlayerAgent * agent );

};


#endif
