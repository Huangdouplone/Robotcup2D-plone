// -*-c++-*-

/*!
  \file say_message_parser.h
  \brief player's say message parser Header File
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

// 【中文】本文件定义球员说消息(say message)各类解析器的头文件。
#ifndef RCSC_COMMON_SAY_MESSAGE_PARSER_H
#define RCSC_COMMON_SAY_MESSAGE_PARSER_H

#include <rcsc/types.h>

#include <boost/shared_ptr.hpp>

#include <string>

namespace rcsc {

class AudioMemory;
class GameTime;

/*-------------------------------------------------------------------*/
/*!
  \class SayMessageParser
  \brief abstract player's say message parser
 */
class SayMessageParser {
public:

    //! pointer type alias
// 中文：智能指针类型别名。
    typedef boost::shared_ptr< SayMessageParser > Ptr;

private:

    // not used
    SayMessageParser( const SayMessageParser & );
    SayMessageParser & operator=( const SayMessageParser & );

protected:

    /*!
      \brief protected constructer
     */
// 【中文】SayMessageParser —— 球员说消息解析器抽象基类。构造函数（受保护，仅供子类调用）。
    SayMessageParser()
      { }

public:

    /*!
      \brief virtual destruct. do nothing.
     */
    virtual
// 【中文】虚析构函数，什么也不做。
    ~SayMessageParser()
      { }

    /*!
      \brief pure virtual method that returns header character.
      \return header character.
     */
    virtual
// 【中文】纯虚函数，返回消息头部字符。
    char header() const = 0;

    /*!
      \brief virtual method which analyzes audio messages.
      \param sender sender's uniform number
      \param dir sender's direction
      \param msg raw audio message
      \param current current game time
      \retval bytes read if success
      \retval 0 message ID is not match. other parser should be tried.
      \retval -1 failed to parse
    */
    virtual
    int parse( const int sender,
               const double & dir,
               const char * msg,
               const GameTime & current ) = 0;

};

/*-------------------------------------------------------------------*/
/*!
  \class BallMessageParser
  \brief ball info message parser

  format:
  "b<pos_vel:5>"
  the length of message == 6
 */
class BallMessageParser
    : public SayMessageParser {
private:

    //! pointer to the audio memory
    boost::shared_ptr< AudioMemory > M_memory;

public:

    /*!
      \brief construct with audio memory
      \param memory pointer to the memory
     */
    explicit
// 【中文】BallMessageParser —— 球信息消息解析器（头部字符 'b'，长度 6）。构造函数：绑定音频记忆对象。
    BallMessageParser( boost::shared_ptr< AudioMemory > memory );

    /*!
      \brief get the header character.
      \return header character.
     */
    static
// 中文：静态方法，返回该消息的头部字符 'b'。
    char sheader() { return 'b'; }

    /*!
      \brief get the header character.
      \return header character.
     */
    char header() const { return sheader(); }

    /*!
      \brief get the length of this message.
      \return the length of encoded message
    */
    static
    int slength() { return 6; }

    /*!
      \brief virtual method which analyzes audio messages.
      \param sender sender's uniform number
      \param dir sender's direction
      \param msg raw audio message
      \param current current game time
      \retval bytes read if success
      \retval 0 message ID is not match. other parser should be tried.
      \retval -1 failed to parse
    */
    int parse( const int sender,
               const double & dir,
               const char * msg,
               const GameTime & current );

};

/*-------------------------------------------------------------------*/
/*!
  \class PassMessageParser
  \brief pass info message parser

  format:
  "p<unum_pos:4><pos_vel:5>"
  the length of message == 10
 */
