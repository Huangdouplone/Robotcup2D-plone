// -*-c++-*-

/*!
  \file action_effector.h
  \brief 球员动作执行管理器 头文件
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
 * 文件：action_effector.h
 * 【作用】定义 ActionEffector 类，管理与执行球员动作命令（kick/dash/
 *        turn/catch/move/tackle 等 body 命令，以及 turn_neck/
 *        change_view/pointto/attentionto/say 等支持命令），并保存
 *        每条命令的“预估效果”，供 WorldModel 更新自身状态使用。
 * 【位置】rcsc/player 框架的“底层动作执行器”，位于 PlayerAgent 与
 *        命令对象（player_command）之间；WorldModel 在更新前后与之交互。
 * 【关键】ActionEffector；命令对象指针 M_command_*；命令计数数组
 *        M_command_counter；各动作的预估效果成员（M_kick_accel 等）；
 *        set、get命令注册与效果读取接口; queuedNext系列根据
 *        已排队命令预估下一周期自身/球的状态
 * [设计点] 命令对象动态分配,生成命令字符串后释放; checkCommandCount()
 *        将内部命令计数与 sense_body 的计数对比,丢失时重置效果;
 *        queuedNext用于决策前的前瞻(next-cycle)推算
 * ==================================================================== */

/////////////////////////////////////////////////////////////////////

#ifndef RCSC_PLAYER_ACTION_EFFECTOR_H
#define RCSC_PLAYER_ACTION_EFFECTOR_H

#include <rcsc/player/view_mode.h>
#include <rcsc/player/player_command.h>

#include <rcsc/geom/vector_2d.h>
#include <rcsc/game_time.h>
#include <rcsc/types.h>

#include <iostream>
#include <string>
#include <vector>

namespace rcsc {

class BodySensor;
class PlayerAgent;
class SayMessage;
class ServerParam;

/*!
  \class ActionEffector
  \brief 管理动作效果与命令计数
*/
class ActionEffector {
private:
    //! 对 PlayerAgent 实例的常量引用
    // 中文：对 PlayerAgent 实例的常量引用
    const PlayerAgent & M_agent;

    //! 用于动态分配的 body 动作命令指针
    // 中文：用于动态分配的 body 动作命令指针
    PlayerBodyCommand * M_command_body;

    //! 用于动态分配的 turn_neck 命令指针
    // 中文：用于动态分配的 turn_neck 命令指针
    PlayerTurnNeckCommand * M_command_turn_neck;
    //! 用于动态分配的 change_view 命令指针
    // 中文：用于动态分配的 change_view 命令指针
    PlayerChangeViewCommand * M_command_change_view;
    //! 用于动态分配的 say 命令指针
    // 中文：用于动态分配的 say 命令指针
    PlayerSayCommand * M_command_say;
    //! 用于动态分配的 pointto 命令指针
    // 中文：用于动态分配的 pointto 命令指针
    PlayerPointtoCommand * M_command_pointto;
    //! 用于动态分配的 attentionto 命令指针
    // 中文：用于动态分配的 attentionto 命令指针
    PlayerAttentiontoCommand * M_command_attentionto;


    //! 命令计数数组
    // 中文：命令计数数组
    int M_command_counter[PlayerCommand::ILLEGAL + 1];

    //! 命令拼装完成时刻，仅用于核对动作计数
    // 中文：命令拼装完成时刻，仅用于核对动作计数
    GameTime M_last_action_time;

    //! 上一次 body 命令类型
    // 中文：上一次 body 命令类型
    PlayerCommand::Type M_last_body_command_type;
    //! turn_neck 检查器：上一周期执行过 turn_neck 则为 true
    // 中文：turn_neck 检查器：上一周期执行过 turn_neck 则为 true
    bool M_done_turn_neck;

    // 保存的“上一次动作效果”变量
    // 中文：保存的“上一次动作效果”变量

