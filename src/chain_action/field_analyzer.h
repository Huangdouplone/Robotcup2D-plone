// -*-c++-*-

/*!
  \file field_analyzer.h
  \brief 球场分析工具类头文件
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
 *本文件作用：定义 FieldAnalyzer（场面分析器，单例）。它是 chain_action 动作链系统的核心
 *           分析组件：计算 Voronoi 图（球员覆盖区域）、预测球的位置、评估射门可行性、
 *           估算各球员到达某点的周期数、计算传球计数等。
 *所属子系统：chain_action 动作链决策系统（场面分析/态势评估层）。
 *关键类/函数：FieldAnalyzer——单例，持有三套 Voronoi 图（全部球员/队友/传球视线）
 *           M_all/teammates/pass_voronoi_diagram；提供 instance()/i()、update()，以及大量
 *           静态分析工具函数（estimate_*、predict_*、can_shoot_from、get_* 等）。
 *关键设计点：
 *  - 全部场上信息来自本地 WorldModel（wm，来自本机感知），严禁 Ball::i()/WorldModel::i()
 *    等全局单例；FieldAnalyzer::i() 属于本队允许的少数单例之一，仅在本机内共享分析结果。
 *  - update(wm) 依据当前 wm 刷新三套 Voronoi 图，供传球/射门可行性判断复用。
 *  - 各 estimate_/predict_* 为纯几何与运动学推演，输入均来自本地 wm 或显式参数。
 */

/////////////////////////////////////////////////////////////////////

#ifndef FIELD_ANALYZER_H
#define FIELD_ANALYZER_H

#include "predict_state.h"

#include <rcsc/geom/voronoi_diagram.h>
#include <rcsc/geom/vector_2d.h>
#include <rcsc/player/player_object.h>
#include <cmath>

namespace rcsc {
class AbstractPlayerObject;
class PlayerType;
class ServerParam;
class StaminaModel;
class WorldModel;
}

class PassChecker;

/*!
  \class FieldAnalyzer
  \brief 场面分析器：Voronoi 覆盖、球位置预测、射门/传球可行性评估
 */
class FieldAnalyzer {
private:

    rcsc::VoronoiDiagram M_all_players_voronoi_diagram;
    //!< !< Voronoi diagram of all players (both sides)
    //!< 中文：全部球员（双方）Voronoi 图
    rcsc::VoronoiDiagram M_teammates_voronoi_diagram;
    //!< !< our teammates' Voronoi diagram
    //!< 中文：我方队友 Voronoi 图
    rcsc::VoronoiDiagram M_pass_voronoi_diagram;
    //!< !< Pass line-of-sight Voronoi diagram
    //!< 中文：传球视线 Voronoi 图

    FieldAnalyzer();
public:

    // ! Get singleton (mutable) reference
    // 中文：! 获取单例（可修改）引用
    static
    FieldAnalyzer & instance();

    // ! Get singleton (read-only) reference (one of the few allowed team singletons)
    // 中文：! 获取单例（只读）引用（本队允许的少数单例之一）
    static
    const FieldAnalyzer & i()
      {
          return instance();
      }

    // ! Get the Voronoi diagram of all players (both sides) (read-only)
    // 中文：! 获取全部球员（双方）Voronoi 图（只读）
    const rcsc::VoronoiDiagram & allPlayersVoronoiDiagram() const
      {
          return M_all_players_voronoi_diagram;
      }

    // ! Get our teammates' Voronoi diagram (read-only)
    // 中文：! 获取我方队友 Voronoi 图（只读）
    const rcsc::VoronoiDiagram & teammatesVoronoiDiagram() const
      {
          return M_teammates_voronoi_diagram;
      }

    // ! Get the pass line-of-sight Voronoi diagram (read-only)
    // 中文：! 获取传球视线 Voronoi 图（只读）
    const rcsc::VoronoiDiagram & passVoronoiDiagram() const
      {
          return M_pass_voronoi_diagram;
      }

    // ! Refresh the three Voronoi diagrams with the local wm (pre-analysis step)
    // 中文：! 用本地 wm 刷新三套 Voronoi 图（分析前置）
    void update( const rcsc::WorldModel & wm );


private:

    // ! recompute the three Voronoi diagrams from local wm
    // 中文：! 依据本地 wm 重算三套 Voronoi 图
    void updateVoronoiDiagram( const rcsc::WorldModel & wm );

