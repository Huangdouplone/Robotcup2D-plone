// -*-c++-*-

/*!
  \file cooperative_action.h
  \brief cooperative action type Header File.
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
 *本文件作用：定义"协同动作"抽象基类 CooperativeAction 及其动作类别枚举
 *           ActionCategory。协同动作描述"我方某球员将要执行、且需要其他球员配合感知
 *           的动作请求"（如传球、跑位、射门），是动作链中连接两个预测状态节点的"边"。
 *所属子系统：chain_action 动作链决策系统。
 *关键类/枚举：
 *  - CooperativeAction：持有类别、执行者号码、目标球员号码、目标点、首拍球速 /
 *    转向力矩 / 冲刺力量 / 冲刺角度、动作持续步数、踢/转/冲计数、是否终局动作、调试
 *    描述字符串，并给出一系列 set* 设置器与 const 访问器。
 *  - ActionCategory：动作类别枚举（Hold 控球、Dribble 带球、Pass 传球、Shoot 射门、
 *    Clear 大脚解围、Move 跑位、NoAction 无动作）。
 *  - DistCompare：仿函数，按动作目标点到给定参考点的距离对动作排序（用于挑选最近接应点）。
 *关键设计点：
 *  - 动作的全部信息都以字段保存，数据来源于本地 WorldModel（wm）感知，严禁使用
 *    Ball::i()/WorldModel::i() 等全局位置单例。
 *  - M_final_action 标记该动作是否为整条动作链的最后一步。
 */

/////////////////////////////////////////////////////////////////////

#ifndef COOPERATIVE_ACTION_H
#define COOPERATIVE_ACTION_H

#include <rcsc/geom/vector_2d.h>
#include <rcsc/game_time.h>
#include <rcsc/types.h>

#include <boost/shared_ptr.hpp>

/*!
  \class CooperativeAction
  \brief 协同动作抽象基类
 */
class CooperativeAction {
public:

    typedef boost::shared_ptr< CooperativeAction > Ptr; //!< 指针类型
    typedef boost::shared_ptr< const CooperativeAction > ConstPtr; //!< 常量指针类型

    /*!
      \enum ActionCategory
      \brief 动作类别枚举
     */
    enum ActionCategory {
        Hold,
        Dribble,
        Pass,
        Shoot,
        Clear,
        Move,

        NoAction,
    };

private:

    ActionCategory M_category; //!< 动作类别类型
    int M_index;

    int M_player_unum; //!< 执行该动作的球员号码
    int M_target_player_unum; //!< 动作目标球员号码

    rcsc::Vector2D M_target_point; //!< 动作终点

    double M_first_ball_speed; //!< 首拍球速（如需要）
    double M_first_turn_moment; //!< 首拍转向力矩（如需要）
    double M_first_dash_power; //!< 首拍冲刺力量（如需要）
    rcsc::AngleDeg M_first_dash_angle; //!< 首拍冲刺角度（相对身体方向）（如需要）

    int M_duration_step; //!< 动作持续的周期数

    int M_kick_count; //!< 踢球次数（如需要）
    int M_turn_count; //!< 转向次数（如需要）
    int M_dash_count; //!< 冲刺次数（如需要）

    bool M_final_action; //!< 若为真，表示该动作是整条动作链的最后一步

    const char * M_description; //!< 用于调试说明的字符串

    // 未使用（禁用默认构造与拷贝/赋值，强制通过受保护构造函数创建）
    CooperativeAction();
    CooperativeAction( const CooperativeAction & );
    CooperativeAction & operator=( const CooperativeAction & );
protected:

    /*!
      \brief 用必要参数构造协同动作
      \param category 动作类别类型
      \param player_unum 动作执行者的球员号码
      \param target_point 动作目标点
      \param duration_step 该动作的持续周期数
      \param description 说明字符串（必须是字符串字面量）
     */
    CooperativeAction( const ActionCategory & category,
                       const int player_unum,
                       const rcsc::Vector2D & target_point,
                       const int duration_step,
                       const char * description );

    void setCategory( const ActionCategory & category );
    void setPlayerUnum( const int unum );
    void setTargetPlayerUnum( const int unum );
    void setTargetPoint( const rcsc::Vector2D & point );

public:

    /*!
      \brief virtual destructor.
     */
    virtual
    ~CooperativeAction()
      { }

    void setIndex( const int i ) { M_index = i; }

    void setFirstBallSpeed( const double & speed );
    void setFirstTurnMoment( const double & moment );
    void setFirstDashPower( const double & power );
    void setFirstDashAngle( const rcsc::AngleDeg & angle );

    void setDurationStep( const int duration_step );

    void setKickCount( const int count );
    void setTurnCount( const int count );
    void setDashCount( const int count );

    void setFinalAction( const bool on );

    void setDescription( const char * description );

    /*!
      \brief 获取动作类别
     */
    const ActionCategory & category() const { return M_category; }

    /*!
      \brief 获取动作在动作链中的索引序号
     */
    int index() const { return M_index; }

    /*!
      \brief 获取调试用描述字符串
     */
    const char * description() const { return M_description; }

    /*!
      \brief 获取动作执行者的球员号码
     */
    int playerUnum() const { return M_player_unum; }

    /*!
      \brief 获取动作目标球员号码
     */
    int targetPlayerUnum() const { return M_target_player_unum; }

    /*!
      \brief 获取动作目标点
     */
    const rcsc::Vector2D & targetPoint() const { return M_target_point; }

    /*!
      \brief 获取首拍球速
     */
    const double & firstBallSpeed() const { return M_first_ball_speed; }

    /*!
      \brief 获取首拍转向力矩
     */
    const double & firstTurnMoment() const { return M_first_turn_moment; }

    /*!
      \brief 获取首拍冲刺力量
     */
    const double & firstDashPower() const { return M_first_dash_power; }

    /*!
      \brief 获取首拍冲刺角度（相对身体方向）
     */
    const rcsc::AngleDeg & firstDashAngle() const { return M_first_dash_angle; }

    /*!
      \brief 获取动作持续周期数
     */
    int durationStep() const { return M_duration_step; }

    /*!
      \brief 获取踢球次数
     */
    int kickCount() const { return M_kick_count; }

    /*!
      \brief 获取转向次数
     */
    int turnCount() const { return M_turn_count; }

    /*!
      \brief 获取冲刺次数
     */
    int dashCount() const { return M_dash_count; }

    /*!
      \brief 判断是否为动作链的最后一步（终局动作）
     */
    bool isFinalAction() const { return M_final_action; }



    //
    //
    //

    //! 仿函数：按动作目标点到参考点 pos_ 的距离平方，对两个动作排序（近者优先）
    struct DistCompare {
        const rcsc::Vector2D pos_; //!< 参考点（用于比较距离的基准位置）

    private:
        DistCompare(); //!< 未使用（禁用默认构造，必须通过带参考点的构造函数创建）
    public:

        DistCompare( const rcsc::Vector2D & pos )
            : pos_( pos )
          { }

        bool operator()( const Ptr & lhs,
                         const Ptr & rhs ) const
          {
              return lhs->targetPoint().dist2( pos_ ) < rhs->targetPoint().dist2( pos_ );
          }

    };


};

#endif
