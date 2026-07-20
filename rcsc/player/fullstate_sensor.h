// -*-c++-*-

/*!
  \file fullstate_sensor.h
  \brief 全场状态信息传感器 头文件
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

/*
 * 文件：fullstate_sensor.h
 * 作用：声明 FullstateSensor 类及其内部 BallT / PlayerT 数据结构，
 *       用于保存解析后的全场状态（fullstate）信息。
 * 位置：rcsc/player 框架库头文件，被 WorldModel 包含。
 * 关键结构：
 *   - BallT：球的位置与速度。
 *   - PlayerT：单名球员的全场状态（球衣号、是否门将、类型、位置/速度/
 *     身体/脖子角度、体力/努力/恢复、指向距离与方向、是否踢球/抢断/犯规、
 *     红黄牌），并提供 print()。
 *   - PlayerCont：球员容器类型别名。
 * 关键设计点：
 *   - 区分 v8+ 才有的字段（goalie、pointto、kicked、tackle、charged、card）。
 *   - playmode/viewmode/计数等已包含在 sense_body 中，故不再在此保存。
 */

/////////////////////////////////////////////////////////////////////

#ifndef RCSC_PLAYER_FULLSTATE_SENSOR_H
#define RCSC_PLAYER_FULLSTATE_SENSOR_H

#include <rcsc/geom/vector_2d.h>
#include <rcsc/game_time.h>
#include <rcsc/types.h>

#include <vector>
#include <iostream>

namespace rcsc {

/*!
  \class FullstateSensor
  \brief 全场状态信息持有者
*/
class FullstateSensor {
public:

    /*!
      \struct BallT
      \brief 全场状态中的球信息
    */
    struct BallT {
        Vector2D pos_;
        //!< ball position
        // 中文：< 球的位置
        Vector2D vel_;
        //!< ball velocity
        // 中文：< 球的速度
    };

    /*!
      \struct PlayerT
      \brief 全场状态中的球员信息
    */
    struct PlayerT {
        SideID side_; //!< 左或右
        // 中文：< 左或右
        int unum_; //!< 球衣号
        // 中文：< 球衣号
        bool goalie_; //!< 门将标志（仅 v8+）
        // 中文：< 门将标志（仅 v8+）

        int type_; //!< 球员类型 id
        // 中文：< 球员类型 id

        Vector2D pos_; //!< 全局位置
        // 中文：< 全局位置
        Vector2D vel_; //!< 速度
        // 中文：< 速度
        double body_; //!< 身体角度
        // 中文：< 身体角度
        double neck_; //!< 相对身体角度的脖子角度
        // 中文：< 相对身体角度的脖子角度

        double stamina_; //!< 体力值
        // 中文：< 体力值
        double effort_; //!< 努力值
        // 中文：< 努力值
        double recovery_; //!< 恢复值
        // 中文：< 恢复值
        double stamina_capacity_; //!< 体力上限值
        // 中文：< 体力上限值

        //! v8+。从 pos_ 到指向点的距离
        // 中文：v8+。从 pos_ 到指向点的距离
        double pointto_dist_;
        //! v8+。相对面向角(=身体+脖子)的指向方向
        // 中文：v8+。相对面向角(=身体+脖子)的指向方向
        double pointto_dir_;

        //! v13+ 若该球员踢过球则为 true。
        // 中文：v13+ 若该球员踢过球则为 true。
        bool kicked_;
        //! v13+ 若该球员正在抢断则为 true。
        // 中文：v13+ 若该球员正在抢断则为 true。
        bool tackle_;

        //! v14+ 已判罚犯规
        // 中文：v14+ 已判罚犯规
        bool charged_;
        //! v14+ 红黄牌状态
        // 中文：v14+ 红黄牌状态
        Card card_;

        /*!
          \brief 初始化成员变量
        */
        PlayerT()
            : side_( NEUTRAL )
            , unum_( Unum_Unknown )
            , goalie_( false )
            , type_( 0 )
            , pos_( Vector2D::INVALIDATED )
            , vel_( 0.0, 0.0 )
            , body_( 0.0 )
            , neck_( 0.0 )
            , stamina_( 0.0 )
            , effort_( 0.0 )
            , recovery_( 0.0 )
            , pointto_dist_( -1.0 )
            , pointto_dir_( 0.0 )
            , kicked_( false )
            , tackle_( false )
            , charged_( false )
            , card_( NO_CARD )
          { }

        /*!
          \brief 输出到流
          \param os 对输出流的引用
          \return 对输出流的引用
        */
        std::ostream & print( std::ostream & os ) const;
    };


