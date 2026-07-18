// -*-c++-*-

/*!
  \file coach_config.h
  \brief coach configuration Header File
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

#ifndef RCSC_COACH_CONFIG_H
#define RCSC_COACH_CONFIG_H

#include <string>

namespace rcsc {

class ParamMap;

/*!
  \class CoachConfig
  \brief coach configuration parameters
 */
class CoachConfig {
private:

    // basic setting
    // 中文：基本设置

    std::string M_team_name; //!< our team name string
    // 中文：我方队名字符串
    std::string M_coach_name; //!< coach name string
    // 中文：教练名称字符串
    double      M_version; //!< client version
    // 中文：客户端版本

    //! if true coach should send its name by init command
    // 中文：若为真，教练应通过 init 命令发送其名称
    bool M_use_coach_name;

    //! select timeout interval
    // 中文：select 超时间隔
    int M_interval_msec;
    //! max server message wait time by second
    // 中文：等待服务器消息的最大时长（秒）
    int M_server_wait_seconds;

    //! server host name
    // 中文：服务器主机名
    std::string M_rcssserver_host;
    //! server port number
    // 中文：服务器端口号
    int M_rcssserver_port;

    //! zlib compression level for the compression command
    // 中文：压缩命令的 zlib 压缩级别
    int M_compression;

    //! if true, coach should send (eye on) command
    // 中文：若为真，教练应发送（eye on）命令
    bool M_use_eye;

    //! if true, coach will analyze say message
    // 中文：若为真，教练将分析 say 消息
    bool M_hear_say;

    //! if true, coach will try to analyze opponent team players' player type
    // 中文：若为真，教练将尝试分析对方球队球员的球员类型
    bool M_analyze_player_type;

    //! if true, coach send advise
    // 中文：若为真，教练发送建议
    bool M_use_advise;
    //! if true, coach send freeform message
    // 中文：若为真，教练发送自由格式消息
    bool M_use_freeform;

    //! use hetero player
    // 中文：使用异质球员
    bool M_use_hetero;

    //! if true, coach may send the team logo by team_graphic command.
    // 中文：若为真，教练可通过 team_graphic 命令发送队徽
    bool M_use_team_graphic;

    //! path to the team graphic xpm file
    // 中文：队徽 xpm 文件的路径
    std::string M_team_graphic_file;

    //! maximum number of team_graphic command per cycle
    // 中文：每个周期 team_graphic 命令的最大数量
    int M_max_team_graphic_per_cycle;

    //
    // debug
    // 中文：调试
    //

    bool M_debug; //!< if false, log file or debug client are never opened
    // 中文：若为 false，则从不打开日志文件或调试客户端

    //! log written directory. this is common for all type log
    // 中文：日志写入目录。所有类型日志共用此目录。
    std::string M_log_dir;

    //
    // debug client settings
    // 中文：调试客户端设置
    //

    bool M_debug_server_connect; //!< if true, client connects to the debug server.
    // 中文：若为 true，则客户端连接到调试服务器。
    bool M_debug_server_logging; //!< if true, debug server messages are written to the debug log file.
    // 中文：若为 true，则将调试服务器消息写入调试日志文件。

    std::string M_debug_server_host; //!< host name or ip address where debug server is running.
    // 中文：调试服务器运行所在的主机名或 IP 地址。
    int  M_debug_server_port; //!< debug server port number.
    // 中文：调试服务器端口号。

    //
    // offline client settings
    // 中文：离线客户端设置
    //

    bool M_offline_logging; //!< if true, client write all sensory info to the file.
    // 中文：若为 true，则客户端将所有感知信息写入文件。
    std::string M_offline_log_ext; //!< the extension string of offline client log file.
    // 中文：离线客户端日志文件的扩展名字符串。

    bool M_offline_client_mode; //!< offline client mode switch.
    // 中文：离线客户端模式开关

    //
    // debug logging
    // 中文：调试日志
    //

    //! the extension string of debug log file
    // 中文：调试日志文件的扩展名字符串
    std::string M_debug_log_ext;

