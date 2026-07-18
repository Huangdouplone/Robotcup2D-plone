// -*-c++-*-

/*!
  \file free_message.h
  \brief 球员自由格式喊话消息构造器 头文件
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
 * 文件：free_message.h
 * 作用：定义模板类 FreeMessage，作为球员自定义自由格式喊话消息（freeform
 *       say message）的编码器，把任意字符串封装成可在 (say ...) 中发送的
 *       定长音频消息。
 * 位置：rcsc/player 框架库，继承自 SayMessage，被音频通信模块使用。
 * 关键类/模板：
 *   - FreeMessage<LEN>：模板参数 LEN 为消息长度；header() 返回长度字符，
 *     toStr() 负责把消息追加进发送缓冲区（含容量与长度校验）。
 * 关键设计点：
 *   - 头字符为 '0'+LEN，便于接收端按长度解析。
 *   - 受 ServerParam::playerSayMsgSize() 限制，超长将报错返回。
 */

/////////////////////////////////////////////////////////////////////

#ifndef RCSC_PLAYER_FREE_MESSAGE_H
#define RCSC_PLAYER_FREE_MESSAGE_H

#include <rcsc/player/say_message_builder.h>
#include <rcsc/common/audio_memory.h>
#include <rcsc/common/logger.h>
#include <rcsc/common/server_param.h>

#include <string>
#include <iostream>

namespace rcsc {

/*-------------------------------------------------------------------*/
/*!
  \class FreeMessage
  \brief 球员自由格式喊话消息编码器
*/
template < std::size_t LEN >
class FreeMessage
    : public SayMessage {
private:

    std::string M_message; //!< 不含头部标识的消息体
    // 中文：< 不含头部标识的消息体

public:

    /*!
      \brief 用原始消息字符串构造
      \param msg 消息字符串
     */
    FreeMessage( const std::string & msg )
      {
          M_message = msg;
      }

    /*!
      \brief 纯虚方法。获取本消息的头部字符
      \return 本消息的头部字符
     */
    char header() const
      {
          return static_cast< char >( '0' + LEN );
      }

    /*!
      \brief 纯虚方法。获取本消息的长度
      \return 编码后消息的长度
    */
    int length() const
      {
          return LEN + 1;
      }

    /*!
      \brief 追加待发送的音频消息
      \param to 消息字符串实例的引用
      \return 编码结果状态
    */
    bool toStr( std::string & to ) const
      {
          if ( static_cast< int >( to.length() + 1 + LEN )
               > ServerParam::i().playerSayMsgSize() )
          {
              std::cerr << __FILE__ << ':' << __LINE__
                        << " FreeMessage: over the capacity. message="
                        << M_message << ". current size = "
                        << to.length()
                        << std::endl;
              return false;
          }

          if ( M_message.length() != LEN )
          {
              std::cerr << __FILE__ << ':' << __LINE__
                        << " Illegal message length. message="
                        << M_message << " must be length " << LEN
                        << std::endl;
              return false;
          }

          to += header();
          to += M_message;
          return true;
      }

    /*!
      \brief 追加调试消息
      \param os 输出流的引用
      \return 输出流的引用
     */
    std::ostream & printDebug( std::ostream & os ) const
      {
          os << "[Free:" << M_message << ']';
          return os;
      }

};

}

#endif
