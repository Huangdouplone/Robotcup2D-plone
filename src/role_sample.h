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
 * 文件：role_sample.h
 * 作用：声明角色抽象基类 RoleSample 的示例实现。该类提供了角色系统的基本结构
 * 和接口，其他具体角色类可以继承此类并实现自己的决策逻辑。
 */
// English: File: role_sample.h. Purpose: declares the example implementation of the abstract role base class RoleSample. This class provides the basic structure and interface of the role system; other concrete role classes can inherit from it and implement their own decision logic.
/////////////////////////////////////////////////////////////////////

#ifndef AGENT2D_ROLE_SAMPLE_H
#define AGENT2D_ROLE_SAMPLE_H

#include "soccer_role.h"

class RoleSample
    : public SoccerRole {
private:

public:

    static const std::string NAME;

    RoleSample()
      { }

    ~RoleSample()
      { }

    virtual
    bool execute( rcsc::PlayerAgent * agent );


    static
    const
    std::string & name()
      {
          return NAME;
      }

    static
    SoccerRole::Ptr create()
      {
          SoccerRole::Ptr ptr( new RoleSample() );
          return ptr;
      }

private:

    void doKick( rcsc::PlayerAgent * agent );
    void doMove( rcsc::PlayerAgent * agent );
};


#endif
