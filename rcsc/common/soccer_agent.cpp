// -*-c++-*-

/*!
  \file soccer_agent.cpp
  \brief abstract soccer agent class Source File.
*/

/*
 *Copyright:

 Copyright (C) Hidehisa AKIYAMA

 This code is free software; you can redistribute it and/or
 modify it under the terms of the GNU Lesser General Public
 License as published by the Free Software Foundation; either
 version 3 of the License, or (at your option) any later version.

 This library is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 Lesser General Public License for more details.

 You should have received a copy of the GNU Lesser General Public
 License along with this library; if not, write to the Free Software
 Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA

 *EndCopyright:
 */

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

// 【中文】本文件实现抽象足球智能体 SoccerAgent 的构造、析构与初始化逻辑。
#include "soccer_agent.h"

#include "basic_client.h"

#include <rcsc/param/cmd_line_parser.h>
#include <rcsc/version.h>

#include <iostream>
#include <cassert>

namespace rcsc {

/*-------------------------------------------------------------------*/
/*!

*/
// 【中文】构造函数：将 M_client 初始化为 NULL。
SoccerAgent::SoccerAgent()
    : M_client( static_cast< BasicClient * >( 0 ) )
{

}

/*-------------------------------------------------------------------*/
/*!

*/
// 【中文】析构函数。
SoccerAgent::~SoccerAgent()
{
    //std::cerr << "delete SoccerAgent" << std::endl;
}

/*-------------------------------------------------------------------*/
/*!

*/
bool
// 【中文】初始化：打印版权信息、保存 client 指针，并调用 initImpl() 完成子类初始化。
SoccerAgent::init( BasicClient * client,
                   const int argc,
                   const char * const * argv )
{
   /*
      Do NOT remove the following copyright notice!
// 中文：切勿删除以下版权声明！
     */
    std::cout << copyright() << std::flush;

    assert( client );

    M_client = client;

    CmdLineParser cmd_parser( argc, argv );
    if ( ! initImpl( cmd_parser ) )
    {
        M_client->setServerAlive( false );
        return false;
    }

    return true;
}

}
