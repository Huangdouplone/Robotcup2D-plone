// -*-c++-*-

/*!
  \file shoot_generator.h
  \brief shoot course generator class Header File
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
 *本文件作用：定义 ShootGenerator（射门路线生成器，单例）。在持球准备射门时，枚举若干"射门
 *           目标点 + 首拍球速/角度"的射门候选（Course），并评价每条路线的得分以挑选最优。
 *所属子系统：chain_action 动作链决策系统（具体动作生成器层），服务于 Bhv_StrictCheckShoot。
 *关键类/结构：
 *  - ShootGenerator：单例；持有 M_total_count（搜索计数）、M_first_ball_pos（首球位置）、
 *    M_courses（射门候选容器）。
 *  - Course：单条射门候选的几何与评分信息（目标点、首拍球速/速度、角度、到达步数、是否
 *    守门员/对手不可及、踢球步数、评分）。
 *  - ScoreCmp：仿函数，按 score_ 降序比较两条路线（用于挑选最优射门）。
 *关键设计点：
 *  - 所有场上信息来自本机 WorldModel（wm，来自本地感知），严禁 Ball::i()/WorldModel::i()
 *    等全局单例。
 *  - generate(wm) 调用 createShoot 枚举候选，maybeGoalieCatch/opponentCanReach 评估被拦截
 *    风险，evaluateCourses 打分；courses() 首次调用时触发 generate() 并缓存 M_courses，
 *    再通过 ScoreCmp 取最优。
 */

/////////////////////////////////////////////////////////////////////

#ifndef SHOOT_GENERATOR_H
#define SHOOT_GENERATOR_H

#include <rcsc/geom/vector_2d.h>
#include <rcsc/game_time.h>

#include <functional>
#include <vector>

namespace rcsc {
class PlayerAgent;
class PlayerObject;
class WorldModel;
}

/*!
  \class ShootGenerator
  \brief 射门路线生成器：枚举并评价多条射门候选
 */
class ShootGenerator {
public:

    /*!
  \struct Course
  \brief 单条射门候选（目标点 + 首拍球参数 + 评分）
 */
    struct Course {
        int index_;
        //!< !< Candidate index in the container
        //!< 中文：候选在容器中的序号
        rcsc::Vector2D target_point_;
        //!< !< shoot target point on the goal line
        //!< 中文：球门线上的射门目标点
        rcsc::Vector2D first_ball_vel_;
        //!< !< ball velocity vector after first kick
        //!< 中文：首拍球速度向量
        double first_ball_speed_;
        //!< !< ball speed after first kick
        //!< 中文：首拍球速
        rcsc::AngleDeg ball_move_angle_;
        //!< !< Shoot angle
        //!< 中文：射门角度
        double ball_move_dist_;
        //!< !< ball flight distance
        //!< 中文：球的飞行距离
        int ball_reach_step_;
        //!< !< number of cycles for the ball to reach the target point
        //!< 中文：球到达目标点所需周期数
        bool goalie_never_reach_;
        //!< !< Whether the goalkeeper can never reach the ball
        //!< 中文：守门员是否永远无法到达该球
        bool opponent_never_reach_;
        //!< !< Whether the opponent can never reach the ball (original English comment mistakenly wrote goalie)
        //!< 中文：对手是否永远无法到达该球（原英文注释误写为 goalie）
        int kick_step_;
        //!< !< Estimated number of kicks
        //!< 中文：估计的踢球步数
        double score_;
        //!< !< evaluation value of this shoot route
        //!< 中文：该射门路线的评价值

        /*!
          \brief 构造函数
          \param index 候选在容器中的序号
          \param target_point 球门线上的射门目标点
          \param first_ball_speed 首拍球速
          \param ball_move_angle 射门角度
          \param ball_move_dist 球的飞行距离
          \param ball_reach_step 球到达目标点所需周期数
         */
        Course( const int index,
                const rcsc::Vector2D & target_point,
                const double & first_ball_speed,
                const rcsc::AngleDeg & ball_move_angle,
                const double & ball_move_dist,
                const int ball_reach_step )
            : index_( index ),
              target_point_( target_point ),
              first_ball_vel_( rcsc::Vector2D::polar2vector( first_ball_speed,
                                                             ball_move_angle ) ),
              first_ball_speed_( first_ball_speed ),
              ball_move_angle_( ball_move_angle ),
              ball_move_dist_( ball_move_dist ),
              ball_reach_step_( ball_reach_step ),
              goalie_never_reach_( true ),
              opponent_never_reach_( true ),
              kick_step_( 3 ),
              score_( 0 )
          { }
    };

