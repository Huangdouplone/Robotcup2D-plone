// -*-c++-*-

/*!
  \file free_message_parser.h
  \brief player's freeform say message parser Header File
// 【中文】本文件定义球员自由格式(freeform)说消息解析器的头文件。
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

#ifndef RCSC_COMMON_FREE_MESSAGE_PARSER_H
#define RCSC_COMMON_FREE_MESSAGE_PARSER_H

#include <rcsc/common/say_message_parser.h>
#include <rcsc/common/audio_memory.h>

#include <string>
#include <iostream>
#include <cstring>

namespace rcsc {

/*-------------------------------------------------------------------*/
/*!
  \class FreeMessageParser
  \brief player's freeform say message parser
*/
template < std::size_t LEN >
class FreeMessageParser
// 【中文】FreeMessageParser —— 球员自由格式说消息的解析器（模板类，LEN 为最大消息长度）。
    : public SayMessageParser {
private:
    //! pointer to the audio memory
// 中文：指向音频记忆(AudioMemory)的智能指针。
    boost::shared_ptr< AudioMemory > M_memory;

public:

    /*!
      \brief construct with audio memory
      \param memory pointer to the memory
     */
// 【中文】构造函数：绑定一个音频记忆对象。
    explicit
    FreeMessageParser( boost::shared_ptr< AudioMemory > memory )
        : M_memory( memory )
      { }

    /*!
      \brief get the header character.
      \return header character.
     */
// 【中文】返回该解析器对应的消息头字符（即 '0' + LEN）。
    char header() const
      {
          return static_cast< char >( '0' + LEN );
      }

    /*!
      \brief virtual method which analyzes audio messages.
      \param unum sender's uniform number
      \param msg raw audio message
      \param current current game time
      \retval bytes read if success
      \retval 0 message ID is not match. other parser should be tried.
      \retval -1 failed to parse
    */
// 【中文】解析音频消息：校验头部与长度，成功后写入 AudioMemory，返回读取字节数（不匹配返回 0，失败返回 -1）。
    int parse( const int unum,
               const double & /* dir */,
               const char * msg,
               const GameTime & current )
      {
          if ( *msg != header() ) return 0;
          ++msg;
          if ( std::strlen( msg ) < LEN )
          {
              std::cerr << __FILE__ << ':' << __LINE__
                        << " FreeMessageParser: Illegal message length. message="
                        << msg << " must be length " << LEN
                        << std::endl;
              return -1;
          }

          M_memory->setFreeMessage( unum,
                                    std::string( msg, 0, LEN ),
                                    current );
          return 1 + LEN;
      }

};

}

#endif
