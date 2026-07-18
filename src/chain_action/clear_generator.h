// -*-c++-*-

/*!
  \file clear_generator.h
  \brief clear kick generator Header File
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
 *本文件作用：定义 ClearGenerator（大脚解围动作生成器，单例）。在被迫解围或无法向前组织时，
 *           枚举若干"把球大脚踢向安全区域"的协同动作（CooperativeAction::Clear）候选路线。
 *所属子系统：chain_action 动作链决策系统（具体动作生成器层）。
 *关键类：ClearGenerator——单例；持有 M_update_time（上次更新时间）、M_total_count
 *           （生成计数）、M_courses（解围候选路线容器）；提供 generate(wm) 与 courses(wm)
 *           （惰性生成并取候选）。
 *关键设计点：
 *  - 所有场上信息来自本机 WorldModel（wm，来自本地感知），严禁 Ball::i()/WorldModel::i()
 *    等全局单例。
 *  - 通过 createCourses 枚举候选，并用 predictOpponent(s)ReachStep 预测对手到达步数以
 *    筛除会被截断的路线；courses() 首次调用时触发 generate() 并缓存 M_courses。
 *  - 注：本文件头文件保护宏沿用 "#ifndef CROSS_GENERATOR_H"（与文件名不符，疑似上游遗留
 *    笔误）；遵守"不改代码"铁律，此处保持原样未修改。
 */

/////////////////////////////////////////////////////////////////////

#ifndef CROSS_GENERATOR_H
#define CROSS_GENERATOR_H

#include "cooperative_action.h"

#include <rcsc/geom/vector_2d.h>
#include <rcsc/game_time.h>

#include <vector>

namespace rcsc {
class AbstractPlayerObject;
class PlayerObject;
class WorldModel;
}


/*!
  \class ClearGenerator
  \brief 大脚解围（clear）动作生成器：枚举安全的 forced-clear 候选路线
 */
class ClearGenerator {
private:

    rcsc::GameTime M_update_time;
    //!< !< Last generate() update time (used for lazy-generation check)
    //!< 中文：上次 generate() 的更新时间（用于惰性生成判断）
    int M_total_count;
    //!< !< number of generated candidate routes
    //!< 中文：已生成的候选路线计数

    std::vector< CooperativeAction::Ptr > M_courses;
    //!< !< container of clearance candidate routes (cooperative action)
    //!< 中文：解围候选路线（协同动作）容器


    // private ctor, singleton use only
    // 中文：私有构造函数，仅供单例使用
    ClearGenerator();

    // Unused (copy/assignment disabled to ensure singleton uniqueness)
    // 中文：未使用（禁用拷贝与赋值，确保单例唯一）
    ClearGenerator( const ClearGenerator & );
    ClearGenerator & operator=( const ClearGenerator & );

public:

    // ! Get singleton (clearance-kick generator)
    // 中文：! 获取单例（大脚解围生成器）
    static
    ClearGenerator & instance();

    // ! regenerate all clear candidate routes from local wm
    // 中文：! 以本地 wm 重新生成所有解围候选路线
    void generate( const rcsc::WorldModel & wm );

    // ! lazily generate and return clear candidate route container (read-only)
    // 中文：! 惰性生成并在生成后返回解围候选路线容器（只读）
    const std::vector< CooperativeAction::Ptr > & courses( const rcsc::WorldModel & wm )
      {
          generate( wm );
          return M_courses;
      }

private:

    // ! clear last candidate routes and counts
    // 中文：! 清空上次的候选路线与计数
    void clear();

    // ! enumerate and build all clear candidate routes
    // 中文：! 枚举并构造所有解围候选路线
    void createCourses( const rcsc::WorldModel & wm );

    // ! Predict the earliest opponent to reach a ball-path point (min steps); wm supplies opponent info
    // 中文：! 预测所有对手中最先到达球路点的步数（取最小），wm 提供对手信息
    int predictOpponentsReachStep( const rcsc::WorldModel & wm,
                                   const rcsc::Vector2D & first_ball_pos,
                                   const double & first_ball_speed,
                                   const rcsc::AngleDeg & ball_move_angle );
    // ! Predict steps for a single opponent to reach a given ball-path point (max_cycle as search limit)
    // 中文：! 预测单个对手到达给定球路点的步数（max_cycle 为搜索上限）
    int predictOpponentReachStep( const rcsc::AbstractPlayerObject * opponent,
                                  const rcsc::Vector2D & first_ball_pos,
                                  const rcsc::Vector2D & first_ball_vel,
                                  const rcsc::AngleDeg & ball_move_angle,
                                  const int max_cycle );
};

#endif
