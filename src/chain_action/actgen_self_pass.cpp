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
 * 文件：actgen_self_pass.cpp
 * 所属子系统：chain_action（动作链决策系统）中的候选动作生成器（actgen_*）
 * 作用：实现 ActGen_SelfPass，生成"自己向前趟球跑位(self pass)"动作候选。
 *       自传指持球者把球轻推到前方空当，随后自身快速追球，常用于摆脱逼抢、向前推进。
 * 关键类：ActGen_SelfPass（实现 ActionGenerator 接口的 generate 方法）
 * 关键设计点：
 *   1) 只在动作链第一步（path 为空）生成候选。
 *   2) 仅在 PlayOn 或点球模式等正常比赛状态下才生成，其余状态跳过。
 *   3) 调用 SelfPassGenerator 单例，基于本地 WorldModel(wm) 计算自传路线，
 *      每条路线包装成 ActionStatePair 加入结果。
 */

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "actgen_self_pass.h"

#include "self_pass_generator.h"

#include "action_state_pair.h"
#include "predict_state.h"

#include <rcsc/player/world_model.h>
#include <rcsc/common/logger.h>

using namespace rcsc;

/*-------------------------------------------------------------------*/
/*!
 * 功能：生成自传(self pass)向前跑位动作候选。
 * 参数：
 *   result - 存放生成的候选动作及对应预测状态（输出）
 *   state  - 当前预测比赛状态（PredictState）
 *   wm     - 本地世界模型（WorldModel），提供感知数据
 *   path   - 已展开的动作链路径，空表示第一步
 * 关键步骤：
 *   1) 仅在 path 为空时生成候选。
 *   2) 检查比赛模式为 PlayOn 或点球模式才继续，其余直接返回。
 *   3) 从 SelfPassGenerator 单例获取基于本地 wm 计算的自传路线列表。
 *   4) 将每条路线连同预测状态加入 result。
 */
void
ActGen_SelfPass::generate( std::vector< ActionStatePair > * result,
                           const PredictState & state,
                           const WorldModel & wm,
                           const std::vector< ActionStatePair > & path ) const
{
    // Generate candidates only at the first step of the action chain
    // 中文：仅在动作链第一步生成候选
    if ( ! path.empty() )
    {
        return;
    }

    //
    // Check play mode
    // 中文：检查比赛模式
    //
    if ( state.gameMode().type() != GameMode::PlayOn
         && ! state.gameMode().isPenaltyKickMode() )
    {
        return;
    }

    //
    // get self-pass route table
    // 中文：获取自传路线表
    //
    const std::vector< CooperativeAction::Ptr > &
        cont = SelfPassGenerator::instance().courses( wm );

    //
    // Add self-pass candidate
    // 中文：加入自传候选
    //
    const std::vector< CooperativeAction::Ptr >::const_iterator end = cont.end();
    for ( std::vector< CooperativeAction::Ptr >::const_iterator act = cont.begin();
          act != end;
          ++act )
    {
        // Fix: guard against Unum_Unknown — PredictState indexes by
        // (unum - 1); -1 would write to M_our_players[-2] (UB). The other
        // generators (actgen_cross / strict_check_pass) already filter this.
        // 中文：修复：过滤 Unum_Unknown —— PredictState 按 unum-1 下标索引，
        // -1 会写到 M_our_players[-2]（未定义行为）。其他生成器已有此过滤。
        if ( (*act)->targetPlayerUnum() == Unum_Unknown )
        {
            continue;
        }
        result->push_back( ActionStatePair( *act,
                                            new PredictState( state,
                                                              (*act)->durationStep(),
                                                              (*act)->targetPlayerUnum(),
                                                              (*act)->targetPoint() ) ) );
    }
}
