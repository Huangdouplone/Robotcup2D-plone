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
 * 文件：actgen_simple_dribble.cpp
 * 所属子系统：chain_action（动作链决策系统）中的候选动作生成器（actgen_*）
 * 作用：实现 ActGen_SimpleDribble，生成"简单带球(simple dribble)"动作候选。
 *       与短带球不同，它在多个方向(ANGLE_DIVS 个)与多个距离(DIST_DIVS 个)上
 *       采样，枚举持球者可能的带球推进目标点，并逐个检查是否会撞上对手。
 * 关键类：ActGen_SimpleDribble（实现 ActionGenerator 接口的 generate 方法）
 * 关键设计点：
 *   1) 与多数生成器相反，它只在"已有动作链路径(path 非空)"时才生成，即带球
 *      作为后续动作而非开局第一步。
 *   2) 用角度网格 × 距离网格枚举目标点，并剔除出界点。
 *   3) 在危险区域（如己方半场深处、靠近边线）限制带球方向，避免冒险。
 *   4) 对每个目标点用本地 state 检查对手能否更快到达，能拦截则放弃该候选。
 *   5) 通过则构造 Dribble 动作与预测状态加入 result。
 */

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "actgen_simple_dribble.h"

#include "dribble.h"
#include "field_analyzer.h"

#include "action_state_pair.h"
#include "predict_state.h"

#include <rcsc/player/world_model.h>
#include <rcsc/common/logger.h>
#include <rcsc/timer.h>

#include <limits>

// #define DEBUG_PRINT

using namespace rcsc;

/*-------------------------------------------------------------------*/
/*!
 * 功能：生成简单带球(simple dribble)动作候选。
 * 参数：
 *   result      - 存放生成的候选动作及对应预测状态（输出）
 *   state       - 当前预测比赛状态（PredictState）
 *   current_wm  - 本地世界模型（WorldModel），用于取当前周期时间
 *   path        - 已展开的动作链路径；本生成器要求 path 非空才生成
 * 关键步骤：
 *   1) 按 GameTime 重置累计动作计数。若 path 为空则直接返回（非第一步）。
 *   2) 以角度网格×距离网格枚举带球目标点，跳过出界点。
 *   3) 在危险区域限制带球方向，避免无谓冒险。
 *   4) 检查每个目标点是否会被对手抢先到达，能拦截则放弃。
 *   5) 通过则估算球速与到达步数，构造 Dribble 动作与预测状态加入 result。
 */
