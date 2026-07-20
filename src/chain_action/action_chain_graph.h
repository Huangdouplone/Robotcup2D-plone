// -*-c++-*-

/*!
  \file action_chain_graph.h
  \brief 协同动作序列（动作链）搜索器
*/

/*
 *Copyright:

 Copyright (C) Hiroki SHIMORA, Hidehisa AKIYAMA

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
 *本文件作用：定义动作链图搜索器 ActionChainGraph，以图搜索（深度优先 / 最佳优先）方式
 *           从当前世界模型出发枚举并评价多条"动作-状态"链，从中挑选最优协同动作序列。
 *所属子系统：chain_action 动作链决策系统（搜索核心）。
 *关键类/数据结构：ActionChainGraph——持有评价器 M_evaluator、动作生成器
 *           M_action_generator、链长上限 M_max_chain_length、评价次数上限
 *           M_max_evaluate_limit、持球者战术角色 M_holder_role；提供 calculate() 入口
 *           与 getAllChain/getFirstAction/getFirstState/getFinalResult 等结果访问；
 *           私有递归搜索 doSearch / calculateResultChain / calculateResultBestFirstSearch。
 *关键设计点：
 *  - 所有场上信息均来自本地 WorldModel（wm，来自本机感知），搜索中通过 PredictState
 *    推演未来状态，严禁使用 Ball::i()/WorldModel::i() 等全局单例。
 *  - 评价函数（FieldEvaluator）读取静态成员 S_current_holder_role / S_teammate_roles
 *    （由 ActionChainHolder::update 在每次搜索前填充）做"角色感知"打分，替代原硬编码的
 *    unum-位置启发式；这些静态量仅用于单次搜索内评价函数共享，并非全队全局单例。
 *  - 以 max_chain_length / max_evaluate_limit 控制搜索规模；doSearch 为递归深度优先，
 *    calculateResultBestFirstSearch 为最佳优先搜索。
 */

/////////////////////////////////////////////////////////////////////

#ifndef RCSC_ACTION_CHAIN_GRAPH_H
#define RCSC_ACTION_CHAIN_GRAPH_H

#include "action_generator.h"
#include "field_evaluator.h"

#include "../tactical_context.h"

#include <rcsc/geom/vector_2d.h>

#include <boost/shared_ptr.hpp>

#include <vector>
#include <iostream>
#include <utility>

namespace rcsc {
class PlayerAgent;
class WorldModel;
}

class CooperativeAction;
class PredictState;

class ActionChainGraph {
public:

    typedef boost::shared_ptr< ActionChainGraph > Ptr;
    //!< !< pointer type alias
    //!< 中文：指针类型别名
    typedef boost::shared_ptr< const ActionChainGraph > ConstPtr;
    //!< !< const pointer type alias
    //!< 中文：常量指针类型别名

public:
    static const size_t DEFAULT_MAX_CHAIN_LENGTH;
    //!< !< default maximum action chain length
    //!< 中文：默认最大动作链长度
    static const size_t DEFAULT_MAX_EVALUATE_LIMIT;
    //!< !< default upper limit on evaluation count
    //!< 中文：默认最大评价次数上限

    /*!
      \brief 当前链搜索中"持球者"的战术角色（静态成员）。
      评价函数（如 SampleFieldEvaluator）读取它来施加"角色感知"的打分调整；
      由 ActionChainGraph 构造函数在每次搜索前设置。
     */
    static TacticalRole S_current_holder_role;

    /*!
      \brief 当前链搜索中"队友"的战术角色表（静态成员，按 unum 索引 1-11）。
      由 ActionChainHolder::update() 在构造 ActionChainGraph 前填充。评价函数
      读取它，用真实的 TacticalContext 角色分配取代硬编码的 unum-位置启发式。
     */
    static TacticalRole S_teammate_roles[12];
    // 0 unused, 1-11 indexed by unum
    // 中文：0 未使用，1-11 按 unum 索引

private:
    FieldEvaluator::ConstPtr M_evaluator;
    //!< !< state evaluator
    //!< 中文：状态评价器
    ActionGenerator::ConstPtr M_action_generator;
    //!< !< Action-state generator
    //!< 中文：动作-状态生成器

    int M_chain_count;
    //!< !< Number of chains searched
    //!< 中文：已搜索的链数量
    int M_best_chain_count;
    //!< !< number of steps (length) of the best chain
    //!< 中文：最优链的步数（长度）

    unsigned long M_max_chain_length;
    //!< !< maximum action chain length
    //!< 中文：最大动作链长度
    long M_max_evaluate_limit;
    //!< !< upper limit on evaluation count
    //!< 中文：最大评价次数上限

    TacticalRole M_holder_role;
    //!< !< tactical role of the ball holder in this search
    //!< 中文：本次搜索持球者的战术角色