    // ! Output debug log
    // 中文：! 输出调试日志
    void writeDebugLog();

private:
    /*!
      \brief 求球与场地边线/球门线的交点
      \param ball_from 当前球的位置
      \param ball_to 预测（特征）球的位置
      \param p1 线上一点
      \param p2 线上另一点
      \param field_back_offset 距线的回退距离（向内留出的缓冲）
     */
    static
    rcsc::Vector2D get_ball_field_line_cross_point( const rcsc::Vector2D & ball_from,
                                                    const rcsc::Vector2D & ball_to,
                                                    const rcsc::Vector2D & p1,
                                                    const rcsc::Vector2D & p2,
                                                    const double field_back_offset );

public:
    // ! estimate minimum cycles for a player to reach target at given max speed along given direction
    // 中文：! 估算球员以给定最大速度、沿指定移动方向到达目标点所需的最少周期数
    static
    int estimate_min_reach_cycle( const rcsc::Vector2D & player_pos,
                                  const double & player_speed_max,
                                  const rcsc::Vector2D & target_point,
                                  const rcsc::AngleDeg & target_move_angle );

    // ! estimate player virtual dash distance (used for receive-reachability penalty)
    // 中文：! 估算球员的"虚拟冲刺距离"（用于接球可达性惩罚）
    static
    double estimate_virtual_dash_distance( const rcsc::AbstractPlayerObject * player );

    // ! Predict cycles for a player to turn to the target angle and move a given distance (use_back_dash allows backing off)
    // 中文：! 预测球员转身到目标角度并移动指定距离所需周期数（use_back_dash 允许后撤）
    static
    int predict_player_turn_cycle( const rcsc::PlayerType * player_type,
                                   const rcsc::AngleDeg & player_body,
                                   const double & player_speed,
                                   const double & target_dist,
                                   const rcsc::AngleDeg & target_angle,
                                   const double & dist_thr,
                                   const bool use_back_dash );

    // ! Predict cycles for our 'self' to reach the target point (account for stamina recovery and wait cycles)
    // 中文：! 预测"我方自身"到达目标点所需周期数（考虑体力恢复与等待周期）
    static
    int predict_self_reach_cycle( const rcsc::WorldModel & wm,
                                  const rcsc::Vector2D & target_point,
                                  const double & dist_thr,
                                  const int wait_cycle,
                                  const bool save_recovery,
                                  rcsc::StaminaModel * stamina );

    /*!
      \brief 预测对手球员到达目标点所需周期数
      \param dist_thr 可踢/可接区域半径（kickable_area 或 catchable_area）
      \param penalty_distance estimate_virtual_dash_distance() 的结果（虚拟冲刺距离惩罚）
      \param wait_cycle 踢球/铲球/观察延迟带来的惩罚周期
     */
    static
    int predict_player_reach_cycle( const rcsc::AbstractPlayerObject * player,
                                    const rcsc::Vector2D & target_point,
                                    const double & dist_thr,
                                    const double & penalty_distance,
                                    const int body_count_thr,
                                    const int default_n_turn,
                                    const int wait_cycle,
                                    const bool use_back_dash );
    // ! Predict the number of kicks to reach a given first-kick ball speed/angle
    // 中文：! 预测完成一次达到给定首拍球速/角度的踢球所需踢球次数
    static
    int predict_kick_count( const rcsc::WorldModel & wm,
                            const rcsc::AbstractPlayerObject * kicker,
                            const double & first_ball_speed,
                            const rcsc::AngleDeg & ball_move_angle );

    /*!
      \brief 求预测球位置；若球将出界则返回与边线/球门线的交点（可内缩 field_back_offset）
      \param wm 本地世界模型（来自本机感知）
      \param predict_step 预测的最大周期数
      \param field_back_offset 距线的回退距离（向内留出的缓冲）
      \return 预测球位置
     */
    static
    rcsc::Vector2D get_field_bound_predict_ball_pos( const rcsc::WorldModel & wm,
                                                     const int predict_step,
                                                     const double field_back_offset );

    // ! check whether a shot from a point (is_self = self) is unblockable by opponents
    // 中文：! 判断从某点（is_self 表示自身）是否可在不被对手封堵的情况下射门
    static
    bool can_shoot_from( const bool is_self,
                         const rcsc::Vector2D & pos,
                         const rcsc::AbstractPlayerCont & opponents,
                         const int valid_opponent_threshold );

    // ! check whether an opponent can shoot from a point (thresholds control strictness; calculate_detail outputs details)
    // 中文：! 判断对手从某点是否可射门（各 threshold 参数控制判定严格度，calculate_detail 输出细节）
    static
    bool opponent_can_shoot_from( const rcsc::Vector2D & pos,
                                  const rcsc::AbstractPlayerCont & teammates,
                                  const int valid_teammate_threshold,
                                  const double shoot_dist_threshold = -1.0,
                                  const double shoot_angle_threshold = -1.0,
                                  const double teammate_dist_threshold = -1.0,
                                  double * max_angle_diff_result = static_cast< double * >( 0 ),
                                  const bool calculate_detail = false );


    // ! Return the distance to the nearest player in the container to a given point (count_thr limits visible count, -1 = unlimited)
    // 中文：! 返回容器内距离给定点最近的球员距离（count_thr 限制可见计数，-1 表示不限）
    static
    double get_dist_player_nearest_to_point( const rcsc::Vector2D & point,
                                             const rcsc::PlayerCont & cont,
                                             const int count_thr = -1 );

