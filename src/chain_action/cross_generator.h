// -*-c++-*-

/*!
  \file cross_generator.h
  \brief cross pass generator Header File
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
 *本文件作用：定义 CrossGenerator（传中动作生成器，单例）。在边路或禁区附近、无法直接直塞
 *           时，向门前送出高质量"传中球"的协同动作（CooperativeAction::Pass）候选路线。
 *所属子系统：chain_action 动作链决策系统（具体动作生成器层）。
 *关键类：CrossGenerator——单例；持有 M_total_count（计数）、M_passer（传球者）、
 *           M_first_point（首球点）、M_receiver_candidates（接球候选）、M_opponents
 *           （防守对手）、M_courses（传中候选容器）。
 *关键设计点：
 *  - 所有场上信息来自本机 WorldModel（wm，来自本地感知），严禁 Ball::i()/WorldModel::i()
 *    等全局单例。
 *  - 通过 updatePasser/Receivers/Opponents 用本地 wm 刷新态势，createCourses/createCross
 *    枚举传中路线，checkOpponent 结合 getMinimumAngleWidth 评估传球走廊是否会被封堵。
 *  - courses() 首次调用时触发 generate() 并缓存 M_courses。
 */

/////////////////////////////////////////////////////////////////////

#ifndef CROSS_GENERATOR_H
#define CROSS_GENERATOR_H

#include "pass.h"

#include <rcsc/player/abstract_player_object.h>
#include <rcsc/geom/vector_2d.h>
#include <rcsc/game_time.h>

#include <vector>

namespace rcsc {
class PlayerObject;
class WorldModel;
}


/*!
  \class CrossGenerator
  \brief 传中（cross）动作生成器：在边路/禁区附近向门前送出高质量传中球
 */
class CrossGenerator {
private:
    int M_total_count;
    //!< !< number of generated cross candidate routes
    //!< 中文：已生成的候选传中路线计数

    const rcsc::AbstractPlayerObject * M_passer;
    //!< !< Estimated passer (from local wm)
    //!< 中文：估计的传球者（来自本地 wm）
    rcsc::Vector2D M_first_point;
    //!< !< ball first-touch point
    //!< 中文：球初次触球点

    rcsc::AbstractPlayerCont M_receiver_candidates;
    //!< !< receiver candidates (from local wm)
    //!< 中文：接球者候选（来自本地 wm）
    rcsc::AbstractPlayerCont M_opponents;
    //!< !< set of defending opponents (from local wm)
    //!< 中文：防守对手集合（来自本地 wm）

    std::vector< CooperativeAction::Ptr > M_courses;
    //!< !< Crossing candidate routes (cooperative actions) container
    //!< 中文：传中候选路线（协同动作）容器


    // private ctor, singleton use only
    // 中文：私有构造函数，仅供单例使用
    CrossGenerator();

    // Unused (copy/assignment disabled to ensure singleton uniqueness)
    // 中文：未使用（禁用拷贝与赋值，确保单例唯一）
    CrossGenerator( const CrossGenerator & );
    CrossGenerator & operator=( const CrossGenerator & );

public:

    // ! Get singleton (crossing generator)
    // 中文：! 获取单例（传中生成器）
    static
    CrossGenerator & instance();

    // ! regenerate all cross candidate routes from local wm
    // 中文：! 以本地 wm 重新生成所有传中候选路线
    void generate( const rcsc::WorldModel & wm );

    // ! lazily generate and return cross candidate route container (read-only)
    // 中文：! 惰性生成并在生成后返回传中候选路线容器（只读）
    const std::vector< CooperativeAction::Ptr > & courses( const rcsc::WorldModel & wm )
      {
          generate( wm );
          return M_courses;
      }

private:

    // ! clear last candidate routes and counts
    // 中文：! 清空上次的候选路线与计数
    void clear();

    // ! update (estimate) passer from local wm
    // 中文：! 根据本地 wm 更新（估计）传球者
    void updatePasser( const rcsc::WorldModel & wm );
    // ! update receiver candidates from local wm
    // 中文：! 根据本地 wm 更新接球者候选
    void updateReceivers( const rcsc::WorldModel & wm );
    // ! update defended opponents set from local wm
    // 中文：! 根据本地 wm 更新防守对手集合
    void updateOpponents( const rcsc::WorldModel & wm );

    // ! enumerate and build all cross candidate routes
    // 中文：! 枚举并构造所有传中候选路线
    void createCourses( const rcsc::WorldModel & wm );
    // ! build a cross route for the given receiver
    // 中文：! 为指定接球者构造一条传中路线
    void createCross( const rcsc::WorldModel & wm,
                      const rcsc::AbstractPlayerObject * receiver );

    // ! check whether any opponent can intercept this pass route (max_cycle = search limit)
    // 中文：! 检查该传中路线上是否有对手能拦截（max_cycle 为搜索上限）
    bool checkOpponent( const rcsc::Vector2D & first_ball_pos,
                        const rcsc::AbstractPlayerObject * receiver,
                        const rcsc::Vector2D & receive_pos,
                        const double & first_ball_speed,
                        const rcsc::AngleDeg & ball_move_angle,
                        const int max_cycle );

    // ! Compute the minimum angle width needed for the target direction (to evaluate pass-corridor blockage)
    // 中文：! 计算目标方向所需的最小角度宽度（用于评估传球走廊是否被封堵）
    double getMinimumAngleWidth( const double & target_dist,
                                 const rcsc::AngleDeg & target_angle );

};

#endif