    static std::vector< std::pair< rcsc::Vector2D, double > > S_evaluated_points;
    //!< !< cache of evaluated points (coordinates + scores)
    //!< 中文：已评价过的点（坐标+分值）缓存

private:
    std::vector< ActionStatePair > M_result;
    double M_best_evaluation;

    // ! compute and select the best action chain from local wm (unified external entry point)
    // 中文：! 从本地 wm 出发，计算并选出最优动作链（对外计算的统一入口）
    void calculateResult( const rcsc::WorldModel & wm );

    // ! compute action chain via linked list (depth-first); n_evaluated counts evaluations
    // 中文：! 以链表（深度优先）方式计算动作链，n_evaluated 累计评价次数
    void calculateResultChain( const rcsc::WorldModel & wm,
                               unsigned long * n_evaluated );
    // ! Recursive depth-first search: expand from state along path, then update result and best evaluation after pruning
    // 中文：! 递归深度优先搜索：从 state 沿 path 扩展，剪枝后更新 result 与最优评价
    bool doSearch( const rcsc::WorldModel & wm,
                   const PredictState & state,
                   const std::vector< ActionStatePair > & path,
                   std::vector< ActionStatePair > * result,
                   double * result_evaluation,
                   unsigned long * n_evaluated,
                   unsigned long max_chain_length,
                   long max_evaluate_limit );

    // ! compute action chain with best-first strategy
    // 中文：! 以最佳优先（best-first）策略计算动作链
    void calculateResultBestFirstSearch( const rcsc::WorldModel & wm,
                                         unsigned long * n_evaluated );

    // ! Debug: print the current state (based on local wm)
    // 中文：! 调试输出当前状态（基于本地 wm）
    void debugPrintCurrentState( const rcsc::WorldModel & wm );


public:
    /*!
      \brief 构造函数
      \param evaluator 对每个预测状态打分的评价器
      \param generator 动作与状态的生成器
      \param max_chain_length 最大动作序列长度
      \param max_evaluate_limit 最大状态评价次数
      \param holder_role 当前持球者的战术角色
     */
    ActionChainGraph( const FieldEvaluator::ConstPtr & evaluator,
                      const ActionGenerator::ConstPtr & generator,
                      unsigned long max_chain_length = DEFAULT_MAX_CHAIN_LENGTH,
                      long max_evaluate_limit = DEFAULT_MAX_EVALUATE_LIMIT,
                      TacticalRole holder_role = TACTICAL_NONE );

    /*!
      \brief 获取本次搜索中持球者的战术角色
     */
    TacticalRole holderRole() const
      {
          return M_holder_role;
      }

    // ! Compute and select the best action chain (forward to calculateResult)
    // 中文：! 计算并选出最优动作链（直接转发到 calculateResult）
    void calculate( const rcsc::WorldModel & wm )
      {
          calculateResult( wm );
      }

    // ! Get the entire action chain (action-state pair sequence)
    // 中文：! 获取整条动作链（动作-状态对序列）
    const std::vector< ActionStatePair > & getAllChain() const
      {
          return M_result;
      };

    // ! Get the first (immediately executable) cooperative action in the action chain
    // 中文：! 获取动作链中的第一个（即应立即执行的）协同动作
    // \note 调用方须先确认 M_result 非空 (动作链已计算), 否则解引用 end() 为未定义行为.
    //       开球前早期周期动作链尚未计算, 此时不应调用本函数.
    // 中文：\note 调用前须确保动作链已计算 (M_result 非空), 否则解引用 end() 为 UB.
    const CooperativeAction & getFirstAction() const
      {
          return (*(M_result.begin())).action();
      };

    // ! Get the predicted state after the first action of the action chain
    // 中文：! 获取动作链第一个动作执行后的预测状态
    const PredictState & getFirstState() const
      {
          return (*(M_result.begin())).state();
      };

    // ! Get the predicted state after the action chain's final (last) action
    // 中文：! 获取动作链最终（最后一个动作执行后）的预测状态
    const PredictState & getFinalResult() const
      {
          return (*(M_result.rbegin())).state();
      };

public:
    // ! Debug: send the action chain via the agent (visualization/debug)
    // 中文：! 调试：把动作链通过 agent 发送出去（可视化/联调用）
    static
    void debug_send_chain( rcsc::PlayerAgent * agent,
                           const std::vector< ActionStatePair > & path );

    // ! Debug: write action chain and evaluation score to log (with prefix)
    // 中文：! 调试：把动作链与评价分值写入日志（带前缀信息）
    static
    void write_chain_log( const std::string & pre_log_message,
                          const rcsc::WorldModel & world,
                          const int count,
                          const std::vector< ActionStatePair > & path,
                          const double & eval );

    // ! Debug: write action chain and evaluation score to log (no prefix)
    // 中文：! 调试：把动作链与评价分值写入日志（不带前缀）
    static
    void write_chain_log( const rcsc::WorldModel & world,
                          const int count,
                          const std::vector< ActionStatePair > & path,
                          const double & eval );
};

#endif
