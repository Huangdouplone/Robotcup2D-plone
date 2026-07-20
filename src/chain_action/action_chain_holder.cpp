// -*-c++-*-

/*!
  \file action_chain_holder.h
  \brief holder of calculated chain action Source File
*/

/*
 *Copyright:

 Copyright (C) Hiroki SHIMORA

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
 * 文件：action_chain_holder.cpp
 * 所属子系统：chain_action（动作链决策系统）的核心管理类
 * 作用：实现 ActionChainHolder（单例），持有当前周期计算好的动作链图
 *       (ActionChainGraph)、场 evaluator 与 action generator，供角色决策
 *       (bhv_chain_action 等) 查询最优动作序列。
 * 关键类：ActionChainHolder
 * 关键设计点：
 *   - 单例模式（instance()/i()），但仅用于"本机已算好的结果"，不违反去中心化
 *     架构（数据仍来自本地 wm）。
 *   - holder_role / S_teammate_roles 通过 TacticalContext（本地查询）获取战术
 *     角色，用于角色感知评估，与 HELIOS 去中心化架构一致。
 *   - update() 每周期基于本地 wm 重建 ActionChainGraph 并调用其 calculate()；
 *     若时间、evaluator、generator 均未变化则跳过重建，避免重复计算。
 */

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "action_chain_holder.h"
#include "../tactical_context.h"
#include <rcsc/player/world_model.h>
#include <rcsc/player/self_object.h>
#include <rcsc/player/player_object.h>

using namespace rcsc;

/*-------------------------------------------------------------------*/
/*!
 * 构造函数：构造 ActionChainHolder，默认初始化动作链图、evaluator 与 generator。
 */
ActionChainHolder::ActionChainHolder()
    : M_graph(),
      M_evaluator(),
      M_generator()
{

}

/*-------------------------------------------------------------------*/
/*!
 * 功能：返回 ActionChainHolder 的单例实例（函数内静态对象，线程非安全但仿真
 *       为单线程）。
 */
ActionChainHolder &
ActionChainHolder::instance()
{
    static ActionChainHolder s_instance;
    return s_instance;
}

/*-------------------------------------------------------------------*/
/*!
 * 便捷访问：返回 ActionChainHolder 单例的 const 引用（等价于 instance()）。
 */

const
ActionChainHolder &
ActionChainHolder::i()
{
    return instance();
}

/*-------------------------------------------------------------------*/
/*!
 * 设置场地评估器(evaluator)：用于给动作链候选打分，决定最优动作。
 * 参数：evaluator - 评估器智能指针。
 */

void
ActionChainHolder::setFieldEvaluator( const FieldEvaluator::ConstPtr & evaluator )
{
    M_evaluator = evaluator;
}

/*-------------------------------------------------------------------*/
/*!
 * 设置动作生成器(generator)：用于枚举传球/带球/射门等候选动作。
 * 参数：generator - 生成器智能指针。
 */

void
ActionChainHolder::setActionGenerator( const ActionGenerator::ConstPtr & generator )
{
    M_generator = generator;
}

/*-------------------------------------------------------------------*/
/*!
 * 返回当前设置的场地评估器(evaluator)。
 */

FieldEvaluator::ConstPtr
ActionChainHolder::fieldEvaluator() const
{
    return M_evaluator;
}

/*-------------------------------------------------------------------*/
/*!
 * 返回当前设置的动作生成器(generator)。
 */

ActionGenerator::ConstPtr
ActionChainHolder::actionGenerator() const
{
    return M_generator;
}

/*-------------------------------------------------------------------*/
/*!
 * 功能：每周期基于本地 WorldModel(wm) 重建动作链图。
 * 参数：wm - 本地世界模型
 * 关键步骤：
 *   1) 若时间、evaluator、generator 均未变化则直接返回，避免重复计算。
 *   2) 确定持球者（自身或可踢球队友）及其战术角色 holder_role。
 *   3) 为可见队友 + 自身逐个查询 TacticalContext 角色，填入
 *      ActionChainGraph::S_teammate_roles（不可见队友保持 TACTICAL_NONE）。
 *   4) 用 evaluator/generator 与 DEFAULT 链长/评估上限构造新的 ActionChainGraph，
 *      并调用其 calculate(wm) 完成动作链搜索。
 */