class PassMessageParser
    : public SayMessageParser {
private:

    //! pointer to the audio memory
    boost::shared_ptr< AudioMemory > M_memory;

public:

    /*!
      \brief construct with audio memory
      \param memory pointer to the memory
     */
    explicit
// 【中文】PassMessageParser —— 传球信息消息解析器（头部字符 'p'，长度 10）。构造函数：绑定音频记忆对象。
    PassMessageParser( boost::shared_ptr< AudioMemory > memory );

    /*!
      \brief get the header character.
      \return header character.
     */
    static
// 中文：静态方法，返回该消息的头部字符 'p'。
    char sheader() { return 'p'; }

    /*!
      \brief get the header character.
      \return header character.
     */
    char header() const { return sheader(); }

    /*!
      \brief get the length of this message.
      \return the length of encoded message
    */
    static
    int slength() { return 10; }

    /*!
      \brief virtual method which analyzes audio messages.
      \param sender sender's uniform number
      \param dir sender's direction
      \param msg raw audio message
      \param current current game time
      \retval bytes read if success
      \retval 0 message ID is not match. other parser should be tried.
      \retval -1 failed to parse
    */
    int parse( const int sender,
               const double & dir,
               const char * msg,
               const GameTime & current );

};

/*-------------------------------------------------------------------*/
/*!
  \class InterceptMessageParser
  \brief intercept info message parser

  format:
  "i<unum:1><cycle:1>"
  the length of message == 3  format:
 */
class InterceptMessageParser
    : public SayMessageParser {
private:

    //! pointer to the audio memory
    boost::shared_ptr< AudioMemory > M_memory;

public:

    /*!
      \brief construct with audio memory
      \param memory pointer to the memory
     */
    explicit
// 【中文】InterceptMessageParser —— 拦截信息消息解析器（头部字符 'i'，长度 3）。构造函数：绑定音频记忆对象。
    InterceptMessageParser( boost::shared_ptr< AudioMemory > memory );

    /*!
      \brief get the header character.
      \return header character.
     */
    static
// 中文：静态方法，返回该消息的头部字符 'i'。
    char sheader() { return 'i'; }

    /*!
      \brief get the header character.
      \return header character.
     */
    char header() const { return sheader(); }

    /*!
      \brief get the length of this message.
      \return the length of encoded message
    */
    static
    int slength() { return 3; }

    /*!
      \brief virtual method which analyzes audio messages.
      \param sender sender's uniform number
      \param dir sender's direction
      \param msg raw audio message
      \param current current game time
      \retval bytes read if success
      \retval 0 message ID is not match. other parser should be tried.
      \retval -1 failed to parse
    */
    int parse( const int sender,
               const double & dir,
               const char * msg,
               const GameTime & current );

};

/*-------------------------------------------------------------------*/
/*!
  \class GoalieMessageParser
  \brief opponent goalie info message parser

  format:
  "g<pos_body:4>"
  the length of message == 5
 */
class GoalieMessageParser
    : public SayMessageParser {
private:

    //! pointer to the audio memory
    boost::shared_ptr< AudioMemory > M_memory;

public:

    /*!
      \brief construct with audio memory
      \param memory pointer to the memory
     */
    explicit
// 【中文】GoalieMessageParser —— 对方门将信息消息解析器（头部字符 'g'，长度 5）。构造函数：绑定音频记忆对象。
    GoalieMessageParser( boost::shared_ptr< AudioMemory > memory );

    /*!
      \brief get the header character.
      \return header character.
     */
    static
// 中文：静态方法，返回该消息的头部字符 'g'。
    char sheader() { return 'g'; }

    /*!
      \brief get the header character.
      \return header character.
     */
    char header() const { return sheader(); }

    /*!
      \brief get the length of this message.
      \return the length of encoded message
    */
    static
    int slength() { return 5; }

    /*!
      \brief virtual method which analyzes audio messages.
      \param sender sender's uniform number
      \param dir sender's direction
      \param msg raw audio message
      \param current current game time
      \retval bytes read if success
      \retval 0 message ID is not match. other parser should be tried.
      \retval -1 failed to parse
    */
    int parse( const int sender,
               const double & dir,
               const char * msg,
               const GameTime & current );

};