    // 踢球效果
    // 中文：踢球效果
    Vector2D M_kick_accel;       //!< 估算的上一次踢球加速度
    // 中文：< 估算的上一次踢球加速度
    Vector2D M_kick_accel_error; //!< 估算的上一次踢球加速度误差
    // 中文：< 估算的上一次踢球加速度误差

    // 转身效果
    // 中文：转身效果
    double M_turn_actual; //!< 估算的上一次“真实”转身角度
    // 中文：< 估算的上一次“真实”转身角度
    double M_turn_error;  //!< 估算的转身角度误差
    // 中文：< 估算的转身角度误差

    // 冲刺效果
    // 中文：冲刺效果
    Vector2D M_dash_accel; //!< 估算的上一次冲刺加速度
    // 中文：< 估算的上一次冲刺加速度
    //Vector2D M_dash_accel_error;
    double M_dash_power; //!< 上一次冲刺力量（用于更新体力）
    // 中文：< 上一次冲刺力量（用于更新体力）
    double M_dash_dir; //!< 上一次冲刺方向（相对身体或反方向）
    // 中文：< 上一次冲刺方向（相对身体或反方向）

    // 移动效果
    // 中文：移动效果
    Vector2D M_move_pos; //!< 上一次 move 坐标
    // 中文：< 上一次 move 坐标

    // 接球效果
    // 中文：接球效果
    GameTime M_catch_time; //!< 上一次接球时刻
    // 中文：< 上一次接球时刻

    // 铲球效果
    // 中文：铲球效果
    double M_tackle_power; //!< 上一次铲球力量
    // 中文：< 上一次铲球力量
    double M_tackle_dir;   //!< 上一次铲球方向（== 身体方向）
    // 中文：< 上一次铲球方向（== 身体方向）
    bool M_tackle_foul;    //!< 上一次铲球“恶意犯规”开关
    // 中文：< 上一次铲球“恶意犯规”开关

    // 转颈效果
    // 中文：转颈效果
    double M_turn_neck_moment; //!< 上一次 turn_neck 角度
    // 中文：< 上一次 turn_neck 角度

    // 喊话效果
    // 中文：喊话效果
    std::string M_say_message; //!< 上一次 say 消息字符串
    // 中文：< 上一次 say 消息字符串
    std::vector< const SayMessage * > M_say_messages;

    // 指向效果
    // 中文：指向效果
    Vector2D M_pointto_pos;  //!< 上一次 pointto 坐标
    // 中文：< 上一次 pointto 坐标


    // Unused
    // 中文：未使用
    ActionEffector();
    // 禁止拷贝
    // 中文：禁止拷贝
    ActionEffector( const ActionEffector & );
    ActionEffector operator=( const ActionEffector & );
public:
    /*!
      \brief 初始化成员变量
      \param agent 对 PlayerAgent 实例的常量引用
    */
    explicit
    ActionEffector( const PlayerAgent & agent );

    /*!
      \brief 析构函数：释放动态分配的命令对象
    */
    ~ActionEffector();

    /*!
      \brief 重置所有命令效果，在动作决策前调用
    */
    void reset();

    /*!
      \brief 增加命令计数
      \param type 目标命令类型
    */
    void incCommandCount( const PlayerCommand::Type type );

    /*!
      \brief 将内部命令计数与 sense_body 的感知计数进行比对
      \param sense 已解析的 sense_body 信息

      收到 sense_body 时调用本方法；
      且必须在 WorldModel 更新之前调用。
    */
    void checkCommandCount( const BodySensor & sense );

    /*!
      \brief 拼装命令字符串并更新上一次动作时刻
      \param to 输出流的引用
      \return 输出流的引用

      命令字符串拼装完成后，所有命令对象都会被释放。
    */
    std::ostream & makeCommand( std::ostream & to );

    /*!
      \brief 释放所有命令对象与 say 消息。
     */
    void clearAllCommands();

    ///////////////////////////////////////////////////////////////
    /*!
      \brief 获取球员 body 命令对象的常量指针
      \return body 命令对象的常量指针
    */
    const
    PlayerBodyCommand * bodyCommand() const
      {
          return M_command_body;
      }

