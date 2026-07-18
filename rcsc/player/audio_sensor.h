// -*-c++-*-

/*!
  \file audio_sensor.h
  \brief 听觉消息解析器 头文件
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

/* ====================================================================
 * 文件：audio_sensor.h
 * 【作用】定义 AudioSensor 类，负责解析服务器发来的听觉（audio）
 *        消息——包括队友/对方球员的 say 通信、在线教练的 freeform/
 *        clang 消息、以及裁判/训练员的消息，并对外提供最近消息与
 *        接收时刻的访问接口。
 * 【位置】rcsc/player 框架的“听觉传感器解析”模块，由 PlayerAgent
 *        在收到 hear 消息时调用。
 * 【关键】AudioSensor；SayMessageParser 容器 M_say_message_parsers；
 *        FreeformParser；M_teammate_messages/M_opponent_messages（list）；
 *        M_freeform_message/M_trainer_message 及其接收时刻。
 * 【设计点】通过 header 字符注册多个 say 消息解析器，实现可扩展的
 *        通信协议；按发送者（our/opp/coach/trainer）分流解析。
 * ==================================================================== */

/////////////////////////////////////////////////////////////////////

#ifndef RCSC_PLAYER_AUDIO_SENSOR_H
#define RCSC_PLAYER_AUDIO_SENSOR_H

#include <rcsc/common/audio_message.h>

#include <rcsc/game_time.h>
#include <rcsc/types.h>
#include <rcsc/geom/vector_2d.h>

#include <boost/shared_ptr.hpp>

#include <string>
#include <map>
#include <list>
#include <vector>

namespace rcsc {

class SayMessageParser;
class FreeformParser;

/*-------------------------------------------------------------------*/
/*!
  \class AudioSensor
  \brief 球员之间通信消息的解析处理器
*/
class AudioSensor {
private:

    //! say 消息解析器的容器类型定义
    // 中文：say 消息解析器的容器类型定义
    typedef std::map< char, boost::shared_ptr< SayMessageParser > > ParserMap;

    //! 球员通信消息解析器集合
    // 中文：球员通信消息解析器集合
    ParserMap M_say_message_parsers;

    //! freeform（自由文本）消息解析器
    // 中文：freeform（自由文本）消息解析器
    boost::shared_ptr< FreeformParser > M_freeform_parser;

    //! 最近一次听到队友消息的时刻
    // 中文：最近一次听到队友消息的时刻
    GameTime M_teammate_message_time;

    //! 最近一次从队友球员处听到的消息数据
    // 中文：最近一次从队友球员处听到的消息数据
    std::list< HearMessage > M_teammate_messages;

    //! 最近一次听到对方消息的时刻
    // 中文：最近一次听到对方消息的时刻
    GameTime M_opponent_message_time;

    //! 最近一次从对方球员处听到的消息数据
    // 中文：最近一次从对方球员处听到的消息数据
    std::list< HearMessage > M_opponent_messages;

    //! 最近一次听到 freeform 消息的时刻
    // 中文：最近一次听到 freeform 消息的时刻
    GameTime M_freeform_message_time;

    //! 最近一次从在线教练处收到的 freeform 消息
    // 中文：最近一次从在线教练处收到的 freeform 消息
    std::string M_freeform_message;

    //! 最近一次听到训练员消息的时刻
    // 中文：最近一次听到训练员消息的时刻
    GameTime M_trainer_message_time;

    //! 最近一次从训练员处收到的听觉消息
    // 中文：最近一次从训练员处收到的听觉消息
    std::string M_trainer_message;

public:
    /*!
      \brief 用默认值初始化成员变量
    */
    AudioSensor();

    /*!
      \brief 添加新的球员通信消息解析器
      \param parser 球员通信消息解析器实例的 shared_ptr
     */
    void addParser( boost::shared_ptr< SayMessageParser > parser );

    /*!
      \brief 移除已注册的解析器对象
      \param header say 消息的首部字符
     */
    void removeParser( const char header );

    /*!
      \brief 设置新的 freeform 消息解析器
      \param parser freeform 消息解析器实例的 shared_ptr
     */
    void setFreeformParser( boost::shared_ptr< FreeformParser > parser );

    /*!
      \brief 解析其他球员的听觉消息
      \param msg 服务器原始消息
      \param current 收到消息时的比赛时刻
    */
    void parsePlayerMessage( const char * msg,
                             const GameTime & current );

    /*!
      \brief 解析在线教练发来的消息
      \param msg 服务器原始消息
      \param current 收到消息时的比赛时刻
     */
    void parseCoachMessage( const char * msg,
                            const GameTime & current );

    /*!
      \brief 解析训练员发来的听觉消息
      \param msg 服务器原始消息
      \param current 收到消息时的比赛时刻
     */
    void parseTrainerMessage( const char * msg,
                              const GameTime & current );

    /*!
      \brief 获取收到队友消息的时刻
      \return 比赛时刻的常量引用
    */
    const
    GameTime & teammateMessageTime() const
      {
          return M_teammate_message_time;
      }

    /*!
      \brief 获取最近一次收到的队友消息
      \return 消息对象容器的常量引用
     */
    const
    std::list< HearMessage > & teammateMessages() const
      {
          return M_teammate_messages;
      }

    /*!
      \brief 获取收到对方消息的时刻
      \return 比赛时刻的常量引用
    */
    const
    GameTime & opponentMessageTime() const
      {
          return M_opponent_message_time;
      }

    /*!
      \brief 获取最近一次收到的对方消息
      \return 消息对象容器的常量引用
     */
    const
    std::list< HearMessage > & opponentMessages() const
      {
          return M_opponent_messages;
      }

    /*!
      \brief 获取最近一次收到 freeform 消息的时刻
      \return 比赛时刻变量
     */
    const
    GameTime & freeformMessageTime() const
      {
          return M_freeform_message_time;
      }

    /*!
      \brief 获取最近一次收到的 freeform 消息
      \return 消息对象实例的常量引用
     */
    const
    std::string & freeformMessage() const
      {
          return M_freeform_message;
      }

    /*!
      \brief 获取最近一次收到训练员消息的时刻
      \return 比赛时刻变量
     */
    const
    GameTime & trainerMessageTime() const
      {
          return M_trainer_message_time;
      }

    /*!
      \brief 获取最近一次收到的训练员消息内容
      \return 消息对象实例的常量引用
     */
    const
    std::string & trainerMessage() const
      {
          return M_trainer_message;
      }

private:
    /*
      \brief 解析来自队友的消息
      \param message 来自队友的消息对象
    */
    void parseTeammateMessage( const HearMessage & message );

};

}

#endif
