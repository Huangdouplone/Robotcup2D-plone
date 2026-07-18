// -*-c++-*-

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
 *本文件作用：定义"场面评价器"抽象基类 FieldEvaluator，作为函数对象（重载 operator()）
 *           用于给动作链搜索中的某个预测状态（及已走过的动作路径）打分，指导动作链择优。
 *所属子系统：chain_action 动作链决策系统。
 *关键类：FieldEvaluator——持有 Ptr/ConstPtr 智能指针别名；保护构造函数禁止直接实例化；
 *           纯虚 operator()(state, path) 以 PredictState 与 path 为参数，返回评价分值。
 *关键设计点：
 *  - 评价器从本地 WorldModel 推演出的 PredictState 读取信息（去中心化，不使用全局单例），
 *    具体评分逻辑（进攻/防守/控球等）在派生类中实现。
 *  - 返回 double 分值越高，表示该预测状态越优，供动作链图搜索挑选最佳动作序列。
 */

#ifndef RCSC_PLAYER_FIELD_EVALUATOR_H
#define RCSC_PLAYER_FIELD_EVALUATOR_H

/////////////////////////////////////////////////////////////////////

#include "cooperative_action.h"
#include "predict_state.h"
#include "action_state_pair.h"

#include <rcsc/player/world_model.h>

#include <boost/shared_ptr.hpp>

#include <vector>

/*!
  \class FieldEvaluator
  \brief 场面评价器抽象基类（函数对象）
*/
class FieldEvaluator {
public:

    typedef boost::shared_ptr< FieldEvaluator > Ptr;
    //!< !< pointer type alias
    //!< 中文：指针类型别名
    typedef boost::shared_ptr< const FieldEvaluator > ConstPtr;
    //!< !< const pointer type alias
    //!< 中文：常量指针类型别名

protected:
    /*!
      \brief 受保护构造函数，禁止直接实例化本抽象类
     */
    FieldEvaluator()
      { }

public:
    /*!
      \brief 虚析构函数
     */
    virtual
    ~FieldEvaluator()
      { }

    /*!
      \brief 评价函数：对给定预测状态与已走过路径打分
      \return 该世界模型（预测状态）的评价分值
     */
    virtual
    double operator() ( const PredictState & state,
                        const std::vector< ActionStatePair > & path ) const = 0;
};

#endif
