// -*-c++-*-

/*!
  \file self_pass_generator.h
  \brief self pass generator Header File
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
 *本文件作用：定义 SelfPassGenerator（自我传球生成器，单例）。在需要突破对手或拉开空间时，
 *           枚举"把球踢向身前空当、再自己追上去"的自我传球（self-pass）协同动作候选路线。
 *所属子系统：chain_action 动作链决策系统（具体动作生成器层）。
 *关键类：SelfPassGenerator——单例；持有 M_update_time（更新时间）、M_total_count（计数）、
 *           M_courses（自我传球候选容器）。
 *关键设计点：
 *  - 所有场上信息来自本机 WorldModel（wm，来自本地感知），严禁 Ball::i()/WorldModel::i()
 *    等全局单例。
 *  - createCourses 枚举候选；createSelfCache 预计算不同转身/冲刺组合下的自身可达位置；
 *    canKick 判断能否在接球点踢到球；checkOpponent 判断路线上是否会被对手断球。
 *  - courses() 首次调用时触发 generate() 并缓存 M_courses。
 */

/////////////////////////////////////////////////////////////////////

#ifndef SELF_PASS_GENERATOR_H
#define SELF_PASS_GENERATOR_H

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
  \class SelfPassGenerator
  \brief 自我传球（self pass）生成器：把球踢向身前空当再自行追球
 */
class SelfPassGenerator {
private:

    rcsc::GameTime M_update_time; //!< 上次 generate() 的更新时间（惰性生成判断）
    int M_total_count; //!< 已生成的候选自我传球计数

    std::vector< CooperativeAction::Ptr > M_courses; //!< 自我传球候选路线（协同动作）容器

    // 私有构造函数，仅供单例使用
    SelfPassGenerator();

    // 未使用（禁用拷贝与赋值，确保单例唯一）
    SelfPassGenerator( const SelfPassGenerator & );
    SelfPassGenerator & operator=( const SelfPassGenerator & );
public:

    //! 获取单例（自我传球生成器）
    static
    SelfPassGenerator & instance();

    //! 以本地 wm 重新生成所有自我传球候选路线
    void generate( const rcsc::WorldModel & wm );

    //! 惰性生成并在生成后返回自我传球候选路线容器（只读）
    const std::vector< CooperativeAction::Ptr > & courses( const rcsc::WorldModel & wm )
      {
          generate( wm );
          return M_courses;
      }

private:

    //! 清空上次的候选路线与计数
    void clear();

    //! 枚举并构造所有自我传球候选路线
    void createCourses( const rcsc::WorldModel & wm );

    //! 预计算在给定冲刺方向与 n_turn/n_dash 组合下，自身若干周期后的可达位置缓存
    void createSelfCache( const rcsc::WorldModel & wm,
                          const rcsc::AngleDeg & dash_angle,
                          const int n_turn,
                          const int n_dash,
                          std::vector< rcsc::Vector2D > & self_cache );

    //! 判断经过 n_turn/n_dash 后能否在 receive_pos 处踢到球
    bool canKick( const rcsc::WorldModel & wm,
                  const int n_turn,
                  const int n_dash,
                  const rcsc::Vector2D & receive_pos );

    //! 判断在 wm 下，从 ball_pos 到 receive_pos 的路线上是否会被对手断球
    bool checkOpponent( const rcsc::WorldModel & wm,
                        const int n_turn,
                        const int n_dash,
                        const rcsc::Vector2D & ball_pos,
                        const rcsc::Vector2D & receive_pos );

};

#endif
