// -*-c++-*-

/*!
  \file strict_check_pass_generator.h
  \brief strict checked pass course generator Header File
*/

/*
 *Copyright:

 Copyright (C) Hidehisa AKIYAMA

 This code is free software; you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation; either version 3, or (at your option)
 any later version.

 This code is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.

 You should have received a copy of the GNU General Public License
 along with this code; see the file COPYING.  If not, write to
 the Free Software Foundation, 675 Mass Ave, Cambridge, MA 02139, USA.

 *EndCopyright:
 */

/*
 *本文件作用：定义 StrictCheckPassGenerator（严格校验传球生成器，单例）。在需要向前传球时，
 *           枚举直传（direct）、领传（leading）、穿透球（through）三类传球协同动作候选，
 *           并对每条路线做"严格"的对手拦截校验。
 *所属子系统：chain_action 动作链决策系统（具体动作生成器层）。
 *关键类/结构：
 *  - StrictCheckPassGenerator：单例；持有 M_update_time、M_total_count、M_pass_type、
 *    M_passer（传球者）、M_start_time、M_first_point（首球点）、接球候选
 *    M_receiver_candidates、对手 M_opponents、各类路线计数（M_direct_size 等）、
 *    M_courses（候选容器）。
 *  - Receiver：接球者候选快照（位置/速度/惯性位置/速度/惩罚距离与步数/相对球角度）。
 *  - Opponent：防守对手快照（位置/速度/速度/奖励距离）。
 *关键设计点：
 *  - 所有场上信息来自本机 WorldModel（wm，来自本地感知），严禁 Ball::i()/WorldModel::i()
 *    等全局单例。
 *  - 通过 updatePasser/Receivers/Opponents 用本地 wm 刷新态势，createDirectPass/
 *    LeadingPass/ThroughPass 构造三类路线，createPassCommon 统一计算首拍参数；
 *    predictReceiver(s)/OpponentsReachStep 评估可达性以筛除被拦截路线。
 *  - courses() 首次调用时触发 generate() 并缓存 M_courses。
 */

/////////////////////////////////////////////////////////////////////

#ifndef STRICT_CHECK_PASS_GENERATOR_H
#define STRICT_CHECK_PASS_GENERATOR_H

#include "cooperative_action.h"

#include <rcsc/player/abstract_player_object.h>
#include <rcsc/geom/vector_2d.h>
#include <rcsc/game_time.h>

#include <vector>

namespace rcsc {
class PlayerObject;
class WorldModel;
}

/*!
  \class StrictCheckPassGenerator
  \brief 严格校验传球生成器：枚举直传/领传/穿透球并校验拦截风险
 */
class StrictCheckPassGenerator {
public:

    /*!
      \struct Receiver
      \brief 接球者候选快照：记录其位置/速度及相对传球的几何与惩罚信息
     */
    struct Receiver {
        const rcsc::AbstractPlayerObject * player_;
        //!< !< Corresponding abstract-player object (from local wm)
        //!< 中文：对应的抽象球员对象（来自本地 wm）
        rcsc::Vector2D pos_;
        //!< !< current position
        //!< 中文：当前位置
        rcsc::Vector2D vel_;
        //!< !< current velocity vector
        //!< 中文：当前速度向量
        rcsc::Vector2D inertia_pos_;
        //!< !< inertial position extrapolated from current velocity
        //!< 中文：按当前速度推算的惯性位置
        double speed_;
        //!< !< current speed (magnitude)
        //!< 中文：当前速度大小
        double penalty_distance_;
        //!< !< Penalty distance from facing/distance etc.
        //!< 中文：因朝向/距离等带来的惩罚距离
        int penalty_step_;
        //!< !< Penalty steps from turning etc.
        //!< 中文：因转身等带来的惩罚步数
        rcsc::AngleDeg angle_from_ball_;
        //!< !< view angle relative to ball (for evaluating receiving angle)
        //!< 中文：相对球的视角（用于评估接球角度）
    private:
        Receiver();
        //!< !< unused (default construction disabled; must use parameterized constructor)
        //!< 中文：未使用（禁用默认构造，必须通过带参构造函数创建）
    public:
        // ! Construct receiver snapshot from an abstract player object and the first-touch point
        // 中文：! 由抽象球员对象与首球点构造接球者快照
        Receiver( const rcsc::AbstractPlayerObject * p,
                  const rcsc::Vector2D & first_ball_pos );
    };