/*-------------------------------------------------------------------*/
/*!
  \class GoalieAndPlayerMessageParser
  \brief opponent goalie & field player message parser

  format:
  "g<pos_body:4,unum_pos:3>"
  the length of message == 8
 */
class GoalieAndPlayerMessageParser
    : public SayMessageParser {
private:

    //! pointer to the audio memory
    boost::shared_ptr< AudioMemory > M_memory;

public:

    /*!
      \brief construct with audio memory
      \param memory pointer to the memory
     */
    explicit
// 【中文】GoalieAndPlayerMessageParser —— 对方门将+场上球员信息消息解析器（头部字符 'e'，长度 8）。构造函数：绑定音频记忆对象。
    GoalieAndPlayerMessageParser( boost::shared_ptr< AudioMemory > memory );

    /*!
      \brief get the header character.
      \return header character.
     */
    static
// 中文：静态方法，返回该消息的头部字符 'e'。
    char sheader() { return 'e'; }

    /*!
      \brief get the header character.
      \return header character.
     */
    char header() const { return sheader(); }

    /*!
      \brief get the length of this message.
      \return the length of encoded message
    */
    static
    int slength() { return 8; }

    /*!
      \brief virtual method which analyzes audio messages.
      \param sender sender's uniform number
      \param dir sender's direction
      \param msg raw audio message
      \param current current game time
      \retval bytes read if success
      \retval 0 message ID is not match. other parser should be tried.
      \retval -1 failed to parse
    */
    int parse( const int sender,
               const double & dir,
               const char * msg,
               const GameTime & current );

};


/*-------------------------------------------------------------------*/
/*!
  \class OffsideLineMessageParser
  \brief offside line info message parser

  format:
  "o<x_rate:1>"
  the length of message == 2
 */
class OffsideLineMessageParser
    : public SayMessageParser {
private:

    //! pointer to the audio memory
    boost::shared_ptr< AudioMemory > M_memory;

public:

    /*!
      \brief construct with audio memory
      \param memory pointer to the memory
     */
    explicit
// 【中文】OffsideLineMessageParser —— 越位线信息消息解析器（头部字符 'o'，长度 2）。构造函数：绑定音频记忆对象。
    OffsideLineMessageParser( boost::shared_ptr< AudioMemory > memory );

    /*!
      \brief get the header character.
      \return header character.
     */
    static
// 中文：静态方法，返回该消息的头部字符 'o'。
    char sheader() { return 'o'; }

    /*!
      \brief get the header character.
      \return header character.
     */
    char header() const { return sheader(); }

    /*!
      \brief get the length of this message.
      \return the length of encoded message
    */
    static
    int slength() { return 2; }

    /*!
      \brief virtual method which analyzes audio messages.
      \param sender sender's uniform number
      \param dir sender's direction
      \param msg raw audio message
      \param current current game time
      \retval bytes read if success
      \retval 0 message ID is not match. other parser should be tried.
      \retval -1 failed to parse
    */
    int parse( const int sender,
               const double & dir,
               const char * msg,
               const GameTime & current );

};

/*-------------------------------------------------------------------*/
/*!
  \class DefenseLineMessageParser
  \brief offside line info message parser

  format:
  "d<x_rate:1>"
  the length of message == 2
 */
class DefenseLineMessageParser
    : public SayMessageParser {
private:

    //! pointer to the audio memory
    boost::shared_ptr< AudioMemory > M_memory;

public:

    /*!
      \brief construct with audio memory
      \param memory pointer to the memory
     */
    explicit
// 【中文】DefenseLineMessageParser —— 防守线信息消息解析器（头部字符 'd'，长度 2）。构造函数：绑定音频记忆对象。
    DefenseLineMessageParser( boost::shared_ptr< AudioMemory > memory );

    /*!
      \brief get the header character.
      \return header character.
     */
    static
// 中文：静态方法，返回该消息的头部字符 'd'。
    char sheader() { return 'd'; }

    /*!
      \brief get the header character.
      \return header character.
     */
    char header() const { return sheader(); }

    /*!
      \brief get the length of this message.
      \return the length of encoded message
    */
    static
    int slength() { return 2; }

    /*!
      \brief virtual method which analyzes audio messages.
      \param sender sender's uniform number
      \param dir sender's direction
      \param msg raw audio message
      \param current current game time
      \retval bytes read if success
      \retval 0 message ID is not match. other parser should be tried.
      \retval -1 failed to parse
    */
    int parse( const int sender,
               const double & dir,
               const char * msg,
               const GameTime & current );

};

