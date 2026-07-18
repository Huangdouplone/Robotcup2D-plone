// -*-c++-*-

/*!
  \file player_config.h
  \brief player configuration Header File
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

#ifndef RCSC_PLAYER_PLAYER_CONFIG_H
#define RCSC_PLAYER_PLAYER_CONFIG_H

#include <string>

namespace rcsc {

class ParamMap;

/*!
  \class PlayerConfig
  \brief player configuration variable set
*/
class PlayerConfig {
private:

    // basic setting
    // 中文：基本设置

    std::string M_team_name; //!< team name string
    // 中文：队伍名字符串
    double      M_version; //!< client version
    // 中文：客户端版本
    int         M_reconnect_number; //!< uniform number for reconnection
    // 中文：用于重连的球衣号码
    bool        M_goalie; //!< goalie flag
    // 中文：守门员标志

    int M_interval_msec; //!< timeout interval
    // 中文：超时间隔
    int M_server_wait_seconds; //!< time to wait server message
    // 中文：等待服务器消息的时间

    //! msec threshold for action decision timing when see sync
    // 中文：有 see 同步时动作决策时机的毫秒阈值
    int M_wait_time_thr_synch_view;
    //! msec threshold for action decision timing when no see sync
    // 中文：无 see 同步时动作决策时机的毫秒阈值
    int M_wait_time_thr_nosynch_view;

    //! msec threshold for normal view width when manual see sync
    // 中文：手动 see 同步时常规视野宽度的毫秒阈值
    int M_normal_view_time_thr;

    std::string M_rcssserver_host; //!< host name that rcssserver is running
    // 中文：rcssserver 运行所在的主机名
    int         M_rcssserver_port; //!< rcssserver connection port number
    // 中文：RCSS 服务器连接端口号

    int M_compression; //!< zlib compression level for the compression command
    // 中文：压缩命令的 zlib 压缩级别

    int M_clang_min; //!< supported clang min version
    // 中文：支持的 clang 最小版本
    int M_clang_max; //!< supported clang max version
    // 中文：支持的 clang 最大版本

    bool M_use_communication; //!< if true, communiction is used
    // 中文：若为 true，则启用通信
    bool M_hear_opponent_audio; //!< if true, opponent communication is heared
    // 中文：若为 true，则能听到对方通信

    bool M_use_fullstate; //!< if true, WorldModel is updated by fullstate.
    // 中文：若为 true，则 WorldModel 由完整状态更新。
    bool M_debug_fullstate; //!< if true, the virtual fullstate worldmodel is used.
    // 中文：若为 true，则使用虚拟完整状态世界模型。

    bool M_synch_see; //!< if true, synchronous see mode is used.
    // 中文：若为 true，则使用同步 see 模式。

    // confidence value
    // 中文：置信度值

    int M_self_pos_count_thr; //!< self position confidence threshold
    // 中文：自身位置置信度阈值
    int M_self_vel_count_thr; //!< self velocity confidence threshold
    // 中文：自身速度置信度阈值
    int M_self_face_count_thr; //!< self angle confidence threshold
    // 中文：自身角度置信度阈值

    int M_ball_pos_count_thr; //!< ball position confidence threshold
    // 中文：球位置置信度阈值
    int M_ball_rpos_count_thr; //!< ball relative position confidence threshold
    // 中文：球相对位置置信度阈值
    int M_ball_vel_count_thr; //!< ball velocity confidence threshold
    // 中文：球速度置信度阈值

    int M_player_pos_count_thr; //!< player position confidence threshold
    // 中文：球员位置置信度阈值
    int M_player_vel_count_thr; //!< player velocity confidence threshold
    // 中文：球员速度置信度阈值
    int M_player_face_count_thr; //!< player angle confidence threshold
    // 中文：球员角度置信度阈值


    //! specifies player's number independent of uniform number
    // 中文：指定与球衣号码无关的球员编号
    int M_player_number;

    //! miscellaneous configuration directory.
    // 中文：杂项配置目录。
    std::string M_config_dir;

    //
    // debug
    // 中文：调试
    //

    bool M_debug; //!< if false, all log files or debug client are never used.
    // 中文：若为 false，则从不使用任何日志文件或调试客户端。

    //! the directory path string where log files are written. this directory path is used by all log file types.
    // 中文：日志文件写入的目录路径字符串。所有日志文件类型均使用此目录路径。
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

    //! the uniform number for offline client. 1-11 means offline mode, other values mean online mode.
    // 中文：离线客户端的球衣号码。1-11 表示离线模式，其他值表示在线模式。
    int M_offline_client_number;

    //
    // debug logging
    // 中文：调试日志
    //

    std::string M_debug_log_ext; //!< the extension string of debug log file
    // 中文：调试日志文件的扩展名字符串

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
    PlayerConfig();

    /*!
      \brief nothing to do
     */
    ~PlayerConfig();


    /*!
      \brief create parameter map
      \param param_map reference to the parameter map instance
     */
    void createParamMap( ParamMap & param_map );


protected:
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
      \brief get the uniform numver for a reconnect command
      \return the uniform numver for a reconnect command
     */
    int reconnectNumber() const { return M_reconnect_number; }

