// -*-c++-*-

/*!
  \file soccer_agent.h
  \brief abstract soccer agent class Header File.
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

// 【中文】本文件定义抽象足球智能体 SoccerAgent 的头文件。
#ifndef RCSC_SOCCER_AGENT_H
#define RCSC_SOCCER_AGENT_H

namespace rcsc {

class BasicClient;
class CmdLineParser;

/*!
  \class SoccerAgent
  \brief abstract soccer agent class

  This class supplies:
  - interface for the command line options
  - interface to handle server message
  - interface to handle timeout event
  - interface to handle exit event
 */
// 【中文】SoccerAgent —— 抽象足球智能体基类，提供命令行选项、服务器消息、超时与退出等事件处理的接口。
class SoccerAgent {
public:
    friend class BasicClient;

protected:
    //! interface to the rcssserver
// 中文：与 rcssserver 通信的接口（BasicClient 指针）。
    BasicClient * M_client;

private:

    // nocopyable
// 中文：禁止拷贝（拷贝构造与赋值运算符私有且不实现）。
    SoccerAgent( const SoccerAgent & );
    SoccerAgent & operator=( const SoccerAgent & );

public:

    /*!
      \brief nothing to do. just set NULL to M_client
     */
// 【中文】构造函数：仅将 M_client 置为 NULL。
    SoccerAgent();

    /*!
      \brief virtual destructor.
     */
    virtual
// 【中文】虚析构函数。
    ~SoccerAgent();

    /*!
      \brief initialize with command line options.
      \param client pointer to the client instance
      \param argc number of options.
      \param argv array of option string.
      \return initialization result of the derived class.

      Connection must be created after this method.
      You should specify the server host name, port number
      and wait interval msec in doInit() virtual method in
      the derived class.
      (init) commad is sent in run() method. So,do not call it yourself!
    */
// 【中文】用命令行选项初始化；连接须在子类 doInit() 中建立（init 命令在 run() 中发送，勿自行调用）。
    bool init( BasicClient * client,
               const int argc,
               const char * const * argv );

protected:

    /*!
      \brief init interval status using command line options
      \param cmd_parser command line parser object
      \return derived class should return the status of initialization result.

      This method is called from init(argc,argv);
      This method must be overrided in the derived class.
    */
    virtual
// 【中文】用命令行解析器初始化内部状态（纯虚，须在子类重写）。
    bool initImpl( CmdLineParser & cmd_parser ) = 0;

    /*!
      \brief (pure virtual) handle start event
      \return status of start procedure.

      This method is called on the top of BasicClient::run() method.
      The concrete agent must connect to the server and send init command.
      Do NOT call this method by yourself!
     */
    virtual
// 【中文】(纯虚) 处理启动事件：连接服务器并发送 init 命令。
    bool handleStart() = 0;

    /*!
      \brief (virtual) handle start event in offline client mode.
      \return status of start procedure.

      This method is called on the top of BasicClient::run() method.
      The concrete agent must connect to the server and send init command.
      Do NOT call this method by yourself!
     */
    virtual
// 【中文】(虚) 处理离线模式下的启动事件。
    bool handleStartOffline()
      {
          return true;
      }

    /*!
      \brief (pure virtual) handle server messege

      This method is called when server message is arrived.
     */
    virtual
// 【中文】(纯虚) 处理服务器消息（消息到达时调用）。
    void handleMessage() = 0;


    /*!
      \brief (virtual) handle offline client log message in offline client mode.

      This method is called when offline client log message is read.
     */
    virtual
// 【中文】(虚) 处理离线模式下的日志消息。
    void handleMessageOffline()
      { }

    /*!
      \brief (pure virtual) handle timeout event
      \param timeout_count count of timeout without sensory message.
      \param waited_msec elapsed milli seconds sinc last sensory message.

      This method is called when select() timeout occurs
     */
    virtual
// 【中文】(纯虚) 处理 select() 超时事件。
    void handleTimeout( const int timeout_count,
                        const int waited_msec ) = 0;

    /*!
      \brief (pure virtual) handle exit event

      This method is called when client estimates server is not alive.
     */
    virtual
// 【中文】(纯虚) 处理退出事件（服务器不可用时调用）。
    void handleExit() = 0;
};

}

#endif