/*-------------------------------------------------------------------*/
/*!
  \class WaitRequestMessageParser
  \brief wait request message parser

  format:
  "w"
  the length of message == 1
 */
class WaitRequestMessageParser
    : public SayMessageParser {
private:

    //! pointer to the audio memory
    boost::shared_ptr< AudioMemory > M_memory;

public:

    /*!
      \brief construct with audio memory
      \param memory pointer to the memory
     */
    explicit
// 【中文】WaitRequestMessageParser —— 等待请求消息解析器（头部字符 'w'，长度 1）。构造函数：绑定音频记忆对象。
    WaitRequestMessageParser( boost::shared_ptr< AudioMemory > memory );

    /*!
      \brief get the header character.
      \return header character.
     */
    static
// 中文：静态方法，返回该消息的头部字符 'w'。
    char sheader() { return 'w'; }

    /*!
      \brief get the header character.
      \return header character.
     */
    char header() const { return sheader(); }

    /*!
      \brief get the length of this message.
      \return the length of encoded message
    */
    static
    int slength() { return 1; }

    /*!
      \brief virtual method which analyzes audio messages.
      \param sender sender's uniform number
      \param dir sender's direction
      \param msg raw audio message
      \param current current game time
      \retval bytes read if success
      \retval 0 message ID is not match. other parser should be tried.
      \retval -1 failed to parse
    */
    int parse( const int sender,
               const double & dir,
               const char * msg,
               const GameTime & current );

};

/*-------------------------------------------------------------------*/
/*!
  \class PassRequestMessageParser
  \brief pass request (hey pass) message parser

  format:
  "h<pos:3>"
  the length of message == 4
 */
class PassRequestMessageParser
    : public SayMessageParser {
private:

    //! pointer to the audio memory
    boost::shared_ptr< AudioMemory > M_memory;

public:

    /*!
      \brief construct with audio memory
      \param memory pointer to the memory
     */
    explicit
// 【中文】PassRequestMessageParser —— 传球请求(hey pass)消息解析器（头部字符 'h'，长度 4）。构造函数：绑定音频记忆对象。
    PassRequestMessageParser( boost::shared_ptr< AudioMemory > memory );

    /*!
      \brief get the header character.
      \return header character.
     */
    static
// 中文：静态方法，返回该消息的头部字符 'h'。
    char sheader() { return 'h'; }

    /*!
      \brief get the header character.
      \return header character.
     */
    char header() const { return sheader(); }

    /*!
      \brief get the length of this message.
      \return the length of encoded message
    */
    static
    int slength() { return 4; }

    /*!
      \brief virtual method which analyzes audio messages.
      \param sender sender's uniform number
      \param dir sender's direction
      \param msg raw audio message
      \param current current game time
      \retval bytes read if success
      \retval 0 message ID is not match. other parser should be tried.
      \retval -1 failed to parse
    */
    int parse( const int sender,
               const double & dir,
               const char * msg,
               const GameTime & current );

};

/*-------------------------------------------------------------------*/
/*!
  \class StaminaMessageParser
  \brief stamina rate value message parser

  format:
  "s<rate:1>"
  the length of message == 2
 */
