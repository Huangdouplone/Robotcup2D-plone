// -*-c++-*-

/*!
  \file audio_message.h
  \brief abstract audio message parser Header File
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
// 【中文说明】本文件定义与"听到消息(audio message)"相关的数据结构。核心为 HearMessage，表示本队球员通过语音信道听到的信息（发送者号码、方向、原始字符串）。

#ifndef RCSC_PLAYER_AUDIO_MESSAGE_H
#define RCSC_PLAYER_AUDIO_MESSAGE_H

#include <rcsc/game_time.h>
#include <rcsc/types.h>

#include <string>


namespace rcsc {

/*-------------------------------------------------------------------*/
/*!
  \struct HearMessage
  \brief player message instance
 */
// 【中文】HearMessage —— 球员听到的消息实例。
struct HearMessage {

    int unum_; //!< sender's uniform number
// 中文：发送者的球衣号码
    double dir_; //!< sender's direction
// 中文：发送者的方向（相对角度）
    std::string str_; //!< raw message string
// 中文：原始消息字符串

    /*
      \brief set default values and reserve string buffer
     */
// 中文：构造函数，设置默认值并预留字符串缓冲区
    HearMessage()
        : unum_( Unum_Unknown )
        , dir_( 0.0 )
      {
          str_.reserve( 10 );
      }

};

// TODO:
// 中文：待实现 FreeformMessage 与 CLangMessage 的解析
//   FreeformMessage
//   CLangMessage

}

#endif
