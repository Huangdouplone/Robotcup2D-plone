// -*-c++-*-

/*!
  \file short_dribble_generator.h
  \brief short step dribble course generator Header File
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
 *本文件作用：定义 ShortDribbleGenerator（短距带球生成器，单例）。在需要贴地短带摆脱或保持
 *           控球时，枚举若干"短步带球"协同动作（CooperativeAction::Dribble）候选路线。
 *所属子系统：chain_action 动作链决策系统（具体动作生成器层）。
 *关键类：ShortDribbleGenerator——单例；持有 M_update_time、M_total_count、M_first_ball_pos
 *           （首球位置）、M_first_ball_vel（首球速度）、M_queued_action_time/M_queued_action
 *           （排队动作）、M_courses（带球候选容器）。
 *关键设计点：
 *  - 所有场上信息来自本机 WorldModel（wm，来自本地感知），严禁 Ball::i()/WorldModel::i()
 *    等全局单例。
 *  - simulateDashes/simulateKickTurnsDashes 模拟不同动作组合后的自身与球位置，createSelfCache
 *    预计算可达位置，checkOpponent 判断带球路线上是否会被断球；setQueuedAction 允许上层
 *    预先排队一个待执行动作。
 *  - courses() 首次调用时触发 generate() 并缓存 M_courses。
 */

/////////////////////////////////////////////////////////////////////

#ifndef SHORT_DRIBBLE_GENERATOR_H
#define SHORT_DRIBBLE_GENERATOR_H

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
  \class ShortDribbleGenerator
  \brief 短距带球（short dribble）生成器：枚举短步带球候选路线
 */
class ShortDribbleGenerator {
private:

    rcsc::GameTime M_update_time;
    //!< !< Last generate() update time (lazy-generation check)
    //!< 中文：上次 generate() 的更新时间（惰性生成判断）
    int M_total_count;
    //!< !< number of generated dribble candidates
    //!< 中文：已生成的候选带球计数

    rcsc::Vector2D M_first_ball_pos;
    //!< !< ball position at first touch (kick)
    //!< 中文：首次触球（踢球）时球的位置
    rcsc::Vector2D M_first_ball_vel;
    //!< !< ball velocity vector after first kick
    //!< 中文：首拍球速度向量

    rcsc::GameTime M_queued_action_time;
    //!< !< scheduled time of queued action
    //!< 中文：排队动作的设定时间
    CooperativeAction::Ptr M_queued_action;
    //!< !< Pre-queued pending action from the upper layer
    //!< 中文：上层预先排队的待执行动作

    std::vector< CooperativeAction::Ptr > M_courses;
    //!< !< container of short dribble candidate routes (cooperative action)
    //!< 中文：短距带球候选路线（协同动作）容器

    // private ctor, singleton use only
    // 中文：私有构造函数，仅供单例使用
    ShortDribbleGenerator();

    // Unused (copy/assignment disabled to ensure singleton uniqueness)
    // 中文：未使用（禁用拷贝与赋值，确保单例唯一）
    ShortDribbleGenerator( const ShortDribbleGenerator & );
    ShortDribbleGenerator & operator=( const ShortDribbleGenerator & );
public:

    // ! Get singleton (short-dribble generator)
    // 中文：! 获取单例（短距带球生成器）
    static
    ShortDribbleGenerator & instance();

    // ! regenerate all short-dribble candidate routes from local wm
    // 中文：! 以本地 wm 重新生成所有短距带球候选路线
    void generate( const rcsc::WorldModel & wm );

    // ! A dribble action pre-queued by the upper layer (wm validates timing)
    // 中文：! 由上层预先排队一个待执行的带球动作（wm 用于校验时间）
    void setQueuedAction( const rcsc::WorldModel & wm,
                          CooperativeAction::Ptr action );

    // ! lazily generate and return short-dribble candidate route container (read-only)
    // 中文：! 惰性生成并在生成后返回短距带球候选路线容器（只读）
    const std::vector< CooperativeAction::Ptr > & courses( const rcsc::WorldModel & wm )
      {
          generate( wm );
          return M_courses;
      }

private:

    // ! clear last candidate routes and counts
    // 中文：! 清空上次的候选路线与计数
    void clear();

    // ! enumerate and build all short-dribble candidate routes
    // 中文：! 枚举并构造所有短距带球候选路线
    void createCourses( const rcsc::WorldModel & wm );

    // ! simulate own and ball positions using dashes only
    // 中文：! 模拟仅用冲刺（dash）组合后的自身与球位置
    void simulateDashes( const rcsc::WorldModel & wm );

    // ! simulate own and ball positions after kick+turn+dash combo (given dash direction and turn count)
    // 中文：! 模拟"踢球+转身+冲刺"组合后的自身与球位置（按给定冲刺方向与转身数）
    void simulateKickTurnsDashes( const rcsc::WorldModel & wm,
                                  const rcsc::AngleDeg & dash_angle,
                                  const int n_turn );

    // ! Precompute the reachable-position cache for self after several cycles under a given dash direction and n_turn/n_dash combo
    // 中文：! 预计算在给定冲刺方向与 n_turn/n_dash 组合下，自身若干周期后的可达位置缓存
    void createSelfCache( const rcsc::WorldModel & wm,
                          const rcsc::AngleDeg & dash_angle,
                          const int n_turn,
                          const int n_dash,
                          std::vector< rcsc::Vector2D > & self_cache );

    // ! check whether opponents can intercept along the dribble route to ball_trap_pos under wm (dribble_step = dribble steps)
    // 中文：! 判断在 wm 下，带球至 ball_trap_pos 的路线上是否会被对手断球（dribble_step 为带球步数）
    bool checkOpponent( const rcsc::WorldModel & wm,
                        const rcsc::Vector2D & ball_trap_pos,
                        const int dribble_step );
};

#endif