class StaminaMessageParser
    : public SayMessageParser {
private:

    //! pointer to the audio memory
    boost::shared_ptr< AudioMemory > M_memory;

public:

    /*!
      \brief construct with audio memory
      \param memory pointer to the memory
     */
    explicit
// 【中文】StaminaMessageParser —— 体力比率消息解析器（头部字符 's'，长度 2）。构造函数：绑定音频记忆对象。
    StaminaMessageParser( boost::shared_ptr< AudioMemory > memory );

    /*!
      \brief get the header character.
      \return header character.
     */
    static
// 中文：静态方法，返回该消息的头部字符 's'。
    char sheader() { return 's'; }

    /*!
      \brief get the header character.
      \return header character.
     */
    char header() const { return sheader(); }

    /*!
      \brief get the length of this message.
      \return the length of encoded message
    */
    static
    int slength() { return 2; }

    /*!
      \brief virtual method which analyzes audio messages.
      \param sender sender's uniform number
      \param dir sender's direction
      \param msg raw audio message
      \param current current game time
      \retval bytes read if success
      \retval 0 message ID is not match. other parser should be tried.
      \retval -1 failed to parse
    */
    int parse( const int sender,
               const double & dir,
               const char * msg,
               const GameTime & current );

};

/*-------------------------------------------------------------------*/
/*!
  \class RecoveryMessageParser
  \brief recovery rate value message parser

  format:
  "r<rate:1>"
  the length of message == 2
 */
class RecoveryMessageParser
    : public SayMessageParser {
private:

    //! pointer to the audio memory
    boost::shared_ptr< AudioMemory > M_memory;

public:

    /*!
      \brief construct with audio memory
      \param memory pointer to the memory
     */
    explicit
// 【中文】RecoveryMessageParser —— 恢复比率消息解析器（头部字符 'r'，长度 2）。构造函数：绑定音频记忆对象。
    RecoveryMessageParser( boost::shared_ptr< AudioMemory > memory );

    /*!
      \brief get the header character.
      \return header character.
     */
    static
// 中文：静态方法，返回该消息的头部字符 'r'。
    char sheader() { return 'r'; }

    /*!
      \brief get the header character.
      \return header character.
     */
    char header() const { return sheader(); }

    /*!
      \brief get the length of this message.
      \return the length of encoded message
    */
    static
    int slength() { return 2; }

    /*!
      \brief virtual method which analyzes audio messages.
      \param sender sender's uniform number
      \param dir sender's direction
      \param msg raw audio message
      \param current current game time
      \retval bytes read if success
      \retval 0 message ID is not match. other parser should be tried.
      \retval -1 failed to parse
    */
    int parse( const int sender,
               const double & dir,
               const char * msg,
               const GameTime & current );

};

/*-------------------------------------------------------------------*/
/*!
  \class DribbleMessageParser
  \brief dribble target point message parser

  format:
  "D<count_pos:3>"
  the length of message == 4
 */
class DribbleMessageParser
    : public SayMessageParser {
private:

    //! pointer to the audio memory
    boost::shared_ptr< AudioMemory > M_memory;

public:

    /*!
      \brief construct with audio memory
      \param memory pointer to the memory
     */
    explicit
// 【中文】DribbleMessageParser —— 带球目标点消息解析器（头部字符 'D'，长度 4）。构造函数：绑定音频记忆对象。
    DribbleMessageParser( boost::shared_ptr< AudioMemory > memory );

    /*!
      \brief get the header character.
      \return header character.
     */
    static
// 中文：静态方法，返回该消息的头部字符 'D'。
    char sheader() { return 'D'; }

    /*!
      \brief get the header character.
      \return header character.
     */
    char header() const { return sheader(); }

    /*!
      \brief get the length of this message.
      \return the length of encoded message
    */
    static
    int slength() { return 4; }

    /*!
      \brief virtual method which analyzes audio messages.
      \param sender sender's uniform number
      \param dir sender's direction
      \param msg raw audio message
      \param current current game time
      \retval bytes read if success
      \retval 0 message ID is not match. other parser should be tried.
      \retval -1 failed to parse
    */
    int parse( const int sender,
               const double & dir,
               const char * msg,
               const GameTime & current );

};

