// -*-c++-*-

/*!
  \file ball_object.h
  \brief 球对象类 头文件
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
 * 文件：ball_object.h
 * 【作用】定义 BallObject 类，表示 WorldModel 中观测到的“球”对象，
 *        保存球的全局/相对位置、速度及其误差与可信度计数，并提供
 *        基于视觉、听觉、碰撞、fullstate 等多来源的更新接口。
 * 【位置】rcsc/player 框架中 WorldModel 的“球对象容器”，是决策层
 *        获取球状态的核心数据结构。
 * 【关键】BallObject::State（内部状态结构，含 pos_/vel_/rpos_ 及
 *        各 *_count 计数）；M_state_record 历史记录；各类 update*
 *        更新函数；inertiaPoint()/inertiaFinalPoint() 惯性推算。
 * 【设计点】采用“可信度计数”机制：posCount() 等小于阈值才视为
 *        有效（posValid() 等）；更新顺序固定为 update() ->
 *        updateAll() -> updateByHeardInfo() -> updateByCollision()
 *        -> updateSelfRelated()；支持 ghost（幽灵球）检测。
 * ==================================================================== */

/////////////////////////////////////////////////////////////////////

#ifndef RCSC_PLAYER_BALL_OBJECT_H
#define RCSC_PLAYER_BALL_OBJECT_H

#include <rcsc/geom/vector_2d.h>
#include <rcsc/game_time.h>
#include <rcsc/soccer_math.h>
#include <rcsc/math_util.h>

#include <deque>

namespace rcsc {

class GameMode;
class ActionEffector;
class SelfObject;

/*!
  \class BallObject
  \brief 观测到的球对象类

  更新处理流程：
  update()
  -> updateAll()（updatePos()、updateOnlyVel()、updateOnlyRelativePos()）
  -> updateByHeardInfo()
  -> updateByCollision()
  -> updateSelfRelated()
*/
class BallObject {
private:
    //! M_pos 的校验计数阈值
    // 中文：M_pos 的校验计数阈值
    static int S_pos_count_thr;
    //! M_rpos 的校验计数阈值
    // 中文：M_rpos 的校验计数阈值
    static int S_rpos_count_thr;
    //! M_vel 的校验计数阈值
    // 中文：M_vel 的校验计数阈值
    static int S_vel_count_thr;

    static const std::size_t MAX_RECORD; //!< 最大记录条数
    // 中文：< 最大记录条数

public:
    /*!
      \brief internal state representation
     */
    struct State {
        Vector2D pos_; //!< 估计的全局位置
        // 中文：< 估计的全局位置
        Vector2D pos_error_; //!< 全局位置的估计误差
        // 中文：< 全局位置的估计误差
        int pos_count_; //!< 精度计数，通常为自上次观测以来的周期数
        // 中文：< 精度计数，通常为自上次观测以来的周期数

        Vector2D rpos_; //!< 估计的相对位置
        // 中文：< 估计的相对位置
        Vector2D rpos_error_; //!< 相对位置的估计误差
        // 中文：< 相对位置的估计误差
        int rpos_count_; //!< 精度计数，通常为自上次观测以来的周期数
        // 中文：< 精度计数，通常为自上次观测以来的周期数

        Vector2D seen_pos_; //!< 视觉观测到的全局位置
        // 中文：< 视觉观测到的全局位置
        Vector2D seen_rpos_; //!< 视觉观测到的相对位置
        // 中文：< 视觉观测到的相对位置
        int seen_pos_count_; //!< 精度计数，自上次视觉更新以来的周期数
        // 中文：< 精度计数，自上次视觉更新以来的周期数

        Vector2D heard_pos_; //!< 听觉听到的全局位置
        // 中文：< 听觉听到的全局位置
        int heard_pos_count_; //!< 精度计数，自上次听觉更新以来的周期数
        // 中文：< 精度计数，自上次听觉更新以来的周期数