    typedef std::vector< Receiver > ReceiverCont;
    //!< !< receiver candidate container type
    //!< 中文：接球者候选容器类型

    /*!
      \struct Opponent
      \brief 防守对手快照：记录其位置/速度及用于评估的奖励距离
     */
    struct Opponent {
        const rcsc::AbstractPlayerObject * player_;
        //!< !< Corresponding abstract-player object (from local wm)
        //!< 中文：对应的抽象球员对象（来自本地 wm）
        rcsc::Vector2D pos_;
        //!< !< current position
        //!< 中文：当前位置
        rcsc::Vector2D vel_;
        //!< !< current velocity vector
        //!< 中文：当前速度向量
        double speed_;
        //!< !< current speed (magnitude)
        //!< 中文：当前速度大小
        double bonus_distance_;
        //!< !< Reward distance by position (closer to the pass route = more dangerous)
        //!< 中文：因位置带来的奖励距离（越靠近传球路线越危险）
    private:
        Opponent();
        //!< !< unused (default construction disabled; must use parameterized constructor)
        //!< 中文：未使用（禁用默认构造，必须通过带参构造函数创建）
    public:
        // ! Construct defending-opponent snapshot from an abstract player object
        // 中文：! 由抽象球员对象构造防守对手快照
        explicit
        Opponent( const rcsc::AbstractPlayerObject * p );
    };

    typedef std::vector< Opponent > OpponentCont;
    //!< !< defending opponent container type
    //!< 中文：防守对手容器类型

private:

    rcsc::GameTime M_update_time;
    //!< !< Last generate() update time (lazy-generation check)
    //!< 中文：上次 generate() 的更新时间（惰性生成判断）
    int M_total_count;
    //!< !< number of generated pass candidates
    //!< 中文：已生成的候选传球计数
    char M_pass_type;
    //!< !< current pass type flag
    //!< 中文：当前传球类型标记

    const rcsc::AbstractPlayerObject * M_passer;
    //!< !< Estimated passer (from local wm)
    //!< 中文：估计的传球者（来自本地 wm）
    rcsc::GameTime M_start_time;
    //!< !< Pass action start time
    //!< 中文：传球动作起始时间
    rcsc::Vector2D M_first_point;
    //!< !< ball first-touch point
    //!< 中文：球初次触球点

    ReceiverCont M_receiver_candidates;
    //!< !< receiver candidate container
    //!< 中文：接球者候选容器
    OpponentCont M_opponents;
    //!< !< defending opponent container
    //!< 中文：防守对手容器

    int M_direct_size;
    //!< !< number of direct-pass candidates
    //!< 中文：直传候选数量
    int M_leading_size;
    //!< !< number of lead-pass candidates
    //!< 中文：领传候选数量
    int M_through_size;
    //!< !< number of through-ball candidates
    //!< 中文：穿透球候选数量
    std::vector< CooperativeAction::Ptr > M_courses;
    //!< !< Pass candidate routes (cooperative actions) container
    //!< 中文：传球候选路线（协同动作）容器


    // private ctor, singleton use only
    // 中文：私有构造函数，仅供单例使用
    StrictCheckPassGenerator();

    // Unused (copy/assignment disabled to ensure singleton uniqueness)
    // 中文：未使用（禁用拷贝与赋值，确保单例唯一）
    StrictCheckPassGenerator( const StrictCheckPassGenerator & );
    StrictCheckPassGenerator & operator=( const StrictCheckPassGenerator & );

public:

    // ! Get singleton (strictly validated pass generator)
    // 中文：! 获取单例（严格校验传球生成器）
    static
    StrictCheckPassGenerator & instance();

    // ! regenerate all pass candidate routes from local wm
    // 中文：! 以本地 wm 重新生成所有传球候选路线
    void generate( const rcsc::WorldModel & wm );