/*-------------------------------------------------------------------*/
/*!
  \class BallGoalieMessageParser
  \brief ball & goalie info message parser

  format:
  "G<bpos_bvel_gpos_gbody:9>"
  the length of message == 10
 */
class BallGoalieMessageParser
    : public SayMessageParser {
private:

    //! pointer to the audio memory
    boost::shared_ptr< AudioMemory > M_memory;

public:

    /*!
      \brief construct with audio memory
      \param memory pointer to the memory
     */
    explicit
// 【中文】BallGoalieMessageParser —— 球+门将信息消息解析器（头部字符 'G'，长度 10）。构造函数：绑定音频记忆对象。
    BallGoalieMessageParser( boost::shared_ptr< AudioMemory > memory );

    /*!
      \brief get the header character.
      \return header character.
     */
    static
// 中文：静态方法，返回该消息的头部字符 'G'。
    char sheader() { return 'G'; }

    /*!
      \brief get the header character.
      \return header character.
     */
    char header() const { return sheader(); }

    /*!
      \brief get the length of this message.
      \return the length of encoded message
    */
    static
    int slength() { return 10; }

    /*!
      \brief virtual method which analyzes audio messages.
      \param sender sender's uniform number
      \param dir sender's direction
      \param msg raw audio message
      \param current current game time
      \retval bytes read if success
      \retval 0 message ID is not match. other parser should be tried.
      \retval -1 failed to parse
    */
    int parse( const int sender,
               const double & dir,
               const char * msg,
               const GameTime & current );

};

/*-------------------------------------------------------------------*/
/*!
  \class OnePlayerMessageParser
  \brief player info message parser

  format:
  "P<unum_pos:3>"
  the length of message == 4
 */
class OnePlayerMessageParser
    : public SayMessageParser {
private:

    //! pointer to the audio memory
    boost::shared_ptr< AudioMemory > M_memory;

public:

    /*!
      \brief construct with audio memory
      \param memory pointer to the memory
     */
    explicit
// 【中文】OnePlayerMessageParser —— 单个球员信息消息解析器（头部字符 'P'，长度 4）。构造函数：绑定音频记忆对象。
    OnePlayerMessageParser( boost::shared_ptr< AudioMemory > memory );

    /*!
      \brief get the header character.
      \return header character.
     */
    static
// 中文：静态方法，返回该消息的头部字符 'P'。
    char sheader() { return 'P'; }

    /*!
      \brief get the header character.
      \return header character.
     */
    char header() const { return sheader(); }

    /*!
      \brief get the length of this message.
      \return the length of encoded message
    */
    static
    int slength() { return 4; }

    /*!
      \brief virtual method which analyzes audio messages.
      \param sender sender's uniform number
      \param dir sender's direction
      \param msg raw audio message
      \param current current game time
      \retval bytes read if success
      \retval 0 message ID is not match. other parser should be tried.
      \retval -1 failed to parse
    */
    int parse( const int sender,
               const double & dir,
               const char * msg,
               const GameTime & current );

};

/*-------------------------------------------------------------------*/
/*!
  \class TwoPlayerMessageParser
  \brief 2 players info message parser

  format:
  "Q<unum_pos:3,unum_pos:3>"
  the length of message == 7
 */
class TwoPlayerMessageParser
    : public SayMessageParser {
private:

    //! pointer to the audio memory
    boost::shared_ptr< AudioMemory > M_memory;

public:

    /*!
      \brief construct with audio memory
      \param memory pointer to the memory
     */
    explicit
// 【中文】TwoPlayerMessageParser —— 两个球员信息消息解析器（头部字符 'Q'，长度 7）。构造函数：绑定音频记忆对象。
    TwoPlayerMessageParser( boost::shared_ptr< AudioMemory > memory );

    /*!
      \brief get the header character.
      \return header character.
     */
    static
// 中文：静态方法，返回该消息的头部字符 'Q'。
    char sheader() { return 'Q'; }

    /*!
      \brief get the header character.
      \return header character.
     */
    char header() const { return sheader(); }

    /*!
      \brief get the length of this message.
      \return the length of encoded message
    */
    static
    int slength() { return 7; }

    /*!
      \brief virtual method which analyzes audio messages.
      \param sender sender's uniform number
      \param dir sender's direction
      \param msg raw audio message
      \param current current game time
      \retval bytes read if success
      \retval 0 message ID is not match. other parser should be tried.
      \retval -1 failed to parse
    */
    int parse( const int sender,
               const double & dir,
               const char * msg,
               const GameTime & current );

};