    // ! Return the reference position of our goal's near post relative to a given point
    // 中文：! 返回我方球门近侧门柱相对给定点的参考位置
    static
    rcsc::Vector2D get_our_team_near_goal_post_pos( const rcsc::Vector2D & point );

    // ! Return the reference position of our goal's far post relative to a given point
    // 中文：! 返回我方球门远侧门柱相对给定点的参考位置
    static
    rcsc::Vector2D get_our_team_far_goal_post_pos( const rcsc::Vector2D & point );

    // ! Return the reference position of the opponent goal's near post relative to a given point
    // 中文：! 返回对方球门近侧门柱相对给定点的参考位置
    static
    rcsc::Vector2D get_opponent_team_near_goal_post_pos( const rcsc::Vector2D & point );

    // ! Return the reference position of the opponent goal's far post relative to a given point
    // 中文：! 返回对方球门远侧门柱相对给定点的参考位置
    static
    rcsc::Vector2D get_opponent_team_far_goal_post_pos( const rcsc::Vector2D & point );

    // ! Return the distance from a given point to our near post
    // 中文：! 返回给定点到我方近侧门柱的距离
    static
    double get_dist_from_our_near_goal_post( const rcsc::Vector2D & point );

    // ! Return the distance from a given point to the opponent's near post
    // 中文：! 返回给定点到对方近侧门柱的距离
    static
    double get_dist_from_opponent_near_goal_post( const rcsc::Vector2D & point );

    // ! check whether the ball is moving toward our goal (post_buffer = post buffer)
    // 中文：! 判断球是否正向我方球门方向运动（post_buffer 为门柱缓冲）
    static
    bool is_ball_moving_to_our_goal( const rcsc::Vector2D & ball_pos,
                                     const rcsc::Vector2D & ball_vel,
                                     const double & post_buffer );

    // ! Count feasible passes at a given first-kick ball speed (validated by pass_checker, capped at max_count)
    // 中文：! 统计在给定首拍球速下可行的传球次数（pass_checker 校验，max_count 为上限）
    static
    int get_pass_count( const PredictState & state,
                        const PassChecker & pass_checker,
                        const double first_ball_speed,
                        int max_count = -1 );

    // ! Return our/relevant players blocking between a given opponent and (default) our goal direction
    // 中文：! 返回阻挡在给定对手与（默认我方球门方向）之间的我方/相关球员
    static
    const rcsc::AbstractPlayerObject * get_blocker( const rcsc::WorldModel & wm,
                                                    const rcsc::Vector2D & opponent_pos );

    // ! Return our/relevant players blocking between a given opponent and the base position base_pos
    // 中文：! 返回阻挡在给定对手与基准位置 base_pos 之间的我方/相关球员
    static
    const rcsc::AbstractPlayerObject * get_blocker( const rcsc::WorldModel & wm,
                                                    const rcsc::Vector2D & opponent_pos,
                                                    const rcsc::Vector2D & base_pos );

public:
    // ! check whether to use as terminal action under given predicted state (e.g. close to opponent goal)
    // 中文：! 判断给定预测状态下是否应作为动作链终局动作（如已逼近对方球门）
    static
    bool to_be_final_action( const PredictState & state );

    // ! check whether this should be a terminal action of the chain based on local wm
    // 中文：! 判断依据本地 wm 是否应作为动作链终局动作
    static
    bool to_be_final_action( const rcsc::WorldModel & wm );

private:
    // ! Private: judge end-game from ball position and opponent defense-line X coordinate
    // 中文：! 私有：依据球位置与对方防守线 X 坐标判断是否终局
    static
    bool to_be_final_action( const rcsc::Vector2D & ball_pos,
                             const double their_defense_player_line_x );
};


#include <rcsc/player/abstract_player_object.h>
#include <rcsc/common/server_param.h>
#include <rcsc/common/player_type.h>


/*-------------------------------------------------------------------*/
/*!
  \brief lower-bound estimate of cycles for a player to reach a moving target line
  中文：估算球员到达移动目标线所需的最少周期（下界）

  目标从 target_first_point 沿 target_move_angle 方向运动；
  球员在目标线后方（投影为负）视为不可达返回 -1，
  否则用横向距离 / 最大速度向上取整。
*/
inline
int
FieldAnalyzer::estimate_min_reach_cycle( const rcsc::Vector2D & player_pos,
                                         const double & player_speed_max,
                                         const rcsc::Vector2D & target_first_point,
                                         const rcsc::AngleDeg & target_move_angle )
{
    rcsc::Vector2D target_to_player = ( player_pos - target_first_point ).rotatedVector( -target_move_angle );
    return ( target_to_player.x < -1.0
             ? -1
             : std::max( 1, static_cast< int >( std::floor( target_to_player.absY() / player_speed_max ) ) ) );
}

#endif
