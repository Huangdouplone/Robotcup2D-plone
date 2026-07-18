// -*-c++-*-

/*!
  \file body_sensor.h
  \brief sense_body 身体传感器 头文件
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
 * 文件：body_sensor.h
 * 【作用】定义 BodySensor 类，作为 sense_body 消息的“解析结果容器”，
 *        保存服务器每周期回送的球员自身状态（体力、视野、速度、各
 *        命令计数、手臂/指向/注意力/铲球/碰撞/犯规牌等）。
 * 【位置】rcsc/player 框架的“身体传感器”模块，是感知层（解析
 *        sense_body）与 WorldModel（核对命令计数、更新自身状态）的桥梁。
 * 【关键】BodySensor（大量 M_* 状态成员，均为原始解析值）；
 *        parse()/parse1()/parse2() 两种解析实现；
 *        parseCollision()/parseFoul() 子解析；以及成对出现的访问器。
 * 【设计点】parse1 用极快的指针扫描（针对不同 client 版本分支），
 *        parse2 用 std::sscanf 按版本匹配格式；提供同名的 count
 *        访问器供 ActionEffector::checkCommandCount() 核对命令。
 * ==================================================================== */

/////////////////////////////////////////////////////////////////////

#ifndef RCSC_PLAYER_BODY_SENSOR_H
#define RCSC_PLAYER_BODY_SENSOR_H

#include <rcsc/player/view_mode.h>
#include <rcsc/game_time.h>
#include <rcsc/types.h>

#include <iostream>

namespace rcsc {

/*!
  \class BodySensor
  \brief sense_body 信息保存器
*/
class BodySensor {
public:

    GameTime M_time; //!< 更新时刻
    // 中文：< 更新时刻

    ViewQuality M_view_quality; //!< 感知到的视野质量
    // 中文：< 感知到的视野质量
    ViewWidth M_view_width; //!< 感知到的视野宽度
    // 中文：< 感知到的视野宽度
    double M_stamina; //!< 感知到的体力值
    // 中文：< 感知到的体力值
    double M_effort; //!< 感知到的 effort 值
    // 中文：< 感知到的 effort 值
    double M_stamina_capacity; //!< 感知到的体力上限
    // 中文：< 感知到的体力上限
    double M_speed_mag; //!< 感知到的速度大小，以 0.01 为量化单位
    // 中文：< 感知到的速度大小，以 0.01 为量化单位
    double M_speed_dir_relative; //!< 速度方向，相对于身体朝向
    // 中文：< 速度方向，相对于身体朝向
    double M_neck_relative; //!< 脖子角度，相对于身体角度
    // 中文：< 脖子角度，相对于身体角度

    int M_kick_count; //!< 感知到的命令计数
    // 中文：< 感知到的命令计数
    int M_dash_count; //!< 感知到的命令计数
    // 中文：< 感知到的命令计数
    int M_turn_count; //!< 感知到的命令计数
    // 中文：< 感知到的命令计数
    int M_say_count; //!< 感知到的命令计数
    // 中文：< 感知到的命令计数
    int M_turn_neck_count; //!< 感知到的命令计数
    // 中文：< 感知到的命令计数
    int M_catch_count; //!< 感知到的命令计数
    // 中文：< 感知到的命令计数
    int M_move_count; //!< 感知到的命令计数
    // 中文：< 感知到的命令计数
    int M_change_view_count; //!< 感知到的命令计数
    // 中文：< 感知到的命令计数

    /*!
      手臂可动前还需经过的周期数。
      若为 0，表示手臂当前可动
    */
    int M_arm_movable;
    /*!
      手臂停止指向前还需经过的周期数。
      若为 0，表示球员当前未指向任何位置。
    */
    int M_arm_expires;

    /*!
      球员所指向的点相对于自身位置的距离，
      精确到 10cm
    */
    double M_pointto_dist;

    /*!
      球员所指向的点相对于自身朝向的方向，
      精确到 0.1 度
    */
    double M_pointto_dir;

    int M_pointto_count; //!< 感知到的命令计数
    // 中文：< 感知到的命令计数

    SideID M_attentionto_side; //!< 注意的队伍
    // 中文：< 注意的队伍
    int M_attentionto_unum; //!< 注意的球员号码
    // 中文：< 注意的球员号码
    int M_attentionto_count; //!< 感知到的命令计数
    // 中文：< 感知到的命令计数

