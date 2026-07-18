// -*-c++-*-

/*!
  \file communication.h
  \brief 通信管理器头文件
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

/*
 * 文件：communication.h
 * 作用：声明通信管理器抽象基类 Communication，定义球员之间通信的接口。
 * 所有具体的通信实现类都需要继承此类并实现 execute() 方法。
 */

/////////////////////////////////////////////////////////////////////

#ifndef COMMUNICATION_H
#define COMMUNICATION_H

#include <boost/shared_ptr.hpp>

namespace rcsc {
class PlayerAgent;
}

/*!
  \class Communication
  \brief 通信管理器抽象基类：定义球员之间通信的接口。
 */
class Communication {
public:

    // Smart-pointer alias to hold a Communication instance via shared_ptr
    // 中文：智能指针别名，便于在代码中以 shared_ptr 方式持有 Communication 实例
    typedef boost::shared_ptr< Communication > Ptr;

protected:

    // Protected default constructor: only subclasses may construct
    // 中文：受保护的默认构造函数：仅允许子类构造
    Communication()
      { }

public:

    // virtual dtor, ensures correct destruction of subclass via base pointer
    // 中文：虚析构函数，确保通过基类指针析构子类对象时行为正确
    virtual
    ~Communication()
      { }

    /*!
      \brief 通信主逻辑（纯虚函数，由具体子类实现）。
      \param agent 指向球员 Agent 自身的指针。
      \return 是否成功执行通信逻辑。
     */
    virtual
    bool execute( rcsc::PlayerAgent * agent ) = 0;
};

#endif