    // ! shoot candidate container type
    // 中文：! 射门候选容器类型
    typedef std::vector< Course > Container;

    /*!
  \struct ScoreCmp
  \brief 射门候选比较仿函数：按评分降序排列
 */
    struct ScoreCmp
        : public std::binary_function< Course,
                                       Course,
                                       bool > {
        /*!
          \brief 比较运算符（按评分降序：lhs 评分更高则返回 true）
          \param lhs 左操作数（射门候选）
          \param rhs 右操作数（射门候选）
         */
        result_type operator()( const first_argument_type & lhs,
                                const second_argument_type & rhs ) const
          {
              return lhs.score_ > rhs.score_;
          }
    };

private:

    // ! shoot search count
    // 中文：! 射门搜索次数
    int M_total_count;

    // ! Ball position at first touch (kick)
    // 中文：! 首次触球（踢球）时球的位置
    rcsc::Vector2D M_first_ball_pos;

    // ! precomputed and cached shoot candidate routes
    // 中文：! 已计算并缓存的射门候选路线
    Container M_courses;

    // private ctor, singleton use only
    // 中文：私有构造函数，仅供单例使用
    ShootGenerator();

    // Unused (copy/assignment disabled to ensure singleton uniqueness)
    // 中文：未使用（禁用拷贝与赋值，确保单例唯一）
    ShootGenerator( const ShootGenerator & );
    const ShootGenerator & operator=( const ShootGenerator & );
public:

    // ! Get singleton (shoot generator)
    // 中文：! 获取单例（射门生成器）
    static
    ShootGenerator & instance();

    // ! regenerate all shoot candidate routes from local wm
    // 中文：! 以本地 wm 重新生成所有射门候选路线
    void generate( const rcsc::WorldModel & wm );

    /*!
      \brief 计算射门候选并返回容器
      \param wm 本地世界模型（来自本机感知）
      \return 射门候选容器的只读引用
     */
    const Container & courses( const rcsc::WorldModel & wm )
      {
          generate( wm );
          return M_courses;
      }

private:

    // ! clear last shoot candidates and counts
    // 中文：! 清空上次的射门候选与计数
    void clear();

    // ! enumerate and build shoot candidates toward the target point
    // 中文：! 以目标点为目标，枚举并构造该方向的射门候选
    void createShoot( const rcsc::WorldModel & wm,
                      const rcsc::Vector2D & target_point );

    // ! build a shoot candidate from given initial speed/angle/distance; returns validity
    // 中文：! 以具体首拍球速/角度/距离构造一条射门候选，返回是否合法
    bool createShoot( const rcsc::WorldModel & wm,
                      const rcsc::Vector2D & target_point,
                      const double & first_ball_speed,
                      const rcsc::AngleDeg & ball_move_angle,
                      const double & ball_move_dist );

    // ! check whether the goalkeeper can reach the shot (updates course.goalie_never_reach_)
    // 中文：! 判断守门员是否可能扑到该射门（更新 course 的 goalie_never_reach_）
    bool maybeGoalieCatch( const rcsc::PlayerObject * goalie,
                           Course & course );

    // ! check whether an opponent can intercept the shot (updates course.opponent_never_reach_)
    // 中文：! 判断某个对手是否可能截到该射门（更新 course 的 opponent_never_reach_）
    bool opponentCanReach( const rcsc::PlayerObject * opponent,
                           Course & course );

    // ! score all shoot candidates (write to score_)
    // 中文：! 对所有射门候选打分（写入 score_）
    void evaluateCourses( const rcsc::WorldModel & wm );
};

#endif
