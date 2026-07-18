// -*-c++-*-

/*!
  \file trainer_config.h
  \brief trainer configuration Header File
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

#ifndef RCSC_TRAINER_CONFIG_H
#define RCSC_TRAINER_CONFIG_H

#include <string>

namespace rcsc {

class ParamMap;

/*!
  \class TrainerConfig
  \brief trainer configuration parameters
 */
class TrainerConfig {
private:

    // basic setting
    // 中文：基本设置

    std::string M_team_name; //!< our team name string
    // 中文：我方队名字符串
    double      M_version; //!< client version
    // 中文：客户端版本

    //! max server message wait time by second
    // 中文：等待服务器消息的最大时长（秒）
    int M_server_wait_seconds;

    //! server host name
    // 中文：服务器主机名
    std::string M_rcssserver_host;
    //! server port number
    // 中文：服务器端口号
    int         M_rcssserver_port;

    //! zlib compression level for the compression command
    // 中文：压缩命令的 zlib 压缩级别
    int M_compression;

    //! if true trainer will send (eye on) command
    // 中文：若为真，训练器将发送 (eye on) 命令
    bool M_use_eye;

    //! if true trainer will send (ear on) command
    // 中文：若为真，训练器将发送 (ear on) 命令
    bool M_use_ear;

public:

    /*!
      \brief init variables by default value. create parametermap
     */
    TrainerConfig();

    /*!
      \brief nothing to do
     */
    ~TrainerConfig();

    /*!
      \brief create parameter map
      \param param_map reference to the parameter map instance
     */
    void createParamMap( ParamMap & param_map );

private:
    /*!
      \brief set default value
    */
    void setDefaultParam();

public:

    // basic settings
    // 中文：基本设置

    /*!
      \brief get the team name string
      \return team name string
     */
    const
    std::string & teamName() const
      {
          return M_team_name;
      }

    /*!
      \brief get the client version
      \return client version
     */
    const
    double & version() const
      {
          return M_version;
      }

    /*!
      \brief get the maximum seconds to wait server response.
      \return the maximum seconds to wait server response.
     */
    int serverWaitSeconds() const
      {
          return M_server_wait_seconds;
      }

    /*!
      \brief get the server host name string
      \return server host name string
     */
    const
    std::string & host() const
      {
          return M_rcssserver_host;
      }

    /*!
      \brief get the connection port number
      \return connection port number
     */
    int port() const
      {
          return M_rcssserver_port;
      }

    /*!
      \brief get the message compression level
      \return message compression level
     */
    int compression() const
      {
          return M_compression;
      }

    /*!
      \brief get the eye mode status
      \return true if eye mode is on, othewise false
     */
    bool useEye() const
      {
          return M_use_eye;
      }

    /*!
      \brief get the ear mode status
      \return true if ear mode is on, othewise false
     */
    bool useEar() const
      {
          return M_use_eye;
      }

};

}

#endif