    /*!
      \brief 获取球员 turn_neck 命令对象的常量指针
      \return turn_neck 命令对象的常量指针
    */
    const
    PlayerTurnNeckCommand * turnNeckCommand() const
      {
          return M_command_turn_neck;
      }

    /*!
      \brief 获取球员 change_view 命令对象的常量指针
      \return change_view 命令对象的常量指针
    */
    const
    PlayerChangeViewCommand * changeViewCommand() const
      {
          return M_command_change_view;
      }

    /*!
      \brief 获取球员 say 命令对象的常量指针
      \return say 命令对象的常量指针
    */
    const
    PlayerSayCommand * sayCommand() const
      {
          return M_command_say;
      }

    /*!
      \brief 获取球员 pointto 命令对象的常量指针
      \return pointto 命令对象的常量指针
    */
    const
    PlayerPointtoCommand * pointtoCommand() const
      {
          return M_command_pointto;
      }

    /*!
      \brief 获取球员 attentionto 命令对象的常量指针
      \return attentionto 命令对象的常量指针
    */
    const
    PlayerAttentiontoCommand * attentiontoCommand() const
      {
          return M_command_attentionto;
      }

    ///////////////////////////////////////////////////////////////
    // 注册基础命令
    // 中文：注册基础命令

    /*!
      \brief 用踢球参数创建 kick 命令及其效果
      \param power 作为命令参数的踢球力量
      \param rel_dir 作为命令参数的、相对身体角度的踢球方向

      力量会按服务器参数归一化
    */
    void setKick( const double & power,
                  const AngleDeg & rel_dir );

    /*!
      \brief 用冲刺参数创建 dash 命令及其效果
      \param power 作为命令参数的冲刺力量

      力量会按服务器参数归一化；
      无用的冲刺力量会被自动削减。
    */
    void setDash( const double & power );

    /*!
      \brief 用冲刺参数创建 dash 命令及其效果
      \param power 作为命令参数的冲刺力量
      \param rel_dir 作为命令参数的冲刺方向

      力量会按服务器参数归一化；
      无用的冲刺力量会被自动削减。
    */
    void setDash( const double & power,
                  const AngleDeg & rel_dir );

    /*!
      \brief 用转身参数创建 turn 命令及其效果
      \param moment 球员希望执行的转身角度

      命令参数中的转身角度，会依据球员当前速度与
      惯性力矩参数计算而得，并按服务器参数归一化。
    */
    void setTurn( const AngleDeg & moment );

    /*!
      \brief 创建 catch（接球）命令。

      命令参数中的接球方向在本方法内计算，
      由（接球区域的）对角线方向决定。
    */
    void setCatch();

    /*!
      \brief 用移动参数创建 move 命令及其效果
      \param x 移动目标点 x 坐标
      \param y 移动目标点 y 坐标
    */
    void setMove( const double & x,
                  const double & y );

    /*!
      \brief 用铲球参数创建 tackle 命令及其效果
      \param power_or_dir 作为命令参数的铲球力量或方向
      \param foul 是否故意犯规

      力量会按服务器参数归一化
    */
    void setTackle( const double & power_or_dir,
                    const bool foul );

    ///////////////////////////////////////////////////////////////
    // 注册“支持类”命令
    // 中文：注册“支持类”命令

    /*!
      \brief 用 turn_neck 参数创建 turn_neck 命令及其效果
      \param moment 球员希望执行的转颈角度

      作为命令参数的角度会按服务器参数归一化。
    */
    void setTurnNeck( const AngleDeg & moment );

    /*!
      \brief 创建 change_view 命令
      \param width 球员希望的视野宽度。

      视野质量（ViewQuality）不应由用户更改
    */
    void setChangeView( const ViewWidth & width );

    /*
      brief 创建 say 命令（已废弃，保留作参考）
      param msg say 消息字符串
      param version 客户端版本
    */
    //void setSay( const std::string & msg,
    //const double & version );