        Vector2D vel_; //!< 估计的速度
        // 中文：< 估计的速度
        Vector2D vel_error_; //!< 速度的估计误差
        // 中文：< 速度的估计误差
        int vel_count_; //!< 精度计数，通常为自上次观测以来的周期数
        // 中文：< 精度计数，通常为自上次观测以来的周期数

        Vector2D seen_vel_; //!< 视觉观测到的速度
        // 中文：< 视觉观测到的速度
        int seen_vel_count_; //!< 精度计数，自上次视觉更新以来的周期数
        // 中文：< 精度计数，自上次视觉更新以来的周期数

        Vector2D heard_vel_; //!< 听觉听到的速度
        // 中文：< 听觉听到的速度
        int heard_vel_count_; //!< 精度计数，自上次听觉更新以来的周期数
        // 中文：< 精度计数，自上次听觉更新以来的周期数

        int lost_count_; //!< 球丢失以来的周期数
        // 中文：< 球丢失以来的周期数

        int ghost_count_; //!< 幽灵球标志
        // 中文：< 幽灵球标志

        /*!
          \brief 初始化所有成员变量
         */
        State();
    };

private:

    //! 当前状态
    // 中文：当前状态
    State M_state;

    std::deque< State > M_state_record;

    //! 距自身的估计距离
    // 中文：距自身的估计距离
    double M_dist_from_self;
    //! 相对自身的估计全局角度
    // 中文：相对自身的估计全局角度
    AngleDeg M_angle_from_self;

    //! 上一周期的相对位置，仅在校验内部更新时刷新
    // 中文：上一周期的相对位置，仅在校验内部更新时刷新
    Vector2D M_rpos_prev;


    // 不使用
    // 中文：不使用
    BallObject( const BallObject & ball );
    BallObject & operator=( const BallObject & ball );

public:
    /*!
      \brief 构造函数，初始化成员变量
    */
    BallObject();

    /*!
      \brief 设置各项精度计数阈值
      \param pos_thr M_pos 的阈值
      \param rpos_thr M_rpos 的阈值
      \param vel_thr M_vel 的阈值
    */
    static
    void set_count_thr( const int pos_thr,
                        const int rpos_thr,
                        const int vel_thr );

    /*!
      \brief 获取当前状态
      \return 状态对象的常量引用
     */
    const
    State & state() const
      {
          return M_state;
      }

    /*!
      \brief 获取状态历史记录容器
      \return 状态容器的常量引用
     */
    const
    std::deque< State > & stateRecord() const
      {
          return M_state_record;
      }

    /*!
      \brief 获取距自身的估计距离
      \return 距离值
    */
    const
    double & distFromSelf() const
      {
          return M_dist_from_self;
      }
    /*!
      \brief 获取相对自身的估计全局角度
      \return 角度对象的常量引用
    */
    const
    AngleDeg & angleFromSelf() const
      {
          return M_angle_from_self;
      }

    /*!
      \brief 获取估计的全局坐标
      \return 点对象的常量引用
    */
    const
    Vector2D & pos() const
      {
          return M_state.pos_;
      }

    /*!
      \brief 获取全局坐标的估计误差
      \return 向量对象的常量引用
    */
    const
    Vector2D & posError() const
      {
          return M_state.pos_error_;
      }

    /*!
      \brief 获取全局位置的精度计数
      \return 自上次观测以来的周期数
    */
    int posCount() const
      {
          return M_state.pos_count_;
      }

    /*!
      \brief 获取相对自身的估计位置
      \return 点对象的常量引用
    */
    const
    Vector2D & rpos() const
      {
          return M_state.rpos_;
      }

    /*!
      \brief 获取相对坐标的估计误差
      \return 向量对象的常量引用
    */
    const
    Vector2D & rposError() const
      {
          return M_state.rpos_error_;
      }

    /*!
      \brief 获取相对位置的精度计数
      \return 自上次观测以来的周期数
    */
    int rposCount() const
      {
          return M_state.rpos_count_;
      }

    /*!
      \brief 获取上一周期的相对位置
      \return 点对象的常量引用
    */
    const
    Vector2D & rposPrev() const
      {
          return M_rpos_prev;
      }