    /*!
      \brief get the goalie flag
      \return goalie flag
     */
    bool goalie() const { return M_goalie; }

    /*!
      \brief get the interrupt interval for decision making
      \return interrupt interval in milli-seconds
     */
    int intervalMSec() const { return M_interval_msec; }

    /*!
      \brief get the maximum time to wait server response
      \return wait time in seconds.
     */
    int serverWaitSeconds() const { return M_server_wait_seconds; }

    /*!
      \brief get the maximum time to wait see message for synch view mode
      \return wait time in milli-seconds
     */
    int waitTimeThrSynchView() const { return M_wait_time_thr_synch_view; }

    /*!
      \brief get the maximum time to wait see message for asynch view mode
      \return wait time in milli-seconds
     */
    int waitTimeThrNoSynchView() const { return M_wait_time_thr_nosynch_view; }

    /*!
      \brief get the threshold time to change to normal view width for old timer synch view mode
      \return the threshold time to change to normal view width
     */
    int normalViewTimeThr() const { return M_normal_view_time_thr; }

    /*!
      \brief get the server host name string
      \return server host name string
     */
    const std::string & host() const { return M_rcssserver_host; }

    /*!
      \brief get the server port number
      \return server port number
     */
    int port() const { return M_rcssserver_port; }

    /*!
      \brief get the server message compression level
      \return server message compression level
     */
    int compression() const { return M_compression; }

    /*!
      \brief get the minimum clang version to be sent
      \return minimum clang version to be sent
     */
    int clangMin() const { return M_clang_min; }

    /*!
      \brief get the maximum clang version to be sent
      \return maximum clang version to be sent
     */
    int clangMax() const { return M_clang_max; }

    /*!
      \brief get the communication mode flag
      \return communication mode flag
     */
    bool useCommunication() const { return M_use_communication; }

    /*!
      \brief get the auditory sensor mode flag for opponent
      \return auditory sensor mode flag for opponent
     */
    bool hearOpponentAudio() const { return M_hear_opponent_audio; }

    /*!
      \brief get the fullstate mode flag that determines whether the world model is updated by fullstate information
      \return fullstate mode flag
     */
    bool useFullstate() const { return M_use_fullstate; }

    /*!
      \brief get the switch variable thate determines whether a fullstate world model for debugging is used or not.
      \return debugging fullstate world model switch
     */
    bool debugFullstate() const { return M_debug_fullstate; }

    /*!
      \brief get the synch_see mode flag
      \return synch_see mode flag
     */
    bool synchSee() const { return M_synch_see; }

    // confidence value
    // 中文：置信度值

    /*!
      \brief get the self position accuracy count threshold
      \return self position accuracy count threshold
     */
    int selfPosCountThr() const { return M_self_pos_count_thr; }

    /*!
      \brief get the self velocity accuracy count threshold
      \return self velocity accuracy count threshold
     */
    int selfVelCountThr() const { return M_self_vel_count_thr; }

    /*!
      \brief get the self face angle accuracy count threshold
      \return self face angle accuracy count threshold
     */
    int selfFaceCountThr() const { return M_self_face_count_thr; }

    /*!
      \brief get the ball position accuracy count threshold
      \return ball position accuracy count threshold
     */
    int ballPosCountThr() const { return M_ball_pos_count_thr; }

    /*!
      \brief get the ball relative position accuracy count threshold
      \return ball relative position accuracy count threshold
     */
    int ballRPosCountThr() const { return M_ball_rpos_count_thr; }

    /*!
      \brief get the ball velocity accuracy count threshold
      \return ball velocity accuracy count threshold
     */
    int ballVelCountThr() const { return M_ball_vel_count_thr; }

    /*!
      \brief get the other player position accuracy count threshold
      \return other player position accuracy count threshold
     */
    int playerPosCountThr() const { return M_player_pos_count_thr; }

    /*!
      \brief get the other player position accuracy count threshold
      \return other player velocity accuracy count threshold
     */
    int playerVelCountThr() const { return M_player_vel_count_thr; }

    /*!
      \brief get the other player face angle accuracy count threshold
      \return other player face angle accuracy count threshold
     */
    int playerFaceCountThr() const { return M_player_face_count_thr; }

    /*!
      \brief get the player number (not a uniform number)
      \return player number
     */
    int playerNumber() const { return M_player_number; }

    /*!
      \brief set a player number (not a uniform number)
      \param num player number
     */
    void setPlayerNumber( const int num ) { M_player_number = num; }

    /*!
      \brief get the configulation directory path
      \return configulation directory path
     */
    const std::string & configDir() const { return M_config_dir; }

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
      \brief get the debug log directory path string.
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
    // offline client
    // 中文：离线客户端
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
      \brief get the uniform number for offline client mode.
      1-11 means offline mode, other values mean online mode.
      \return the uniform number for offline client mode.
     */
    int offlineClientNumber() const { return M_offline_client_number; }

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