void
ActionChainHolder::update( const WorldModel & wm )
{
    static GameTime s_update_time( 0, 0 );
    static FieldEvaluator::ConstPtr s_update_evaluator;
    static ActionGenerator::ConstPtr s_update_generator;

    if ( s_update_time == wm.time()
         && s_update_evaluator == M_evaluator
         && s_update_generator == M_generator )
    {
        return;
    }
    s_update_time = wm.time();
    s_update_evaluator = M_evaluator;
    s_update_generator = M_generator;

    // Determine ball holder's tactical role, for 'role perception' evaluation.
    // 中文：确定持球者的战术角色，用于"角色感知"的评估。
    // Ball holder is either self (if kickable) or some kickable teammate
    // 中文：持球者要么是自身（若可踢球），要么是某个可踢球的队友。
    TacticalRole holder_role = TACTICAL_NONE;
    int holder_unum = -1;

    if ( wm.self().isKickable() )
    {
        holder_unum = wm.self().unum();
    }
    else if ( wm.existKickableTeammate()
              && ! wm.teammatesFromBall().empty() )
    {
        // nearest teammate to ball is the ball holder
        // 中文：离球最近的队友即为持球者
        holder_unum = wm.teammatesFromBall().front()->unum();
    }

    if ( holder_unum > 0 )
    {
        holder_role = TacticalContext::instance().evaluate( wm, holder_unum );
    }

    // Fill teammate roles for 'role-aware' field evaluation.
    // 中文：填充队友角色，用于"角色感知"的场地评估。
    // Each player's current TacticalContext role is cached to static array S_teammate_roles,
    // 中文：每名球员当前的 TacticalContext 角色被缓存到静态数组 S_teammate_roles，
    // Lets evaluate_state() replace hardcoded number-position heuristics with real role assignment.
    // 中文：使 evaluate_state() 能用真实的战术角色分配取代硬编码的"号码-位置"启发式。
    // Invisible (stale/unobserved) teammates keep TACTICAL_NONE -- the evaluator treats them as neutral
    // 中文：不可见（过期/未观测到）的队友保持 TACTICAL_NONE —— 评估器将其视为中性
    // (weighted by TACTICAL_HOLD_POSITION).
    // 中文：（按 TACTICAL_HOLD_POSITION 的权重处理）。
    //
    // Note: unlike FormationCoordinator, this is a pure local query --
    // 中文：注意：与 FormationCoordinator 不同，这里是纯本地查询 ——
    // Each player evaluates TacticalContext independently, matching HELIOS's decentralized architecture.
    // 中文：每名球员独立评估 TacticalContext，符合 HELIOS 的去中心化架构。
    {
        for ( int u = 1; u <= 11; ++u )
        {
            ActionChainGraph::S_teammate_roles[u] = TACTICAL_NONE;

            // Evaluate only visible teammates + self
            // 中文：仅评估可见队友 + 自身
            if ( u == wm.self().unum() )
            {
                ActionChainGraph::S_teammate_roles[u]
                    = TacticalContext::instance().evaluate( wm, u );
            }
            else
            {
                // Check if this teammate is visible
                // 中文：检查该队友是否可见
                const AbstractPlayerObject * tm = wm.ourPlayer( u );
                if ( tm && tm->posCount() < 5 )
                {
                    ActionChainGraph::S_teammate_roles[u]
                        = TacticalContext::instance().evaluate( wm, u );
                }
            }
        }
    }

    M_graph = ActionChainGraph::Ptr( new ActionChainGraph( M_evaluator,
                                                           M_generator,
                                                           ActionChainGraph::DEFAULT_MAX_CHAIN_LENGTH,
                                                           ActionChainGraph::DEFAULT_MAX_EVALUATE_LIMIT,
                                                           holder_role ) );
    M_graph->calculate( wm );
}

/*-------------------------------------------------------------------*/
/*!
 * 返回本周期已计算好的动作链图(ActionChainGraph)的 const 引用，
 * 供角色决策查询最优动作序列。
 */

const ActionChainGraph &
ActionChainHolder::graph() const
{
    // Protect against M_graph being null (if update hasn't been called yet)
    // 中文：防止 M_graph 为空（若尚未调用 update）
    if ( !M_graph )
    {
        // Create a temporary dummy graph with minimal valid parameters
        // 中文：用最小有效参数创建临时占位图
        static const ActionChainGraph dummy_graph(
            FieldEvaluator::ConstPtr(),
            ActionGenerator::ConstPtr(),
            ActionChainGraph::DEFAULT_MAX_CHAIN_LENGTH,
            ActionChainGraph::DEFAULT_MAX_EVALUATE_LIMIT,
            TACTICAL_NONE
        );
        return dummy_graph;
    }
    return *M_graph;
}