    /*!
      \brief 获取最近一次视觉观测到的位置
      \return 点对象的常量引用
     */
    const
    Vector2D & seenPos() const
      {
          return M_state.seen_pos_;
      }

    /*!
      \brief 获取自上次观测以来的周期数
      \return 自上次观测以来的计数
    */
    int seenPosCount() const
      {
          return M_state.seen_pos_count_;
      }

    /*!
      \brief 获取最近一次视觉观测到的相对位置
      \return 该变量的常量引用
     */
    const
    Vector2D & seenRPos() const
      {
          return M_state.seen_rpos_;
      }

    /*!
      \brief 获取最近一次听觉听到的位置
      \return 点对象的常量引用
     */
    const
    Vector2D & heardPos() const
      {
          return M_state.heard_pos_;
      }

    /*!
      \brief 获取自上次观测以来的周期数
      \return 自上次观测以来的计数
    */
    int heardPosCount() const
      {
          return M_state.heard_pos_count_;
      }

    /*!
      \brief 获取估计的速度
      \return 向量对象的常量引用
    */
    const
    Vector2D & vel() const
      {
          return M_state.vel_;
      }

    /*!
      \brief 获取速度的估计误差
      \return 向量对象的常量引用
    */
    const
    Vector2D & velError() const
      {
          return M_state.vel_error_;
      }

    /*!
      \brief 获取速度的精度计数
      \return 自上次观测以来的周期数
    */
    int velCount() const
      {
          return M_state.vel_count_;
      }
    /*!
      \brief 获取最近一次视觉观测到的速度
      \return 点对象的常量引用
     */
    const
    Vector2D & seenVel() const
      {
          return M_state.seen_vel_;
      }

    /*!
      \brief 获取自上次观测到速度以来的周期数
      \return 自上次观测到速度以来的计数
    */
    int seenVelCount() const
      {
          return M_state.seen_vel_count_;
      }

    /*!
      \brief 获取球丢失以来的计数
      \return 自上次观测以来的周期数
    */
    int lostCount() const
      {
          return M_state.lost_count_;
      }

    /*!
      \brief 校验全局位置的精度
      \return 若位置精度足够则返回 true
    */
    bool posValid() const
      {
          return M_state.pos_count_ < S_pos_count_thr;
      }

    /*!
      \brief 校验相对位置的精度
      \return 若相对位置精度足够则返回 true
    */
    bool rposValid() const
      {
          return M_state.rpos_count_ < S_rpos_count_thr;
      }

    /*!
      \brief 校验速度的精度
      \return 若速度精度足够则返回 true
    */
    bool velValid() const
      {
          return M_state.vel_count_ < S_vel_count_thr;
      }

    /*!
      \brief 清空所有置信度数值并设置幽灵球时间
      \param current 当前比赛时刻
    */
    void setGhost( const GameTime & current );

    /*!
      \brief 仅依据内部信息更新状态
      \param act ActionEffector 的常量引用
      \param game_mode 裁判信息的常量引用
      \param current 当前比赛时刻
    */
    void update( const ActionEffector & act,
                 const GameMode & game_mode,
                 const GameTime & current );

    /*!
      \brief 依据全状态（fullstate）信息更新状态
      \param pos fullstate 信息中无误差的位置
      \param vel fullstate 信息中无误差的速度
      \param self_pos 自身全局位置
     */
    void updateByFullstate( const Vector2D & pos,
                            const Vector2D & vel,
                            const Vector2D & self_pos );
private:
    /*!
      \brief 施加风力影响

      该方法只在 update() 中被调用
    */
    void updateWindEffect();

public:
    /*!
      \brief 施加碰撞效果
      \param pos 新的全局位置
      \param pos_count 精度计数器
      \param rpos 新的相对位置
      \param rpos_count 精度计数器
      \param vel 新的速度
      \param vel_count 精度计数器

      该方法在碰撞估算时被调用
    */
    void updateByCollision( const Vector2D & pos,
                            const int pos_count,
                            const Vector2D & rpos,
                            const int rpos_count,
                            const Vector2D & vel,
                            const int vel_count );