    /*!
      \brief 追加一条新的 say 消息
      \param message say 消息对象，必须是动态分配的对象。
     */
    void addSayMessage( const SayMessage * message );

    /*!
      \brief 若存在则移除已注册的 say 消息
      \param header 消息头字符
      \return 移除成功返回 true
     */
    bool removeSayMessage( const char header );

    /*!
      \brief 用 pointto 参数创建 pointto 命令及其效果
      \param x 目标点 x 坐标
      \param y 目标点 y 坐标
    */
    void setPointto( const double & x,
                     const double & y );

    /*!
      \brief 以关闭（off）模式创建 pointto 命令
    */
    void setPointtoOff();

    /*!
      \brief 创建 attentionto（注意力聚焦）命令
      \param side 目标球员的队伍
      \param unum 目标球员的号码
    */
    void setAttentionto( const SideID side,
                         const int unum );

    /*!
      \brief 以关闭（off）模式创建 attentionto 命令
    */
    void setAttentiontoOff();

    ///////////////////////////////////////////////////////////////

    // 访问器方法
    // 中文：访问器方法
    // 用于动作效果估算
    // 中文：用于动作效果估算

    /*!
      \brief 获取上一次命令拼装时刻
      \return 对比赛时间的常量引用
    */
    const
    GameTime & lastActionTime() const
      {
          return M_last_action_time;
      }

    /*!
      \brief 获取上一次执行的命令类型，用于更新 SelfObject
      \return 命令类型 Id
    */
    PlayerCommand::Type lastBodyCommandType() const
      {
          return M_last_body_command_type;
      }

    /*!
      \brief 检查为更新 SelfObject 是否执行过 turn_neck
      \return 若上一周期执行过 turn_neck 则返回 true
    */
    bool doneTurnNeck() const
      {
          return M_done_turn_neck;
      }

    //////////////////////////////////////////////////////////////

    // stored action effect getter method
    // 中文：已存储动作效果的获取方法

    //////////////////////////////////////////
    /*!
      \brief 获取估算的踢球动作效果
      \param accel 用于保存估算球加速度的指针
      \param accel_err 用于保存估算球加速度误差的指针
    */
    void getKickInfo( Vector2D * accel,
                      Vector2D * accel_err ) const
      {
          if ( accel ) *accel = M_kick_accel;
          if ( accel_err ) *accel_err = M_kick_accel_error;
      }

    //////////////////////////////////////////
    /*!
      \brief 获取估算的转身动作效果
      \param moment 用于保存估算“真实”转身角度的指针
      \param err 用于保存估算转身角度误差的指针
    */
    void getTurnInfo( double * moment,
                      double * err ) const
      {
          if ( moment ) *moment = M_turn_actual;
          if ( err ) *err = M_turn_error;
      }

    //////////////////////////////////////////
    /*!
      \brief 获取估算的冲刺动作效果
      \param accel 用于保存估算冲刺加速度的指针
      \param power 用于保存所用冲刺力量的指针
    */
    void getDashInfo( Vector2D * accel,
                      /*Vector2D * acc_err,*/
                      double * power ) const
      {
          if ( accel ) *accel = M_dash_accel;
          //if ( acc_err ) *acc_err = M_dash_accel_error;
          if ( power ) *power = M_dash_power;
      }

    //////////////////////////////////////////

    /*!
      \brief 获取移动（move）动作效果
      \return 移动后的坐标
    */
    const
    Vector2D & getMovePos() const
      {
          return M_move_pos;
      }

    //////////////////////////////////////////

    /*!
      \brief 获取上一次执行接球（catch）动作的时刻
      \return 比赛时间对象
    */
    const
    GameTime & getCatchTime() const
      {
          return M_catch_time;
      }

    //////////////////////////////////////////
    /*!
      \brief 获取铲球（tackle）动作效果
      \param power 用于保存所用铲球力量的指针
      \param dir 用于保存铲球方向的指针
    */
    void getTackleInfo( double * power,
                        double * dir,
                        bool * foul ) const
      {
          if ( power ) *power = M_tackle_power;
          if ( dir ) *dir = M_tackle_dir;
          if ( foul ) *foul = M_tackle_foul;
      }