void
ActGen_SimpleDribble::generate( std::vector< ActionStatePair > * result,
                                const PredictState & state,
                                const WorldModel & current_wm,
                                const std::vector< ActionStatePair > & path ) const
{
    static GameTime s_last_call_time( 0, 0 );
    static int s_action_count = 0;

    if ( current_wm.time() != s_last_call_time )
    {
        s_action_count = 0;
        s_last_call_time = current_wm.time();
    }

    if ( path.empty() )
    {
        return;
    }

    const AbstractPlayerObject * holder = state.ballHolder();

    if ( ! holder )
    {
        return;
    }

    const int ANGLE_DIVS = 8;
    const double ANGLE_STEP = 360.0 / ANGLE_DIVS;
    const int DIST_DIVS = 3;
    // v13 R3: was 2 (v12.2, max 3m). Now 3×1.5=4.5m (compromise: v5.1=10m too much, v12.2=3m too dead)
    // 中文：v13 R3: 原 2（v12.2，最大 3m）。现 3×1.5=4.5m（折中：v5.1=10m 过度，v12.2=3m 过死）
    const double DIST_STEP = 1.5;
    // v12.2: was 2.5 (v5.1). Shorter dribble = safer.
    // 中文：v12.2：原为 2.5（v5.1）。更短盘带 = 更安全。

    const ServerParam & SP = ServerParam::i();

    const double max_x= SP.pitchHalfLength() - 1.0;
    const double max_y= SP.pitchHalfWidth() - 1.0;

    const int bonus_step = 2;
    // v12.2: was 3 (v5.1). Less benefit of doubt for dribbler.
    // 中文：v12.2：原为 3（v5.1）。减少盘带者宽容。

    const PlayerType * ptype = holder->playerTypePtr();

    int generated_count = 0;

    for ( int a = 0; a < ANGLE_DIVS; ++a )
    {
        const AngleDeg target_angle = ANGLE_STEP * a;

        if ( holder->pos().x < 16.0
             && target_angle.abs() > 100.0 )
        {
#ifdef DEBUG_PRINT
            dlog.addText( Logger::ACTION_CHAIN,
                          __FILE__": %d: (%.2f %.2f) danger angle(1) %.1f",
                          generated_count,
                          target_angle.degree() );
#endif
            continue;
        }

        if ( holder->pos().x < -36.0
             && holder->pos().absY() < 20.0
             && target_angle.abs() > 45.0 )
        {
#ifdef DEBUG_PRINT
            dlog.addText( Logger::ACTION_CHAIN,
                          __FILE__": %d: (%.2f %.2f) danger angle(2) %.1f",
                          generated_count,
                          target_angle.degree() );
#endif
            continue;
        }

        const Vector2D unit_vec = Vector2D::from_polar( 1.0, target_angle );
        for ( int d = 1; d <= DIST_DIVS; ++d )
        {
            const double holder_move_dist = DIST_STEP * d;
            const Vector2D target_point
                = holder->pos()
                + unit_vec.setLengthVector( holder_move_dist );

            // v13 R3: Allow up to 2.5m backward adjustment (escape pressure), still ban long retreat
            // 中文：v13 R3: 允许 ≤2.5m 后撤调整（摆脱逼抢），仍禁止长距离回带
            if ( target_point.x < holder->pos().x - 2.5 )
            {
                continue;
            }

            if ( target_point.absX() > max_x
                 || target_point.absY() > max_y )
            {
#ifdef DEBUG_PRINT
                dlog.addText( Logger::ACTION_CHAIN,
                              __FILE__": %d: (%.2f %.2f) out of pitch.",
                              generated_count,
                              target_point.x, target_point.y );
#endif
                continue;
            }

            const int holder_reach_step
                = 1 + 1
                // kick + turn
                // 中文：踢球 + 转身
                + ptype->cyclesToReachDistance( holder_move_dist - ptype->kickableArea() * 0.5 );

            //
            // Check for opponents who can reach target point first (abandon if interceptable)
            // 中文：检查目标点附近是否存在能抢先到达的对手（会被拦截则放弃）
            //
            bool exist_opponent = false;
            for ( PlayerCont::const_iterator o = state.opponents().begin();
                  o != state.opponents().end();
                  ++o )
            {
                double opp_move_dist = o->pos().dist( target_point );
                int o_step
                    = 1
                    // turn step
                    // 中文：转身步
                    + o->playerTypePtr()->cyclesToReachDistance( opp_move_dist - ptype->kickableArea() );

                if ( o_step - bonus_step <= holder_reach_step )
                {
                    exist_opponent = true;
                    break;
                }
            }

            if ( exist_opponent )
            {
#ifdef DEBUG_PRINT
                dlog.addText( Logger::ACTION_CHAIN,
                              __FILE__": %d: (%.2f %.2f) exist opponent.",
                              generated_count, target_point.x, target_point.y );
#endif
                continue;
            }

            const double ball_speed = SP.firstBallSpeed( state.ball().pos().dist( target_point ),
                                                         holder_reach_step );

            PredictState::ConstPtr result_state( new PredictState( state,
                                                                   holder_reach_step,
                                                                   holder->unum(),
                                                                   target_point ) );
            CooperativeAction::Ptr action( new Dribble( holder->unum(),
                                                        target_point,
                                                        ball_speed,
                                                        1,
                                                        1,
                                                        holder_reach_step - 2,
                                                        "actgenDribble" ) );
            ++s_action_count;
            ++generated_count;
            action->setIndex( s_action_count );
            result->push_back( ActionStatePair( action, result_state ) );
        }
    }


#ifdef DEBUG_PRINT
    dlog.addText( Logger::ACTION_CHAIN,
                  __FILE__": Dribble path=%d, holder=%d generated=%d/%d",
                  path.size(),
                  holder->unum(),
                  generated_count, s_action_count );
#endif
}
