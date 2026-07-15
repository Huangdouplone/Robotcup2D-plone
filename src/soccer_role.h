// -*-c++-*-

/*!
  \file soccer_role.h
  \brief 抽象球员角色类头文件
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
//  中文说明：本文件定义「球员角色」抽象基类 SoccerRole
//  【角色是什么】每个上场球员都持有一个 SoccerRole 子类实例
//        （如 RoleCenterBack / RoleGoalie…），由 Strategy::createRole()
//         按阵型文件里的角色名分发创建。
//  【本类职责】
//      - execute(agent)：纯虚函数 = 该角色的「每周期决策入口」
//        （无球跑位 / 有球行为都在这里实现），子类必须重写。
//      - acceptExecution(wm)：决定「是否用本角色自己的 execute()」，
//        还是退回 HELIOS 默认行为（如死球/定位球时用默认）。
//      - creators() / create(name)：角色工厂（按名字字符串实例化子类）。
//  【阅读顺序建议】先读本基类，再读具体 role_*.cpp，
//        否则看不懂 7 个角色文件里的 execute() 在干什么。
// ============================================================

/////////////////////////////////////////////////////////////////////

#ifndef SOCCER_ROLE_H
#define SOCCER_ROLE_H

#include <rcsc/factory.h>
#include <boost/shared_ptr.hpp>
#include <string>

namespace rcsc {
class PlayerAgent;
class WorldModel;
}

/*!
  \brief 球员角色抽象基类（所有具体角色的父类）
  \note 中文：本类只定义接口与工厂，不含任何具体跑位逻辑。
*/
class SoccerRole {
public:

    typedef boost::shared_ptr< SoccerRole > Ptr;          // 智能指针：角色实例的共享所有权
    typedef Ptr (*Creator)();                           // 工厂函数指针：无参、返回 Ptr
    typedef rcss::Factory< Creator, std::string > Creators; // 名字→工厂函数的注册表

    static
    Creators & creators();   // 取全局唯一的「角色工厂注册表」单例

    static
    Ptr create( const std::string & name );  // 按角色名创建子类实例（空指针=未注册）

private:
    // 禁止拷贝构造 / 拷贝赋值（角色保持单实例语义）
    SoccerRole( const SoccerRole & );
    SoccerRole & operator=( const SoccerRole & );
protected:

    SoccerRole()      // 受保护空构造：仅子类可调用，外部不能 new
      { }

public:
    //! destructor
    virtual
    ~SoccerRole()
      {
          //std::cerr << "delete SoccerRole" << std::endl;
      }

    //! decide action
    virtual
    bool execute( rcsc::PlayerAgent * agent ) = 0;  // 【核心】角色每周期决策入口（纯虚，子类必须重写）


    /*!
      \brief 决定是否使用角色自定义行为或默认行为
      \param world 世界模型
      \return true 表示使用 SoccerRole::execute()，false 表示使用默认行为
    */
    //! 决定是否使用角色自定义行为或默认行为
    virtual
    bool acceptExecution( const rcsc::WorldModel & world );  // 决定用本角色 execute() 还是退回默认行为

};

#endif