    /*!
      \brief 获取上一次铲球“恶意犯规”开关值。
      \return 上一次铲球“恶意犯规”开关的值。
     */
    bool tackleFoul() const
      {
          return M_tackle_foul;
      }

    //////////////////////////////////////////
    /*!
      \brief 获取转颈（turn_neck）动作效果
      \return 已执行的 turn_neck 角度
    */
    const
    double & getTurnNeckMoment() const
      {
          return M_turn_neck_moment;
      }

    //////////////////////////////////////////
    /*!
      \brief 获取喊话（say）动作效果
      \return say 消息字符串
    */
    const
    std::string & getSayMessage() const
      {
          return M_say_message;
      }

    /*!
      \brief 获取当前预留消息的总长度
      \return 当前预留消息的总长度
     */
    int getSayMessageLength() const;

    /*!
      \brief 获取预留的 say 消息
      \return 对 say 消息构造器容器的常量引用
     */
    const
    std::vector< const SayMessage * > & sayMessageCont() const
      {
          return M_say_messages;
      }

    //////////////////////////////////////////
    /*!
      \brief 获取指向（pointto）动作效果
      \return 估算的指向坐标
    */
    const
    Vector2D & getPointtoPos() const
      {
          return M_pointto_pos;
      }

    /////////////////////////////////////////
    // 获取“已排队动作”的前瞻信息
    // 中文：获取“已排队动作”的前瞻信息
    /*!
      \brief 用已排队（queued）的动作效果，估算下一周期的自身身体角度
      \return 估算的身体角度
    */
    AngleDeg queuedNextSelfBody() const;

    /*!
      \brief 用已排队的动作效果，估算下一周期的自身身体角度
      \return 估算的身体角度
    */
    AngleDeg queuedNextMyBody() const
      {
          return queuedNextSelfBody();
      }

    /*!
      \brief 用已排队的动作效果，估算下一周期的位置
      \return 估算的全局位置
    */
    Vector2D queuedNextSelfPos() const;

    /*!
      \brief 用已排队的动作效果，估算下一周期的位置
      \return 估算的全局位置
    */
    Vector2D queuedNextMyPos() const
      {
          return queuedNextSelfPos();
      }

    /*!
      \brief 检查下一周期球是否可被踢到
      \return 可踢到返回 true
     */
    bool queuedNextBallKickable() const;

    /*!
      \brief 用已排队的动作效果，估算下一周期的球位置
      \return 估算的球位置
    */
    Vector2D queuedNextBallPos() const;

    /*!
      \brief 用已排队的动作效果，估算下一周期的球速度
      \return 估算的球速度
    */
    Vector2D queuedNextBallVel() const;

    /*!
      \brief 用已排队的动作效果，估算目标点相对“估算身体角度”的下一周期角度
      \param target 目标点
      \return 相对估算身体角度的角度
    */
    AngleDeg queuedNextAngleFromBody( const Vector2D & target ) const;

    /*!
      \brief 用已排队的动作效果，获取下一周期的视野宽度
      \return 排队后的视野宽度
    */
    ViewWidth queuedNextViewWidth() const;

    /*!
      \brief 检查目标点是否仅凭转颈（turn_neck）即可看到（考虑缓冲角）
      \param point 目标点
      \param angle_buf 半视野宽度的角度缓冲
      \return 仅凭转颈即可看到该点则返回 true
     */
    bool queuedNextCanSeeWithTurnNeck( const Vector2D & point,
                                       const double & angle_buf ) const;

    /*!
      \brief 用已排队的动作效果，获取距下一次 see 消息到达的周期数
      \return 距下次 see 消息的周期值
     */
    int queuedNextSeeCycles() const;

private:

    /*!
      \brief 用已注册的 say 消息对象，创建 say 命令对象
     */
    void makeSayCommand();

    /*!
      \brief 清除所有 say 消息对象
     */
    void clearSayMessages();

};

}

#endif