    // debug outut switches
    // 中文：调试输出开关
    bool M_debug_system; //!< debug level flag
    // 中文：调试级别标志
    bool M_debug_sensor; //!< debug level flag
    // 中文：调试级别标志
    bool M_debug_world; //!< debug level flag
    // 中文：调试级别标志
    bool M_debug_action; //!< debug level flag
    // 中文：调试级别标志
    bool M_debug_intercept; //!< debug level flag
    // 中文：调试级别标志
    bool M_debug_kick; //!< debug level flag
    // 中文：调试级别标志
    bool M_debug_hold; //!< debug level flag
    // 中文：调试级别标志
    bool M_debug_dribble; //!< debug level flag
    // 中文：调试级别标志
    bool M_debug_pass; //!< debug level flag
    // 中文：调试级别标志
    bool M_debug_cross; //!< debug level flag
    // 中文：调试级别标志
    bool M_debug_shoot; //!< debug level flag
    // 中文：调试级别标志
    bool M_debug_clear; //!< debug level flag
    // 中文：调试级别标志
    bool M_debug_block; //!< debug level flag
    // 中文：调试级别标志
    bool M_debug_mark; //!< debug level flag
    // 中文：调试级别标志
    bool M_debug_positioning; //!< debug level flag
    // 中文：调试级别标志
    bool M_debug_role; //!< debug level flag
    // 中文：调试级别标志
    bool M_debug_plan; //!< debug level flag
    // 中文：调试级别标志
    bool M_debug_team; //!< debug level flag
    // 中文：调试级别标志
    bool M_debug_communication; //!< debug level flag
    // 中文：调试级别标志
    bool M_debug_analyzer; //!< debug level flag
    // 中文：调试级别标志
    bool M_debug_action_chain; //!< debug level flag
    // 中文：调试级别标志
public:

    /*!
      \brief init variables by default value. create parametermap
     */
    CoachConfig();

    /*!
      \brief nothing to do
     */
    ~CoachConfig();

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
    const std::string & teamName() const { return M_team_name; }

    /*!
      \brief get the client version
      \return client version
     */
    const double & version() const { return M_version; }

    /*!
      \brief get the coach name string
      \return coach name string
     */
    const std::string & coachName() const { return M_coach_name; }

    /*!
      \brief get the flag whether coach name is used or not
      \return flag whether coach name is used or not
     */
    bool useCoachName() const { return M_use_coach_name; }

    /*!
      \brief get the interrupt interval for decision making
      \return interval milli-seconds
     */
    int intervalMSec() const { return M_interval_msec; }

    /*!
      \brief get the maximum seconds to wait server response.
      \return the maximum seconds to wait server response.
     */
    int serverWaitSeconds() const { return M_server_wait_seconds; }

    /*!
      \brief get the server host name
      \return server host name
     */
    const std::string & host() const { return M_rcssserver_host; }

    /*!
      \brief get the server port number
      \return server port number
     */
    int port() const { return M_rcssserver_port; }

    /*!
      \brief get the message compression level
      \return message compression level
     */
    int compression() const { return M_compression; }

    /*!
      \brief get the eye mode status
      \return true if eye mode is on, othewise false
     */
    bool useEye() const { return M_use_eye; }

    /*!
      \brief get the ear mode status
      \return true if ear mode is on, othewise false
     */
    bool hearSay() const { return M_hear_say; }

    /*!
      \brief get the player type analyzer mode
      \return true if coach tries to analyze opponent player types.
     */
    bool analyzePlayerType() const { return M_analyze_player_type; }

    /*!
      \brief get the advise mode
      \return true if coach tries to advise to players.
     */
    bool useAdvise() const { return M_use_advise; }

    /*!
      \brief get the freeform message mode
      \return true if coach uses freeform message.
     */
    bool useFreeform() const { return M_use_freeform; }

    /*!
      \brief get the change_player_type mode
      \return true if coach tries to change player types.
     */
    bool useHetero() const { return M_use_hetero; }

    /*!
      \brief get the team_graphic mode
      \return true if coach tries to send team graphics to server.
     */
    bool useTeamGraphic() const { return M_use_team_graphic; }

    /*!
      \brief get the file path to the team graphic file.
      \return file path string
     */
    const std::string & teamGraphicFile() const { return M_team_graphic_file; }

    /*!
      \brief get the maximum number of team_graphic message per one cycle.
      \return the maximum number of team_graphic message per one cycle.
     */
    int maxTeamGraphicPerCycle() const { return M_max_team_graphic_per_cycle; }

    //
    // debug
    // 中文：调试
    //

    /*!
      \brief get the debug flag
      \return debug flag
     */
    bool debug() const { return M_debug; }