    /*!
      当前铲球还将持续的周期数。
      若为 0，表示球员当前未铲球。
    */
    int M_tackle_expires; //!< 铲球持续周期数
    // 中文：< 铲球持续周期数
    int M_tackle_count; //!< 感知到的命令计数
    // 中文：< 感知到的命令计数

    bool M_none_collided; //!< 若收到 'none' 碰撞标记则为 true
    // 中文：< 若收到 'none' 碰撞标记则为 true
    bool M_ball_collided; //!< 与球的碰撞信息
    // 中文：< 与球的碰撞信息
    bool M_player_collided; //!< 与球员的碰撞信息
    // 中文：< 与球员的碰撞信息
    bool M_post_collided; //!< 与门柱的碰撞信息
    // 中文：< 与门柱的碰撞信息

    int M_charged_expires; //!< 犯规 charge 的剩余周期
    // 中文：< 犯规 charge 的剩余周期
    Card M_card; //!< 黄牌/红牌状态
    // 中文：< 黄牌/红牌状态

public:
    /*!
      \brief 初始化成员变量
    */
    BodySensor();

    /*!
      \brief 解析服务器消息
      \param msg 原始服务器消息
      \param version 客户端版本
      \param current 当前比赛时间
    */
    void parse( const char * msg,
                const double & version,
                const GameTime & current )
      {
          parse1( msg, version, current );
      }

    /*!
      \brief 解析服务器消息，采用不优雅但极快的风格
      \param msg 服务器消息
      \param version 客户端版本
      \param current 当前比赛时间
    */
    void parse1( const char * msg,
                 const double & version,
                 const GameTime & current );
    /*!
      \brief 使用 std::sscanf 解析服务器消息
      \param msg 服务器消息
      \param version 客户端版本
      \param current 当前比赛时间
    */
    void parse2( const char * msg,
                 const double & version,
                 const GameTime & current );

private:

    /*!
      \brief 解析 sense_body 消息中包含的碰撞信息
      \param msg 以 (collision 开头的服务器消息
      \param pointer 解析后指向下一个字符的指针
      \return 解析结果
     */
    bool parseCollision( const char * msg,
                         char ** next );

    /*!
      \brief 解析黄/红牌信息
      \param msg 以 (card 开头的服务器消息
      \param pointer 解析后指向下一个字符的指针
      \return 解析结果
     */
    bool parseFoul( const char * msg,
                    char ** next );

public:

    /*!
      \brief 获取最近一次更新的时刻
      \return 比赛时刻的常量引用
    */
    const
    GameTime & time() const
      {
          return M_time;
      }

    /*!
      \brief 获取解析得到的视野质量
      \return 视野质量对象的常量引用
    */
    const
    ViewQuality & viewQuality() const
      {
          return M_view_quality;
      }

    /*!
      \brief 获取解析得到的视野宽度
      \return 视野宽度对象的常量引用
    */
    const
    ViewWidth & viewWidth() const
      {
          return M_view_width;
      }

    /*!
      \brief 获取解析得到的体力值
      \return 体力值
    */
    const
    double & stamina() const
      {
          return M_stamina;
      }

    /*!
      \brief 获取解析得到的 effort 值
      \return effort 值
    */
    const
    double & effort() const
      {
          return M_effort;
      }

    /*!
      \brief 获取解析得到的体力上限值
      \return 体力上限值
     */
    const
    double & staminaCapacity() const
      {
          return M_stamina_capacity;
      }

    /*!
      \brief 获取解析得到的速度值
      \return 速度的标量值
    */
    const
    double & speedMag() const
      {
          return M_speed_mag;
      }

    /*!
      \brief 获取相对球员身体朝向的速度方向
      速度方向
    */
    const
    double & speedDir() const
      {
          return M_speed_dir_relative;
      }

    /*!
      \brief 获取解析得到的脖子角度
      \return 脖子角度值
    */
    const
    double & neckDir() const
      {
          return M_neck_relative;
      }

    /*!
      \brief 获取解析得到的踢球计数
      \return 已执行的踢球命令计数
    */
    int kickCount() const
      {
          return M_kick_count;
      }

