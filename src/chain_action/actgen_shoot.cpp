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
 * 文件：actgen_shoot.cpp
 * 所属子系统：chain_action（动作链决策系统）中的候选动作生成器（actgen_*）
 * 作用：实现 ActGen_Shoot，生成"射门(shoot)"动作候选。它判断当前持球者是否
 *       具备起脚射门的条件（位置精度足够、射门角度不被对手封堵），若可行则
 *       生成一个把球以最大球速射向对方球门的候选动作。
 * 关键类：ActGen_Shoot（实现 ActionGenerator 接口的 generate 方法）
 * 关键设计点：
 *   1) 仅当持球者位置精度(posCount)足够且无 ghost 时才考虑射门。
 *   2) 用本地 wm 构造对手(含未知球员)集合，调用 FieldAnalyzer::can_shoot_from
 *      判断射门线路是否被封堵。
 *   3) 射门耗时按"到对方球门的距离 / 1.5"估算，目标点为对方球门中心。
 */

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "actgen_shoot.h"

#include "field_analyzer.h"

#include "shoot.h"
#include "action_state_pair.h"
#include "predict_state.h"

#include <rcsc/common/server_param.h>
#include <rcsc/common/logger.h>

//#define DEBUG_PRINT

using namespace rcsc;

static const int VALID_PLAYER_THRESHOLD = 10;

/*-------------------------------------------------------------------*/
/*!
 * 功能：生成射门(shoot)动作候选。
 * 参数：
 *   result - 存放生成的候选动作及对应预测状态（输出）
 *   state  - 当前预测比赛状态（PredictState）
 *   wm     - 本地世界模型（WorldModel），用于获取对手信息
 *   path   - 已展开的动作链路径（本生成器不使用）
 * 关键步骤：
 *   1) 检查持球者位置精度与是否为 ghost，精度过低则放弃。
 *   2) 基于本地 wm 取得对手集合，调用 FieldAnalyzer::can_shoot_from 判断
 *      射门角度是否被封堵。
 *   3) 可行则估算射门耗时，构造 Shoot 动作与对应预测状态加入 result。
 */
void
ActGen_Shoot::generate( std::vector< ActionStatePair > * result,
                        const PredictState & state,
                        const WorldModel & wm,
                        const std::vector< ActionStatePair > & ) const
{
    const AbstractPlayerObject * holder = state.ballHolder();

    // Defensive fix: ballHolder() may return nullptr (no holder in predicted state).
    // 中文：防御性修复：ballHolder() 可能返回 nullptr（预测状态中无持球者）
    // Dereferencing without check causes SIGSEGV crash
    // 中文：未检查即解引用会导致 SIGSEGV 崩溃
    if ( ! holder )
    {
        return;
    }

    // v13 R2: Relaxed from 22m to 25m (22m too strict; 30m caused 38.7m waste shots)
    // 中文：v13 R2: 从 22m 放宽到 25m（22m 过严；30m 会导致 38.7m 废远射）
    if ( holder->pos().dist( ServerParam::i().theirTeamGoalPos() ) > 25.0 )
    {
        return;
    }

    if ( holder->posCount() > VALID_PLAYER_THRESHOLD
         || holder->isGhost() )
    {
#ifdef DEBUG_PRINT
        dlog.addText( Logger::RECURSIVE,
                      "shoot: unum %d can't shoot, pos accuracy low",
                      holder->unum() );
#endif
        return;
    }


    AbstractPlayerCont opponents
        = state.getPlayerCont( new OpponentOrUnknownPlayerPredicate( wm ) );

    if ( ! FieldAnalyzer::can_shoot_from( holder->unum() == wm.self().unum(),
                                          holder->pos(),
                                          opponents,
                                          VALID_PLAYER_THRESHOLD ) )
    {
        //
        // Shot blocked: deemed unshootable
        // 中文：射门被封堵：判断为不可射门
        //
#ifdef DEBUG_PRINT
        dlog.addText( Logger::RECURSIVE,
                      "shoot: unum %d can't shoot",
                      holder->unum() );
#endif
        return;
    }


    //
    // Shooting viable
    // 中文：射门可行
    //
#ifdef DEBUG_PRINT
    dlog.addText( Logger::RECURSIVE,
                  "shoot: unum %d OK",
                  holder->unum() );
#endif

    // v5.1: Multi-direction shoot candidates — center, left post, right post
    // 中文：v5.1: 多方向射门候选 — 门中心、左柱、右柱
    const Vector2D goal = ServerParam::i().theirTeamGoalPos();
    const double ghw = ServerParam::i().goalHalfWidth();

    // v14 O1: Determine which post is furthest from opponent GK (open angle)
    // 中文：v14 O1: 判断哪个门柱离对方门将最远（最开阔角度）
    double gk_y = 0.0;
    for ( const auto & opp : wm.opponents() )
    {
        if ( opp.unum() == 1 && opp.posCount() <= 10 )
        {
            gk_y = opp.pos().y;
            break;
        }
    }
    // Far post = opposite side from GK
    // 中文：远柱 = 门将反侧
    const double far_post_y = ( gk_y >= 0.0 ) ? -( ghw - 0.8 ) : ( ghw - 0.8 );
    const Vector2D far_post_target = goal + Vector2D( 0.0, far_post_y );

    // 4 candidates: far post (priority), center, left post, right post
    // 中文：4 个候选：远柱（优先）、门中心、左柱、右柱
    const Vector2D targets[4] = {
        far_post_target,
        goal,
        goal + Vector2D( 0.0, -( ghw - 1.0 ) ),
        goal + Vector2D( 0.0,  ( ghw - 1.0 ) )
    };

    for ( int i = 0; i < 4; ++i )
    {
        const double dist = holder->pos().dist( targets[i] );
        const double speed = ( dist < 18.0 )
            ? ServerParam::i().ballSpeedMax() * 0.80
            : ServerParam::i().ballSpeedMax() * 0.95;
        const long spend_time = static_cast<long>( dist / 1.5 );

        PredictState::ConstPtr result_state( new PredictState( state,
                                                               spend_time,
                                                               targets[i] ) );
        CooperativeAction::Ptr action( new Shoot( holder->unum(),
                                                  targets[i],
                                                  speed,
                                                  spend_time,
                                                  1,
                                                  "shoot" ) );
        result->push_back( ActionStatePair( action, result_state ) );
    }
}