    /*!
      \brief get the debug log directory string.
      \return the debug log directory string.
     */
    const std::string & logDir() const { return M_log_dir; }


    //
    // debug server settings
    // 中文：调试服务器设置
    //

    /*!
      \brief get the debug flag whether debug information is sent to a debug server
      \return debug flag whether debug information is sent to a debug server
     */
    bool debugServerConnect() const { return M_debug_server_connect; }

    /*!
      \brief get the debug flag whether debug information is written to files
      \return debug flag whether debug information is written to files
     */
    bool debugServerLogging() const { return M_debug_server_logging; }

    /*!
      \brief get the debug server host name string
      \return debug server host name string
     */
    const std::string & debugServerHost() const { return M_debug_server_host; }

    /*!
      \brief get the debug server port number
      \return debug server port number
     */
    int debugServerPort() const { return M_debug_server_port; }

    //
    // offline client settings
    // 中文：离线客户端设置
    //

    /*!
      \brief get the switch for offline logging. this value is ignored if client runs in offline clinet mode.
      \return switch value for offline logging.
     */
    bool offlineLogging() const { return M_offline_logging; }

    /*!
      \brief get the offline client log file extention string.
      \return the offline client log file extention string.
     */
    const std::string & offlineLogExt() const { return M_offline_log_ext; }

    /*!
      \brief get the offline client mode switch.
      \return offline client mode switch.
     */
    bool offlineClientMode() const { return M_offline_client_mode; }

    //
    // debug logging
    // 中文：调试日志
    //

    /*!
      \brief get the debug log file extention string.
      \return the debug log file extention string.
     */
    const std::string & debugLogExt() const { return M_debug_log_ext; }

    /*!
      \brief get the debug flag
      \return debug flag
     */
    bool debugSystem() const { return M_debug_system; }

    /*!
      \brief get the debug flag
      \return debug flag
     */
    bool debugSensor() const { return M_debug_sensor; }

    /*!
      \brief get the debug flag
      \return debug flag
     */
    bool debugWorld() const { return M_debug_world; }

    /*!
      \brief get the debug flag
      \return debug flag
     */
    bool debugAction() const { return M_debug_action; }

    /*!
      \brief get the debug flag
      \return debug flag
     */
    bool debugIntercept() const { return M_debug_intercept; }

    /*!
      \brief get the debug flag
      \return debug flag
     */
    bool debugKick() const { return M_debug_kick; }

    /*!
      \brief get the debug flag
      \return debug flag
     */
    bool debugHold() const { return M_debug_hold; }

    /*!
      \brief get the debug flag
      \return debug flag
     */
    bool debugDribble() const { return M_debug_dribble; }

    /*!
      \brief get the debug flag
      \return debug flag
     */
    bool debugPass() const { return M_debug_pass; }

    /*!
      \brief get the debug flag
      \return debug flag
     */
    bool debugCross() const { return M_debug_cross; }

    /*!
      \brief get the debug flag
      \return debug flag
     */
    bool debugShoot() const { return M_debug_shoot; }

    /*!
      \brief get the debug flag
      \return debug flag
     */
    bool debugClear() const { return M_debug_clear; }

    /*!
      \brief get the debug flag
      \return debug flag
     */
    bool debugBlock() const { return M_debug_block; }

    /*!
      \brief get the debug flag
      \return debug flag
     */
    bool debugMark() const { return M_debug_mark; }

    /*!
      \brief get the debug flag
      \return debug flag
     */
    bool debugPositioning() const { return M_debug_positioning; }

    /*!
      \brief get the debug flag
      \return debug flag
     */
    bool debugRole() const { return M_debug_role; }

    /*!
      \brief get the debug flag
      \return debug flag
     */
    bool debugPlan() const { return M_debug_plan; }

    /*!
      \brief get the debug flag
      \return debug flag
     */
    bool debugTeam() const { return M_debug_team; }

    /*!
      \brief get the debug flag
      \return debug flag
     */
    bool debugCommunication() const { return M_debug_communication; }

    /*!
      \brief get the debug flag
      \return debug flag
     */
    bool debugAnalyzer() const { return M_debug_analyzer; }

    /*!
      \brief get the debug flag
      \return debug flag
     */
    bool debugActionChain() const { return M_debug_action_chain; }
};

}

#endif
