// -*-c++-*-

/*!
  \file freeform_parser.h
  \brief 教练自由格式消息解析器 头文件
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

/*
 * 文件：freeform_parser.h
 * 作用：声明 FreeformParser 类，作为教练自由格式音频消息的解析接口基类。
 * 位置：rcsc/player 框架库头文件，被音频传感器（AudioSensor）与
 *       WorldModel 引用。
 * 关键类：
 *   - FreeformParser：持有 WorldModel 引用，提供虚函数 parse() 与
 *     智能指针类型别名 Ptr。构造函数为保护态，禁止拷贝。
 * 关键设计点：
 *   - 解析器以多态形式组织，parse() 返回已读取字节数：成功返回 >0，
 *     消息 ID 不匹配返回 0（尝试下一个解析器），解析失败返回 -1。
 */

/////////////////////////////////////////////////////////////////////

#ifndef RCSC_PLAYER_FREEFORM_PARSER_H
#define RCSC_PLAYER_FREEFORM_PARSER_H

#include <rcsc/common/audio_message.h>
#include <rcsc/types.h>

#include <boost/shared_ptr.hpp>

#include <string>

namespace rcsc {

class AudioSensor;
class WorldModel;

/*!
  \class FreeformParser
  \brief 教练自由格式消息解析器
 */
class FreeformParser {
public:

    //! 智能指针类型别名
    // 中文：智能指针类型别名
    typedef boost::shared_ptr< FreeformParser > Ptr;

private:

    // 不使用
    // 中文：不使用
    FreeformParser();
    FreeformParser( const FreeformParser & );
    FreeformParser & operator=( const FreeformParser & );

protected:

    //! 对 WorldModel 的引用
    // 中文：对 WorldModel 的引用
    WorldModel & M_world;

public:

    /*!
      \brief 受保护的构造函数
      \param world 对 WorldModel 的引用
     */
    explicit
    FreeformParser( WorldModel & world );

    /*!
      \brief 虚析构函数。不做任何事。
     */
    virtual
    ~FreeformParser()
      { }

    /*!
      \brief 解析自由格式消息。
      \retval 成功时返回已读取的字节数
      \retval 0 消息 ID 不匹配，应尝试其它解析器。
      \retval -1 解析失败
    */
    virtual
    int parse( const char * msg );

};

}

#endif