/*-------------------------------------------------------------------*/
/*!
  \class ThreePlayerMessageParser
  \brief 3 players info message parser

  format:
  "R<unum_pos:3,unum_pos:3,unum_pos:3>"
  the length of message == 10
 */
class ThreePlayerMessageParser
    : public SayMessageParser {
private:

    //! pointer to the audio memory
    boost::shared_ptr< AudioMemory > M_memory;

public:

    /*!
      \brief construct with audio memory
      \param memory pointer to the memory
     */
    explicit
// 【中文】ThreePlayerMessageParser —— 三个球员信息消息解析器（头部字符 'R'，长度 10）。构造函数：绑定音频记忆对象。
    ThreePlayerMessageParser( boost::shared_ptr< AudioMemory > memory );

    /*!
      \brief get the header character.
      \return header character.
     */
    static
// 中文：静态方法，返回该消息的头部字符 'R'。
    char sheader() { return 'R'; }

    /*!
      \brief get the header character.
      \return header character.
     */
    char header() const { return sheader(); }

    /*!
      \brief get the length of this message.
      \return the length of encoded message
    */
    static
    int slength() { return 10; }

    /*!
      \brief virtual method which analyzes audio messages.
      \param sender sender's uniform number
      \param dir sender's direction
      \param msg raw audio message
      \param current current game time
      \retval bytes read if success
      \retval 0 message ID is not match. other parser should be tried.
      \retval -1 failed to parse
    */
    int parse( const int sender,
               const double & dir,
               const char * msg,
               const GameTime & current );

};

/*-------------------------------------------------------------------*/
/*!
  \class SelfMessageParser
  \brief self info message parser

  format:
  "S<pos_body_stamina>"
  the length of message == 5
 */
class SelfMessageParser
    : public SayMessageParser {
private:

    //! pointer to the audio memory
    boost::shared_ptr< AudioMemory > M_memory;

public:

    /*!
      \brief construct with audio memory
      \param memory pointer to the memory
     */
    explicit
// 【中文】SelfMessageParser —— 自身信息消息解析器（头部字符 'S'，长度 5）。构造函数：绑定音频记忆对象。
    SelfMessageParser( boost::shared_ptr< AudioMemory > memory );

    /*!
      \brief get the header character.
      \return header character.
     */
    static
// 中文：静态方法，返回该消息的头部字符 'S'。
    char sheader() { return 'S'; }

    /*!
      \brief get the header character.
      \return header character.
     */
    char header() const { return sheader(); }

    /*!
      \brief get the length of this message.
      \return the length of encoded message
    */
    static
    int slength() { return 5; }

    /*!
      \brief virtual method which analyzes audio messages.
      \param sender sender's uniform number
      \param dir sender's direction
      \param msg raw audio message
      \param current current game time
      \retval bytes read if success
      \retval 0 message ID is not match. other parser should be tried.
      \retval -1 failed to parse
    */
    int parse( const int sender,
               const double & dir,
               const char * msg,
               const GameTime & current );

};

/*-------------------------------------------------------------------*/
/*!
  \class TeammateMessageParser
  \brief teammate info message parser

  format:
  "T<unum_pos_body>"
  the length of message == 5
 */
