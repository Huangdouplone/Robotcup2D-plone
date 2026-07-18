// -*-c++-*-

/*!
  \file tackle_generator.h
  \brief tackle/foul generator class Header File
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
 *本文件作用：定义 TackleGenerator（抢断/犯规动作生成器，单例）。在需要夺回球权时，枚举若干
 *           "铲球（tackle）"候选结果（TackleResult），评价后选出最优抢断动作。
 *所属子系统：chain_action 动作链决策系统（具体动作生成器层）。
 *关键类/结构：
 *  - TackleGenerator：单例；持有 M_candidates（候选容器）、M_best_result（最优结果）。
 *  - TackleResult：单条抢断候选（抢断角度、结果球速、球速大小、球移动角度、评分）。
 *关键设计点：
 *  - 所有场上信息来自本机 WorldModel（wm，来自本地感知），严禁 Ball::i()/WorldModel::i()
 *    等全局单例。
 *  - generate(wm) 调用 calculate 枚举并评估候选，evaluate 打分，predictOpponent(s)ReachStep
 *    评估对手到达步数以筛除被拦截的抢断；candidates()/bestResult() 惰性生成并取结果。
 */

/////////////////////////////////////////////////////////////////////

#ifndef TACKLE_GENERATOR_H
#define TACKLE_GENERATOR_H

#include <rcsc/geom/vector_2d.h>
#include <rcsc/game_time.h>

#include <vector>

namespace rcsc {
class AbstractPlayerObject;
class WorldModel;
}

/*!
  \class TackleGenerator
  \brief 抢断/犯规动作生成器：枚举并评估铲球候选
 */
class TackleGenerator {
public:

    /*!
      \struct TackleResult
      \brief 单条抢断（tackle）候选结果
     */
    struct TackleResult {
        rcsc::AngleDeg tackle_angle_;
        //!< !< tackle angle (global coordinates)
        //!< 中文：抢断角度（全局坐标）
        rcsc::Vector2D ball_vel_;
        //!< !< ball velocity normal vector after tackle
        //!< 中文：抢断后球的速法向量
        double ball_speed_;
        //!< !< ball speed after tackle
        //!< 中文：抢断后球的速度大小
        rcsc::AngleDeg ball_move_angle_;
        //!< !< ball movement angle
        //!< 中文：球移动角度
        double score_;
        //!< !< evaluation value of this tackle candidate
        //!< 中文：该抢断候选的评价值

        TackleResult();
        //!< !< default constructor (zero-initialized)
        //!< 中文：默认构造函数（清零）
        // ! Construct from the tackle angle and resulting ball velocity
        // 中文：! 由抢断角度与结果球速构造
        TackleResult( const rcsc::AngleDeg & angle,
                      const rcsc::Vector2D & vel );
        // ! Reset all fields
        // 中文：! 清零所有字段
        void clear();
    };

    typedef std::vector< TackleResult > Container;
    //!< !< tackle candidate container type
    //!< 中文：抢断候选容器类型


private:

    // ! tackle candidate container
    // 中文：! 抢断候选容器
    Container M_candidates;

    // ! best tackle result
    // 中文：! 最优抢断结果
    TackleResult M_best_result;

    // private ctor, singleton use only
    // 中文：私有构造函数，仅供单例使用
    TackleGenerator();

    // Unused (copy/assignment disabled to ensure singleton uniqueness)
    // 中文：未使用（禁用拷贝与赋值，确保单例唯一）
    TackleGenerator( const TackleGenerator & );
    const TackleGenerator & operator=( const TackleGenerator & );
public:

    // ! Get singleton (tackle generator)
    // 中文：! 获取单例（抢断生成器）
    static
    TackleGenerator & instance();

    // ! regenerate all tackle candidates from local wm and pick the best
    // 中文：! 以本地 wm 重新生成所有抢断候选并挑选最优
    void generate( const rcsc::WorldModel & wm );


    // ! lazily generate and return tackle candidate container (read-only)
    // 中文：! 惰性生成并在生成后返回抢断候选容器（只读）
    const Container & candidates( const rcsc::WorldModel & wm )
      {
          generate( wm );
          return M_candidates;
      }

    // ! lazily generate and return best tackle result (read-only)
    // 中文：! 惰性生成并在生成后返回最优抢断结果（只读）
    const TackleResult & bestResult( const rcsc::WorldModel & wm )
      {
          generate( wm );
          return M_best_result;
      }

private:

    // ! clear last candidates and best result
    // 中文：! 清空上次的候选与最优结果
    void clear();

    // ! enumerate all tackle candidates and compute the best result
    // 中文：! 枚举所有抢断候选并计算最优结果
    void calculate( const rcsc::WorldModel & wm );
    // ! score a single tackle candidate (returns the score)
    // 中文：! 对单条抢断候选打分（返回评价值）
    double evaluate( const rcsc::WorldModel & wm,
                     const TackleResult & result );

    // ! Predict the earliest opponent to reach the tackle-ball path (min steps)
    // 中文：! 预测所有对手中最先到达抢断球路的步数（取最小）
    int predictOpponentsReachStep( const rcsc::WorldModel & wm,
                                   const rcsc::Vector2D & first_ball_pos,
                                   const rcsc::Vector2D & first_ball_vel,
                                   const rcsc::AngleDeg & ball_move_angle );
    // ! Predict steps for a single opponent to reach a given tackle-ball path (max_cycle as search limit)
    // 中文：! 预测单个对手到达给定抢断球路的步数（max_cycle 为搜索上限）
    int predictOpponentReachStep( const rcsc::AbstractPlayerObject * opponent,
                                  const rcsc::Vector2D & first_ball_pos,
                                  const rcsc::Vector2D & first_ball_vel,
                                  const rcsc::AngleDeg & ball_move_angle,
                                  const int max_cycle );

};

#endif
