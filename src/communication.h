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

class Communication {
public:

    typedef boost::shared_ptr< Communication > Ptr;

protected:

    Communication()
      { }

public:

    virtual
    ~Communication()
      { }

    virtual
    bool execute( rcsc::PlayerAgent * agent ) = 0;
};

#endif