    // ! lazily generate and return pass candidate route container (read-only)
    // 中文：! 惰性生成并在生成后返回传球候选路线容器（只读）
    const std::vector< CooperativeAction::Ptr > & courses( const rcsc::WorldModel & wm )
      {
          generate( wm );
          return M_courses;
      }

private:

    // ! clear last candidate routes and counts
    // 中文：! 清空上次的候选路线与计数
    void clear();

    /*!
      \brief 估计传球者球员并将其设为 M_passer。
      \param wm 本地世界模型（来自本机感知）
     */
    void updatePasser( const rcsc::WorldModel & wm );

    // ! update receiver candidates from local wm
    // 中文：! 根据本地 wm 更新接球者候选
    void updateReceivers( const rcsc::WorldModel & wm );
    // ! update defended opponents set from local wm
    // 中文：! 根据本地 wm 更新防守对手集合
    void updateOpponents( const rcsc::WorldModel & wm );

    // ! enumerate and build all pass candidate routes (calls three create*Pass)
    // 中文：! 枚举并构造所有传球候选路线（调用三类 create*Pass）
    void createCourses( const rcsc::WorldModel & wm );

    // ! build a direct pass candidate for the given receiver
    // 中文：! 为指定接球者构造一条直传（direct pass）候选
    void createDirectPass( const rcsc::WorldModel & wm ,
                           const Receiver & receiver );
    // ! build a leading pass candidate (ahead of receiver movement) for the given receiver
    // 中文：! 为指定接球者构造一条领传（leading pass，传到其跑动前方）候选
    void createLeadingPass( const rcsc::WorldModel & wm ,
                            const Receiver & receiver );

    // ! build a through pass candidate (behind defense) for the given receiver
    // 中文：! 为指定接球者构造一条穿透球（through pass，越过防线）候选
    void createThroughPass( const rcsc::WorldModel & wm ,
                            const Receiver & receiver );

    // ! Build a pass candidate: compute first-kick ball-speed/angle range and receive point
    // 中文：! 统一构造一条传球候选：计算首拍球速/角度范围与接球点等参数
    void createPassCommon( const rcsc::WorldModel & wm,
                           const Receiver & receiver,
                           const rcsc::Vector2D & receive_point,
                           const int min_step,
                           const int max_step,
                           const double & min_first_ball_speed,
                           const double & max_first_ball_speed,
                           const double & min_receive_ball_speed,
                           const double & max_receive_ball_speed,
                           const double & ball_move_dist,
                           const rcsc::AngleDeg & ball_move_angle,
                           const char * description );

    // ! Return the receiver number nearest to a given point
    // 中文：! 返回距离给定点最近的接球者号码
    int getNearestReceiverUnum( const rcsc::Vector2D & pos );

    // ! Predict steps for the receiver to reach a given point (use_penalty flags whether to count penalty steps)
    // 中文：! 预测接球者到达给定点所需步数（use_penalty 表示是否计入惩罚步数）
    int predictReceiverReachStep( const Receiver & receiver,
                                  const rcsc::Vector2D & pos,
                                  const bool use_penalty );

    // ! Predict the earliest opponent to reach the pass route (min steps), returning the first-reached opponent pointer
    // 中文：! 预测所有对手中最先到达传球路线的步数（取最小），并输出最先到达的对手指针
    int predictOpponentsReachStep( const rcsc::WorldModel & wm,
                                   const rcsc::Vector2D & first_ball_pos,
                                   const double & first_ball_speed,
                                   const rcsc::AngleDeg & ball_move_angle,
                                   const rcsc::Vector2D & receive_point,
                                   const int max_cycle,
                                   const rcsc::AbstractPlayerObject ** opponent );
    // ! Predict steps for a single opponent to reach a given pass route (max_cycle as search limit)
    // 中文：! 预测单个对手到达给定传球路线所需步数（max_cycle 为搜索上限）
    int predictOpponentReachStep( const rcsc::WorldModel & wm,
                                  const Opponent & opponent,
                                  const rcsc::Vector2D & first_ball_pos,
                                  const rcsc::Vector2D & first_ball_vel,
                                  const rcsc::AngleDeg & ball_move_angle,
                                  const rcsc::Vector2D & receive_point,
                                  const int max_cycle );
};

#endif
