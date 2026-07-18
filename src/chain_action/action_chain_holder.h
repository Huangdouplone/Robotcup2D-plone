// -*-c++-*-

/*!
  \file action_chain_holder.h
  \brief 已计算动作链（chain action）的持有者头文件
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
 *本文件作用：定义 ActionChainHolder，作为"已计算出的动作链"的持有者（单例），在决策
 *           周期中构建 ActionChainGraph、计算最优动作链，并向各行为（如 Bhv_ChainAction）
 *           提供结果图。
 *所属子系统：chain_action 动作链决策系统（结果持有 / 装配层）。
 *关键类：ActionChainHolder——单例，提供 instance()/i()；持有 M_graph（动作链图）、
 *           M_evaluator（评价器）、M_generator（动作生成器）；对外提供 set*、field*、update、
 *           graph 等接口。
 *关键设计点：
 *  - 本队采用去中心化架构（严禁 Ball::i()/WorldModel::i() 等全知全局单例），但
 *    ActionChainHolder::i() 属于"允许的单例"：它仅在本机内共享由本地 wm 计算出的动作链
 *    结果，不持有任何全知全局世界状态。
 *  - update(wm) 以本地 WorldModel 更新：在构造 ActionChainGraph 前填充其静态角色表
 *    （S_teammate_roles 等），并触发链搜索计算。
 *  - 调用方（如 Bhv_ChainAction）通过 graph() 取得结果图，只读访问最优动作链。
 */

/////////////////////////////////////////////////////////////////////

#ifndef ACTION_CHAIN_HOLDER_H
#define ACTION_CHAIN_HOLDER_H

namespace rcsc {
class WorldModel;
}

#include "action_chain_graph.h"
#include "field_evaluator.h"
#include "action_generator.h"

class ActionChainHolder {

private:
    ActionChainGraph::Ptr M_graph;
    //!< !< computed action chain graph
    //!< 中文：已计算的动作链图
    FieldEvaluator::ConstPtr M_evaluator;
    //!< !< state evaluator
    //!< 中文：状态评价器
    ActionGenerator::ConstPtr M_generator;
    //!< !< Action-state generator
    //!< 中文：动作-状态生成器

private:
    /*!
      \brief 私有构造函数，禁止除单例外的实例化
     */
    ActionChainHolder();

    /*!
      \brief 私有拷贝构造函数，禁止拷贝
     */
    ActionChainHolder( const ActionChainHolder & );

    /*!
      \brief 私有赋值运算符，禁止赋值
     */
    const ActionChainHolder & operator=( const ActionChainHolder & );

public:
    // ! Get singleton (mutable) reference
    // 中文：! 获取单例（可修改）引用
    static
    ActionChainHolder & instance();

    // ! Get singleton (read-only) reference (one of the few allowed team singletons)
    // 中文：! 获取单例（只读）引用（本队允许的少数单例之一）
    static
    const
    ActionChainHolder & i();


public:
    // ! Set the state evaluator
    // 中文：! 设置状态评价器
    void setFieldEvaluator( const FieldEvaluator::ConstPtr & evaluator );
    // ! Set the action-state generator
    // 中文：! 设置动作-状态生成器
    void setActionGenerator( const ActionGenerator::ConstPtr & generator );

    // ! Get the current evaluator
    // 中文：! 获取当前评价器
    FieldEvaluator::ConstPtr fieldEvaluator() const;
    // ! Get the current action generator
    // 中文：! 获取当前动作生成器
    ActionGenerator::ConstPtr actionGenerator() const;

    // ! Update with local WorldModel (wm): fill the role table and trigger chain-search computation
    // 中文：! 用本地 WorldModel（wm）更新：填充角色表并触发链搜索计算
    void update( const rcsc::WorldModel & wm );

    // ! Get the computed action-chain graph (read-only)
    // 中文：! 获取已计算的动作链图（只读）
    const ActionChainGraph & graph() const;
};

#endif