    /*!
      \brief 获取解析得到的冲刺计数
      \return 已执行的冲刺命令计数
    */
    int dashCount() const
      {
          return M_dash_count;
      }

    /*!
      \brief 获取解析得到的转向计数
      \return 已执行的转向命令计数
    */
    int turnCount() const
      {
          return M_turn_count;
      }

    /*!
      \brief 获取解析得到的 say 计数
      \return 已执行的 say 命令计数
    */
    int sayCount() const
      {
          return M_say_count;
      }

    /*!
      \brief 获取解析得到的转脖计数
      \return 已执行的转脖命令计数
    */
    int turnNeckCount() const
      {
          return M_turn_neck_count;
      }

    /*!
      \brief 获取解析得到的接球计数
      \return 已执行的接球命令计数
    */
    int catchCount() const
      {
          return M_catch_count;
      }

    /*!
      \brief 获取解析得到的移动计数
      \return 已执行的移动命令计数
    */
    int moveCount() const
      {
          return M_move_count;
      }

    /*!
      \brief 获取解析得到的切换视野计数
      \return 已执行的切换视野命令计数
    */
    int changeViewCount() const
      {
          return M_change_view_count;
      }

    /*!
      \brief 获取手臂可动前的剩余周期
      \return 手臂可动前的剩余周期
    */
    int armMovable() const
      {
          return M_arm_movable;
      }

    /*!
      \brief 获取手臂停止指向前的剩余周期
      \return 手臂停止指向前的剩余周期
    */
    int armExpires() const
      {
          return M_arm_expires;
      }

    /*!
      \brief 获取球员所指向点的距离
      \return 距离值
    */
    const
    double & pointtoDist() const
      {
          return M_pointto_dist;
      }

    /*!
      \brief 获取相对球员身体朝向的方向
      \return 方向值
    */
    const
    double & pointtoDir() const
      {
          return M_pointto_dir;
      }

    /*!
      \brief 获取解析得到的指向计数
      \return 已执行的指向命令计数
    */
    int pointtoCount() const
      {
          return M_pointto_count;
      }

    /*!
      \brief 获取解析得到的注意球员所属队伍
      \return 队伍标识
    */
    SideID attentiontoSide() const
      {
          return M_attentionto_side;
      }

    /*!
      \brief 获取解析得到的注意球员号码
      \return 球员号码
    */
    int attentiontoUnum() const
      {
          return M_attentionto_unum;
      }

    /*!
      \brief 获取解析得到的注意命令计数
      \return 已执行的注意命令计数
    */
    int attentiontoCount() const
      {
          return M_attentionto_count;
      }

    /*!
      \brief 获取当前铲球持续的剩余周期
      \return 铲球持续的剩余周期
    */
    int tackleExpires() const
      {
          return M_tackle_expires;
      }

    /*!
      \brief 获取解析得到的铲球计数
      \return 已执行的铲球命令计数
    */
    int tackleCount() const
      {
          return M_tackle_count;
      }

    /*!
      \brief 获取本周期未发生碰撞的信息
      \return 若身体传感器含“无碰撞”信息则返回 true
     */
    bool noneCollided() const
      {
          return M_none_collided;
      }

    /*!
      \brief 获取本周期是否与球发生碰撞的信息
      \return 若与球发生碰撞则返回 true
     */
    bool ballCollided() const
      {
          return M_ball_collided;
      }

    /*!
      \brief 获取本周期是否与其他球员发生碰撞的信息
      \return 若与其他球员发生碰撞则返回 true
     */
    bool playerCollided() const
      {
          return M_player_collided;
      }

    /*!
      \brief 获取本周期是否与门柱发生碰撞的信息
      \return 若与门柱发生碰撞则返回 true
     */
    bool postCollided() const
      {
          return M_post_collided;
      }

    /*!
      \brief 获取犯规指控的剩余有效周期
      \return 犯规指控的剩余有效周期
     */
    int chargedExpires() const
      {
          return M_charged_expires;
      }

    /*!
      \brief 获取黄牌/红牌状态
      \return 牌的类型
     */
    Card card() const
      {
          return M_card;
      }

    /*!
      \brief 将数据输出到输出流
      \param os 输出流的引用
      \return 输出流的引用
    */
    std::ostream & print( std::ostream & os ) const;
};

}

#endif
