// -*-c++-*-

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
 * 文件：actgen_cross.cpp
 * 所属子系统：chain_action（动作链决策系统）中的候选动作生成器（actgen_*）
 * 作用：实现 ActGen_Cross，作为动作链候选生成器之一，专门生成"传中(cross)"
 *       动作的候选。传中是指将球斜线传入禁区附近，给队友创造射门机会。
 * 关键类：ActGen_Cross（实现 ActionGenerator 接口的 generate 方法）
 * 关键设计点：
 *   1) 只在动作链第一步（path 为空）生成候选，避免重复展开传中。
 *   2) 调用 CrossGenerator 单例，基于本地 WorldModel(wm) 预先算好的传中
 *      路线(courses)，把每条可行路线包装成 ActionStatePair 加入结果。
 *   3) 要求目标球员有效且存在于 PredictState 中，否则跳过该候选。
 *   4) 每个候选都附带一个"预测状态" PredictState（缩短 3 步补偿动作耗时），
 *      供动作链后续评估使用。
 */

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "actgen_cross.h"

#include "cross_generator.h"

#include "action_state_pair.h"
#include "predict_state.h"

#include <rcsc/common/logger.h>

//#define DEBUG_PRINT

using namespace rcsc;

/*-------------------------------------------------------------------*/
/*!
 * 功能：生成传中(cross)动作候选。
 * 参数：
 *   result - 用于存放生成的候选动作及对应预测状态（输出）
 *   state  - 当前预测比赛状态（PredictState），包含持球者等信息
 *   wm     - 本地世界模型（WorldModel），提供球/队友/对手等感知数据
 *   path   - 已展开的动作链路径，空表示当前为第一步
 * 关键步骤：
 *   1) 仅在 path 为空（即动作链第一步）时生成，避免重复。
 *   2) 从 CrossGenerator 单例获取基于本地 wm 计算的传中路线列表。
 *   3) 遍历每条路线，校验目标球员有效且存在于预测状态中。
 *   4) 将合法路线连同预测状态（缩短 3 步以补偿动作耗时）加入 result。
 */
void
ActGen_Cross::generate( std::vector< ActionStatePair > * result,
                        const PredictState & state,
                        const WorldModel & wm,
                        const std::vector< ActionStatePair > & path ) const
{
    // Generate candidates only at first chain step (avoid duplicate cross expansion)
    // 中文：仅在动作链第一步生成候选（避免重复展开传中）
    if ( ! path.empty() )
    {
        return;
    }

    // Defensive fix: ballHolder may be null.
    // 中文：防御性修复：ballHolder 可能为 null
    if ( ! state.ballHolder() )
    {
        return;
    }

    const std::vector< CooperativeAction::Ptr > & courses = CrossGenerator::instance().courses( wm );

    //
    // Add cross route candidates to result one by one
    // 中文：将传中路线候选逐一加入结果
    //
    const std::vector< CooperativeAction::Ptr >::const_iterator end = courses.end();
    for ( std::vector< CooperativeAction::Ptr >::const_iterator act = courses.begin();
          act != end;
          ++act )
    {
        if ( (*act)->targetPlayerUnum() == Unum_Unknown )
        {
#ifdef DEBUG_PRINT
            dlog.addText( Logger::ACTION_CHAIN,
                          __FILE__": can't cross from %d,"
                          " target invalid",
                          state.ballHolder()->unum() );
#endif
            continue;
        }

        const AbstractPlayerObject * target_player = state.ourPlayer( (*act)->targetPlayerUnum() );

        if ( ! target_player )
        {
#ifdef DEBUG_PRINT
            dlog.addText( Logger::ACTION_CHAIN,
                          __FILE__": can't cross from %d to %d, NULL target player",
                          state.ballHolder()->unum(),
                          (*act)->targetPlayerUnum() );
#endif
            continue;
        }

        result->push_back( ActionStatePair( *act,
                                            new PredictState( state,
                                                              std::max( (*act)->durationStep() - 3, 1 ),
                                                              (*act)->targetPlayerUnum(),
                                                              (*act)->targetPoint() ) ) );
    }
}
