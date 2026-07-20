// -*-c++-*-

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
 * 文件：actgen_strict_check_pass.cpp
 * 所属子系统：chain_action（动作链决策系统）中的候选动作生成器（actgen_*）
 * 作用：实现 ActGen_StrictCheckPass，生成"严格检查传球(strict check pass)"动作
 *       候选。与普通直传不同，它要求传球路线经过更严格的拦截/封堵检查，更保守、
 *       更安全，常用于需要高可靠性的传球场景。
 * 关键类：ActGen_StrictCheckPass（实现 ActionGenerator 接口的 generate 方法）
 * 关键设计点：
 *   1) 只在动作链第一步（path 为空）生成候选。
 *   2) 调用 StrictCheckPassGenerator 单例，基于本地 WorldModel(wm) 计算严格
 *      检查后的传球路线(courses)。
 *   3) 校验每条路线的目标球员有效且存在于 PredictState 中，否则跳过。
 *   4) 每条合法路线连同预测状态包装成 ActionStatePair 加入结果。
 */

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "actgen_strict_check_pass.h"

#include "strict_check_pass_generator.h"

#include "action_state_pair.h"
#include "predict_state.h"

#include <rcsc/common/logger.h>

//#define DEBUG_PRINT

using namespace rcsc;

/*-------------------------------------------------------------------*/
/*!
 * 功能：生成严格检查传球(strict check pass)动作候选。
 * 参数：
 *   result - 存放生成的候选动作及对应预测状态（输出）
 *   state  - 当前预测比赛状态（PredictState）
 *   wm     - 本地世界模型（WorldModel），提供感知数据
 *   path   - 已展开的动作链路径，空表示第一步
 * 关键步骤：
 *   1) 仅在 path 为空时生成候选。
 *   2) 从 StrictCheckPassGenerator 单例获取基于本地 wm 计算的传球路线列表。
 *   3) 遍历每条路线，校验目标球员有效且存在于预测状态中。
 *   4) 将合法路线连同预测状态加入 result。
 */
void
ActGen_StrictCheckPass::generate( std::vector< ActionStatePair > * result,
                                  const PredictState & state,
                                  const WorldModel & wm,
                                  const std::vector< ActionStatePair > & path ) const
{
    // v5.1: Generate candidates at first TWO steps (was step 0 only)
    // 中文：v5.1: 在链步 0 和 1 生成候选（原仅步 0）
    if ( path.size() > 1 )
    {
        return;
    }

    // Defensive fix: ballHolder may be null.
    // 中文：防御性修复：ballHolder 可能为 null
    if ( ! state.ballHolder() )
    {
        return;
    }

    const std::vector< CooperativeAction::Ptr > &
        courses = StrictCheckPassGenerator::instance().courses( wm );

    //
    // Add strictly-checked pass route candidates to result one by one
    // 中文：将严格检查后的传球路线候选逐一加入结果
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
                          __FILE__": can't pass from %d,"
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
                          __FILE__": can't pass from %d to %d, NULL target player",
                          state.ballHolder()->unum(),
                          (*act)->targetPlayerUnum() );
#endif
            continue;
        }

        result->push_back( ActionStatePair( *act,
                                            new PredictState( state,
                                                              (*act)->durationStep(),
                                                              (*act)->targetPlayerUnum(),
                                                              (*act)->targetPoint() ) ) );
    }
}