    /*!
      \brief 依据视觉信息更新相对位置
      \param rpos 观测到的相对位置
      \param rpos_err 相对位置的估计误差
    */
    void updateOnlyRelativePos( const Vector2D & rpos,
                                const Vector2D & rpos_err );

    /*!
      \brief 依据视觉信息更新速度
      \param vel 估计的速度
      \param vel_err 速度的估计误差
      \param vel_count 速度的新精度值
    */
    void updateOnlyVel( const Vector2D & vel,
                        const Vector2D & vel_err,
                        const int vel_count );

    /*!
      \brief 依据对方控球效果进行更新
     */
    void setOpponentControlEffect();

    /*!
      \brief 依据视觉信息更新位置（不包含速度）
      \param pos 估计的全局位置
      \param pos_err 全局位置的估计误差
      \param pos_count 全局位置的新精度值，通常与自身位置精度相同
      \param rpos 估计的相对位置
      \param rpos_err 相对位置的估计误差
    */
    void updatePos( const Vector2D & pos,
                    const Vector2D & pos_err,
                    const int pos_count,
                    const Vector2D & rpos,
                    const Vector2D & rpos_err );

    /*!
      \brief 依据视觉信息更新全部状态
      \param pos 估计的全局位置
      \param pos_err 全局位置的估计误差
      \param pos_count 全局位置的新精度值，通常与自身位置精度相同
      \param rpos 估计的相对位置
      \param rpos_err 相对位置的估计误差
      \param vel 估计的速度
      \param vel_err 速度的估计误差
      \param vel_count 速度的新精度值
    */
    void updateAll( const Vector2D & pos,
                    const Vector2D & pos_err,
                    const int pos_count,
                    const Vector2D & rpos,
                    const Vector2D & rpos_err,
                    const Vector2D & vel,
                    const Vector2D & vel_err,
                    const int vel_count );

    /*!
      \brief 利用听到的信息更新球的状态
      \param act ActionEffector 实例的常量引用
      \param sender_to_ball_dist 消息发送者到球的距离
      \param heard_pos 听到的位置
      \param heard_vel 听到的速度

      该方法在决策前被调用。
    */
    void updateByHear( const ActionEffector & act,
                       const double & sender_to_ball_dist,
                       const Vector2D & heard_pos,
                       const Vector2D & heard_vel );

    /*!
      \brief 更新与自身相关的信息
      \param self 自身对象的常量引用

      该方法在决策前被调用。
    */
    void updateSelfRelated( const SelfObject & self );

    /*!
      \brief 更新历史记录数据
     */
    void updateRecord();
    // ------------------------------------------
    // 工具方法
    // 中文：工具方法


    /*!
      \brief 获取历史记录中的状态
      \param history_index 期望的索引，0 表示当前，1 表示上一周期数据
      \return 状态指针，若没有匹配数据则返回 NULL。
     */
    const State * getState( const size_t history_index ) const;

    /*!
      \brief 模板方法，判断球是否位于指定区域内
      \param region 模板区域，REGION 必须提供 contains() 方法
      \return 若区域包含球的位置则返回 true
    */
    template < typename REGION >
    bool isWithin( const REGION & region ) const
      {
          return region.contains( this->pos() );
      }

    // 惯性运动计算器
    // 中文：惯性运动计算器

    /*!
      \brief 估算位移向量
      \param cycle 该方法估算球经过该步数后的位移
      \return 估计的位移向量
    */
    Vector2D inertiaTravel( const int cycle ) const;

    /*!
      \brief 估算可达点
      \param cycle 该方法估算球经过该步数后的位置
      \return 估计的点向量
    */
    Vector2D inertiaPoint( const int cycle ) const;


    /*!
      \brief 估算最终可达点
      \return 估计的点
    */
    Vector2D inertiaFinalPoint() const;

    /*!
      \brief 估算最终可达点
      \return 估计的点向量
    */
    static
    double calc_travel_step( const double & distance,
                             const double & first_speed );
};

}

#endif
