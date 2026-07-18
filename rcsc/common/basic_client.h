// -*-c++-*-

/*!
  \file basic_client.h
  \brief standard soccer client class Header File.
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

#ifndef RCSC_BASIC_CLIENT_H
#define RCSC_BASIC_CLIENT_H

#include <boost/shared_ptr.hpp>

#include <fstream>
#include <string>

namespace rcsc {

class UDPSocket;
class GZCompressor;
class GZDecompressor;
class CmdLineParser;
class SoccerAgent;

/*!
  \class BasicClient
  \brief standard soccer clientt class

  This class supplies:
  - UDP connection interfece to the rcssserver.
  - bridge socket event to the basic agent.
 */
class BasicClient {
public:
    enum {
        MAX_MESG = 8192, //!< max length of send/receive buffer.
        // 中文：发送/接收缓冲区的最大长度
    };

    /*!
      \enum Mode
      \brief types for sensory message server.
     */
    enum Mode {
        ONLINE,
        OFFLINE,
    };

private:

    //! client mode
    // 中文：客户端模式
    Mode M_client_mode;

    //! udp connection
    // 中文：UDP 连接
    boost::shared_ptr< UDPSocket > M_socket;

    //! offline client input log file
    // 中文：离线客户端输入日志文件
    std::ifstream M_offline_in;

    //! offline client input log file
    // 中文：离线客户端输入日志文件
    std::ofstream M_offline_out;

    //! flag to check server status
    // 中文：用于检查服务器状态的标志
    bool M_server_alive;

    //! timeout interval for select()
    // 中文：select() 的超时间隔
    long M_interval_msec;

    //! buffer to send/receive server message
    // 中文：用于发送/接收服务器消息的缓冲区
    char M_message[MAX_MESG];

    //! send message compressor
    // 中文：发送消息压缩器
    boost::shared_ptr< GZCompressor > M_compressor;

    //! receive message decompressor
    // 中文：接收消息解压器
    boost::shared_ptr< GZDecompressor > M_decompressor;

    //! gzip compression level
    // 中文：gzip 压缩级别
    int M_compression_level;

    //! compression message buffer
    // 中文：压缩消息缓冲区
    std::string M_compression_message;

    //! compression message buffer
    // 中文：压缩消息缓冲区
    std::string M_decompression_message;

    // nocopyable
    // 中文：不可复制
    BasicClient( const BasicClient & );
    BasicClient & operator=( const BasicClient & );

public:

    /*!
      \brief init member variables
     */
    BasicClient();

    /*!
      \brief virtual destructor.
     */
    virtual
    ~BasicClient();

    /*!
      \brief get the current client mode.
      \return current client mode.
     */
    Mode clientMode() const
      {
          return M_client_mode;
      }

    /*!
      \brief set client mode.
      \param mode new mode
     */
    void setClientMode( const Mode mode )
      {
          M_client_mode = mode;
      }

    /*!
      \brief open the offline client log file.
      \param filepath file path string to be opened.
      \return result status.
     */
    bool openOfflineLog( const std::string & filepath );

    /*!
      \brief write "(think)" message to offline log file.
     */
    void printOfflineThink();

    /*!
      \brief connect to the specified server with timeout value for select()
      \param hostname server host name
      \param port server port number
      \param interval_msec timeout interval for select() by milli second
      \return true if connection is created.
     */
    bool connectTo( const char * hostname,
                    const int port,
                    const long & interval_msec );

    /*!
      \brief program mainloop
      \param agent pointer to the soccer agent instance.

      Thie method keep infinite loop while client can estimate server is alive.
      To handle server message, select() is used.
      Timeout interval of select() is specified by M_interval_msec member variable.
      When server message is received, handleMessage() is called.
      When timeout occurs, handleTimeout() is called.
      When server is not alive, loop is end and handleExit() is called.
     */
    void run( SoccerAgent * agent );

private:

    /*!
      \brief program mainloop for online client mode.
      \param agent pointer to the soccer agent instance.
     */
    void runOnline( SoccerAgent * agent );

    /*!
      \brief program mainloop for offline client mode.
      \param agent pointer to the soccer agent instance.
     */
    void runOffline( SoccerAgent * agent );

public:

    /*!
      \brief set new interval time for select()
      \param interval_msec new interval by milli second
     */
    void setIntervalMSec( const long & interval_msec );

    /*!
      \brief set server status
      \param alive server status flag. if server is dead, this value becomes false.
     */
    void setServerAlive( const bool alive );

    /*!
      \brief set gzip compression level
      \param level compression level
      \return old compression level
     */
    int setCompressionLevel( const int level );

    /*!
      \brief send raw string to the server
      \param msg message to be sent
      \return result of ::sendto()
     */
    int sendMessage( const char * msg );

    /*!
      \brief receive server message in the socket queue
      \return length of received message
     */
    int recvMessage();

    /*!
      \brief check server alive status
      \return true if client can estimate server is alive
     */
    bool isServerAlive() const
      {
          return M_server_alive;
      }

    /*!
      \brief get recieved message buffer
      \return const pointer to the message buffer
     */
    const
    char * message() const
      {
          return M_decompression_message.c_str();
      }

};

}

#endif
