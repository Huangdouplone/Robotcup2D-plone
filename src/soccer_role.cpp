// -*-c++-*-

/*!
  \file soccer_role.cpp
  \brief abstract player role class Header File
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

// ============================================================
//  中文说明：SoccerRole 的「角色工厂」实现
//  【creators()】返回全局唯一的工厂注册表单例（名字→工厂函数）。
//  【create(name)】按角色名查注册表，调对应工厂函数实例化子类
//        （如 "CenterBack" → RoleCenterBack::create()）。
//        Strategy::createRole() 最终就调它来分发角色。
//  【acceptExecution(wm)】决定「用本角色自己的 execute()」还是
//        「退回 HELIOS 默认行为」（死球/定位球/开球等场景）。
//  【下方被注释的旧代码】是早期「手写 if-else 按名字手动分发」
//        的写法，现已被上面的注册表机制取代，仅留作历史参考。
// ============================================================

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "soccer_role.h"

// 旧式手动分发：早期按角色名 if-else 硬编码创建（已被注册表取代，仅参考）
// #include "role_sample.h"
// #include "role_savior.h"
// #include "role_goalie.h"
// #include "role_center_back.h"
// #include "role_center_forward.h"
// #include "role_defensive_half.h"
// #include "role_offensive_half.h"
// #include "role_side_back.h"
// #include "role_side_forward.h"
// #include "role_sweeper.h"

#include <rcsc/player/world_model.h>
#include <rcsc/game_mode.h>

/*-------------------------------------------------------------------*/
/*!

*/
SoccerRole::Creators &
SoccerRole::creators()
{
    static Creators s_instance;   // 工厂注册表的全局单例
    return s_instance;
}

/*-------------------------------------------------------------------*/
/*!

*/
SoccerRole::Ptr
SoccerRole::create( const std::string & name )
{
    SoccerRole::Ptr ptr( static_cast< SoccerRole * >( 0 ) );  // 先置空指针（未注册则保持空）

    Creator creator;   // 待查的工厂函数
    if ( SoccerRole::creators().getCreator( creator, name ) )  // 按名字从注册表查工厂函数
    {
        ptr = creator();   // 查到则调用工厂函数创建子类实例
    }
    // 以下为旧式手动分发（已被上面注册表机制取代，仅留作参考）
    // else if ( RoleGoalie::NAME == name ) ptr = RoleGoalie::create();
    // else if ( RoleSavior::NAME == name ) ptr = RoleSavior::create();
    // else if ( RoleCenterBack::NAME == name ) ptr = RoleCenterBack::create();
    // else if ( RoleCenterForward::NAME == name ) ptr = RoleCenterForward::create();
    // else if ( RoleDefensiveHalf::NAME == name ) ptr = RoleDefensiveHalf::create();
    // else if ( RoleOffensiveHalf::NAME == name ) ptr = RoleOffensiveHalf::create();
    // else if ( RoleSideBack::NAME == name ) ptr = RoleSideBack::create();
    // else if ( RoleSideForward::NAME == name ) ptr = RoleSideForward::create();
    // else if ( RoleSweeper::NAME == name ) ptr = RoleSideSweeper::create();

    return ptr;
}


/*-------------------------------------------------------------------*/
/*!

*/
bool
SoccerRole::acceptExecution( const rcsc::WorldModel & wm )
{
    if ( wm.gameMode().type() == rcsc::GameMode::PlayOn )  // 仅「进行中」用本角色 execute()
    {
        return true;
    }

    return false;   // 其余（死球/定位球/开球等）退回 HELIOS 默认行为
}