    typedef std::vector< PlayerT > PlayerCont; //!< 球员信息容器
    // 中文：< 球员信息容器

private:
    GameTime M_time; //!< 上次更新时间
    // 中文：< 上次更新时间

    /*
    // 下列数据已包含在 sense_body 中。
    // 中文：下列数据已包含在 sense_body 中。
    // 因此无需在此解析这些数据。
    // 中文：因此无需在此解析这些数据。

    std::string M_playmode_str; //!< 比赛模式字符串
    // 中文：< 比赛模式字符串

    ViewQuality M_view_quality; //!< 智能体的视野质量
    // 中文：< 智能体的视野质量
    ViewWidth M_view_width; //!< 智能体的视野宽度
    // 中文：< 智能体的视野宽度

    int M_kick_count; //!< 已执行的命令计数
    // 中文：< 已执行的命令计数
    int M_dash_count; //!< 已执行的命令计数
    // 中文：< 已执行的命令计数
    int M_turn_count; //!< 已执行的命令计数
    // 中文：< 已执行的命令计数
    int M_catch_count; //!< 已执行的命令计数
    // 中文：< 已执行的命令计数
    int M_move_count; //!< 已执行的命令计数
    // 中文：< 已执行的命令计数
    int M_turn_neck_count; //!< 已执行的命令计数
    // 中文：< 已执行的命令计数
    int M_change_view_count; //!< 已执行的命令计数
    // 中文：< 已执行的命令计数
    int M_say_count; //!< 已执行的命令计数
    // 中文：< 已执行的命令计数

    int M_arm_movable; //!< 经过此周期后，球员可移动手臂。
    // 中文：< 经过此周期后，球员可移动手臂。
    int M_arm_expires; //!< 在此周期内，球员持续指向某处。
    // 中文：< 在此周期内，球员持续指向某处。
    double M_pointto_dist; //!< 指向距离
    // 中文：< 指向距离
    double M_pointto_dir; //!< 指向角度。该角度相对面向角
    // 中文：< 指向角度。该角度相对面向角
    int M_pointto_count; //!< 感知到的命令计数
    // 中文：< 感知到的命令计数
    */

    // 设定以左半场为基准的坐标朝向
    // 中文：设定以左半场为基准的坐标朝向

    //! 全场状态中的球信息
    // 中文：全场状态中的球信息
    BallT M_ball;
    //! 全场状态中的左队球员
    // 中文：全场状态中的左队球员
    PlayerCont M_left_team;
    //! 全场状态中的右队球员
    // 中文：全场状态中的右队球员
    PlayerCont M_right_team;

    //! 左队比分
    // 中文：左队比分
    int M_left_score;
    //! 右队比分
    // 中文：右队比分
    int M_right_score;

    /*!
      \brief 用协议版本 7 解析原始服务器消息
      \param msg 服务器消息
    */
    void parseV7( const char * msg );

    /*!
      \brief 用协议版本 8 及以后解析原始服务器消息
      \param msg 服务器消息
    */
    void parseV8( const char * msg );
public:
    /*!
      \brief 解析服务器消息
      \param msg 服务器消息
      \param version 客户端版本
      \param current 收到的比赛时间
    */
    void parse( const char * msg,
                const double & version,
                const GameTime & current );

    /*!
      \brief 反转坐标系
     */
    void reverse();

    // 访问器方法
    // 中文：访问器方法

    /*!
      \brief 获取更新时间
      \return 对比赛时间的 const 引用
    */
    const
    GameTime & time() const
      {
          return M_time;
      }

    /*!
      \brief 获取解析后的球数据
      \return 对内部球对象的 const 引用
    */
    const
    BallT & ball() const
      {
          return M_ball;
      }

    /*!
      \brief 获取解析后的左队数据
      \return 对球员容器的常量引用
    */
    const
    PlayerCont & leftTeam() const
      {
          return M_left_team;
      }

    /*!
      \brief 获取解析后的右队数据
      \return 对球员容器的常量引用
    */
    const
    PlayerCont & rightTeam() const
      {
          return M_right_team;
      }

    /*!
      \brief 获取左队比分
      \return 比分数值
    */
    int leftScore() const
      {
          return M_left_score;
      }

    /*!
      \brief 获取右队比分
      \return 比分数值
    */
    int rightScore() const
      {
          return M_right_score;
      }

    /*!
      \brief 将所有全场状态信息输出到流
      \param os 对输出流的引用
      \return 对输出流的引用
    */
    std::ostream & print( std::ostream & os ) const;

    /*!
      \brief 将球与某名球员的全场状态信息输出到调试流
      \param world 对 WorldModel 实例的常量引用
    */
    //void printWithWorld( const WorldModel & world ) const;
};

}

#endif