class TeammateMessageParser
    : public SayMessageParser {
private:

    //! pointer to the audio memory
    boost::shared_ptr< AudioMemory > M_memory;

public:

    /*!
      \brief construct with audio memory
      \param memory pointer to the memory
     */
    explicit
// 【中文】TeammateMessageParser —— 队友信息消息解析器（头部字符 'T'，长度 5）。构造函数：绑定音频记忆对象。
    TeammateMessageParser( boost::shared_ptr< AudioMemory > memory );

    /*!
      \brief get the header character.
      \return header character.
     */
    static
// 中文：静态方法，返回该消息的头部字符 'T'。
    char sheader() { return 'T'; }

    /*!
      \brief get the header character.
      \return header character.
     */
    char header() const { return sheader(); }

    /*!
      \brief get the length of this message.
      \return the length of encoded message
    */
    static
    int slength() { return 5; }

    /*!
      \brief virtual method which analyzes audio messages.
      \param sender sender's uniform number
      \param dir sender's direction
      \param msg raw audio message
      \param current current game time
      \retval bytes read if success
      \retval 0 message ID is not match. other parser should be tried.
      \retval -1 failed to parse
    */
    int parse( const int sender,
               const double & dir,
               const char * msg,
               const GameTime & current );

};

/*-------------------------------------------------------------------*/
/*!
  \class OpponentMessageParser
  \brief opponent info message parser

  format:
  "O<unum_pos_body>"
  the length of message == 5
 */
class OpponentMessageParser
    : public SayMessageParser {
private:

    //! pointer to the audio memory
    boost::shared_ptr< AudioMemory > M_memory;

public:

    /*!
      \brief construct with audio memory
      \param memory pointer to the memory
     */
    explicit
// 【中文】OpponentMessageParser —— 对手信息消息解析器（头部字符 'O'，长度 5）。构造函数：绑定音频记忆对象。
    OpponentMessageParser( boost::shared_ptr< AudioMemory > memory );

    /*!
      \brief get the header character.
      \return header character.
     */
    static
// 中文：静态方法，返回该消息的头部字符 'O'。
    char sheader() { return 'O'; }

    /*!
      \brief get the header character.
      \return header character.
     */
    char header() const { return sheader(); }

    /*!
      \brief get the length of this message.
      \return the length of encoded message
    */
    static
    int slength() { return 5; }

    /*!
      \brief virtual method which analyzes audio messages.
      \param sender sender's uniform number
      \param dir sender's direction
      \param msg raw audio message
      \param current current game time
      \retval bytes read if success
      \retval 0 message ID is not match. other parser should be tried.
      \retval -1 failed to parse
    */
    int parse( const int sender,
               const double & dir,
               const char * msg,
               const GameTime & current );

};

/*-------------------------------------------------------------------*/
/*!
  \class BallPlayerMessageParser
  \brief ball & player info message parser

  format:
  "B<bpos_bvel_unum_ppos_pbody:9>"
  the length of message == 10
 */
class BallPlayerMessageParser
    : public SayMessageParser {
private:

    //! pointer to the audio memory
    boost::shared_ptr< AudioMemory > M_memory;

public:

    /*!
      \brief construct with audio memory
      \param memory pointer to the memory
     */
    explicit
// 【中文】BallPlayerMessageParser —— 球+球员信息消息解析器（头部字符 'B'，长度 10）。构造函数：绑定音频记忆对象。
    BallPlayerMessageParser( boost::shared_ptr< AudioMemory > memory );

    /*!
      \brief get the header character.
      \return header character.
     */
    static
// 中文：静态方法，返回该消息的头部字符 'B'。
    char sheader() { return 'B'; }

    /*!
      \brief get the header character.
      \return header character.
     */
    char header() const { return sheader(); }

    /*!
      \brief get the length of this message.
      \return the length of encoded message
    */
    static
    int slength() { return 10; }

    /*!
      \brief virtual method which analyzes audio messages.
      \param sender sender's uniform number
      \param dir sender's direction
      \param msg raw audio message
      \param current current game time
      \retval bytes read if success
      \retval 0 message ID is not match. other parser should be tried.
      \retval -1 failed to parse
    */
    int parse( const int sender,
               const double & dir,
               const char * msg,
               const GameTime & current );

};

}

#endif
