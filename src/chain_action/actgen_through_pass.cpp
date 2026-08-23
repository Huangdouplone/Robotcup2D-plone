// -*-c++-*-

/*
 *Copyright:

 Copyright (C) 2026 FM Plone Team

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

// ============================================================
// ActGen_ThroughPass — WrightEagle fusion mainline Phase 3.2
// 中文：ActGen_ThroughPass — WrightEagle 融合主线 Phase 3.2（直塞生成器）
// 【Purpose】Generate through-pass candidates that lead receivers behind the
//           opponent defense line.
// 中文：【作用】生成穿透对手防线的直塞候选，使接球者处于防线身后。
// 【Design】Estimate opponent defense line X, sample receive points beyond it,
//           pick the nearest valid teammate, verify the pass lane with
//           SimplePassChecker, then emit Pass action candidates.
// 中文：【设计】估算对方防线 X，在其身后采样接球点，选择最近的有效队友，
//           用 SimplePassChecker 验证传球线路，再输出 Pass 动作候选。
// ============================================================

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "actgen_through_pass.h"

#include "pass.h"
#include "simple_pass_checker.h"

#include "action_state_pair.h"
#include "predict_state.h"

#include "../fm_intercept.h"

#include <rcsc/player/world_model.h>
#include <rcsc/common/server_param.h>
#include <rcsc/common/logger.h>
#include <rcsc/math_util.h>

#include <algorithm>
#include <cmath>
#include <vector>

// #define DEBUG_PRINT

using namespace rcsc;

namespace {

/*-------------------------------------------------------------------*/
/*!
  \brief estimate a suitable ball speed for a through pass
  中文：根据传球距离估算合适的出球速度（与 actgen_direct_pass 同风格）
*/
double
s_get_ball_speed_for_pass( const double & distance )
{
    return std::min( ServerParam::i().ballSpeedMax(),
                     std::max( 1.5, distance / 7.0 ) );
}

}

/*-------------------------------------------------------------------*/
/*!
  \brief 构造函数（无特殊成员，默认初始化）
*/
ActGen_ThroughPass::ActGen_ThroughPass()
{

}

/*-------------------------------------------------------------------*/
/*!
  \brief 析构函数（无动态资源，空实现）
*/
ActGen_ThroughPass::~ActGen_ThroughPass()
{

}

/*-------------------------------------------------------------------*/
/*!
  \brief Generate through-pass candidates.
  中文：生成直塞候选。
  守卫（4 道）：
    1) 仅链第一步（直塞是持球者的第一脚决策）
    2) 仅 PlayOn 模式
    3) 仅本机是预测持球者
    4) 球必须已推进到中场附近（避免后场盲目直塞）
*/
void
ActGen_ThroughPass::generate( std::vector< ActionStatePair > * result,
                              const PredictState & state,
                              const WorldModel & wm,
                              const std::vector< ActionStatePair > & path ) const
{
    static const int VALID_PLAYER_THRESHOLD = 10;

    //
    // Guard 1: only the first step of the chain
    // 中文：守卫 1：仅链第一步（直塞是持球者的第一脚决策）
    //
    if ( ! path.empty() )
    {
        return;
    }

    //
    // Guard 2: PlayOn only (same guard style as actgen_hold)
    // 中文：守卫 2：仅 PlayOn 模式（与 actgen_hold 相同的守卫风格）
    //
    if ( state.gameMode().type() != GameMode::PlayOn )
    {
        return;
    }

    //
    // Guard 3: self must be the predicted ball holder
    // 中文：守卫 3：本机必须是预测持球者
    //
    const AbstractPlayerObject * holder = state.ballHolder();
    if ( ! holder
         || holder->unum() != state.self().unum() )
    {
        return;
    }

    const ServerParam & SP = ServerParam::i();
    const Vector2D holder_pos = holder->pos();

    //
    // Guard 4: only generate when the ball has advanced past ~-7.9m (approaching midfield)
    // 中文：守卫 4：球已推进过 x≈-7.9m（接近中场）才生成（避免后场盲目直塞）
    //
    if ( holder_pos.x < - SP.pitchHalfLength() * 0.15 )
    {
        return;
    }

    //
    // Estimate opponent defense line X: average x of known opponent defenders
    // 中文：估算对方防线 X：取已知对方后卫（unum 2-6）的平均 x
    //
    // Use a separate accumulator so the default anchor is NOT mixed into the
    // 中文：使用独立累加变量，避免默认锚点混入后卫 x 求和（否则均值系统性偏深）。
    // average; fall back to the default anchor only when no defender is seen.
    // 中文：仅当未观察到任何后卫时才使用默认锚点。
    double defender_x_sum = 0.0;
    int defender_count = 0;
    for ( PlayerCont::const_iterator o = state.opponents().begin(),
              end = state.opponents().end();
          o != end;
          ++o )
    {
        if ( o->posCount() > VALID_PLAYER_THRESHOLD ) continue;
        if ( o->unum() >= 2 && o->unum() <= 6 )
        {
            defender_x_sum += o->pos().x;
            ++defender_count;
        }
    }
    const double defense_line_x = ( defender_count > 0 )
        ? defender_x_sum / defender_count
        : SP.theirTeamGoalPos().x - 20.0;

    //
    // Sample receive points beyond the defense line (3 lateral positions)
    // 中文：在防线身后采样 3 个横向位置的接球点
    //
    const double receive_x = std::min( defense_line_x + 3.0,
                                       SP.pitchHalfLength() - 2.0 );
    const double sample_y[3] = { -12.0, 0.0, 12.0 };

    const SimplePassChecker pass_check;

    for ( int i = 0; i < 3; ++i )
    {
        Vector2D receive_point( receive_x, sample_y[i] );
        receive_point.y = std::min( std::max( receive_point.y,
                                              -SP.pitchHalfWidth() + 1.0 ),
                                    SP.pitchHalfWidth() - 1.0 );

        //
        // Find the nearest valid teammate to this receive point
        // 中文：找离该接球点最近的有效队友
        //
        const AbstractPlayerObject * receiver = 0;
        double min_dist2 = std::pow( 25.0, 2 );  // 中文：候选半径 25m

        for ( PredictPlayerPtrCont::const_iterator
                  t = state.ourPlayers().begin(),
                  t_end = state.ourPlayers().end();
              t != t_end;
              ++t )
        {
            if ( ! (*t)->isValid() ) continue;
            if ( (*t)->unum() == holder->unum() ) continue;
            if ( (*t)->posCount() > VALID_PLAYER_THRESHOLD ) continue;

            const double d2 = (*t)->pos().dist2( receive_point );
            if ( d2 < min_dist2 )
            {
                min_dist2 = d2;
                receiver = t->get();
            }
        }

        if ( ! receiver )
        {
            continue;  // 中文：该接球点附近无合适队友
        }

        //
        // Verify the pass lane is not intercepted
        // 中文：验证传球线路不会被拦截
        //
        const double dist = ( receive_point - holder_pos ).r();
        const double ball_speed = s_get_ball_speed_for_pass( dist );

        if ( ! pass_check( state, *holder, *receiver, receive_point, ball_speed ) )
        {
#ifdef DEBUG_PRINT
            dlog.addText( Logger::ACTION_CHAIN,
                          "through: can't pass from %d to %d (lane blocked)",
                          holder->unum(), receiver->unum() );
#endif
            continue;
        }

        //
        // Estimate kick steps and total spend time (needed by the race filter)
        // 中文：估算踢球步数与总耗时（竞速过滤需要先知道球到达周期）
        //
        const unsigned long kick_step = 2;
        const unsigned long spend_time
            = calc_length_geom_series( ball_speed,
                                       dist,
                                       SP.ballDecay() )
            + kick_step;

        //
        // Temporal opponent-race safety filter
        // 中文：对手竞速安全过滤（时序维度）
        //
        // SimplePassChecker's opponent test is a static distance ratio; it does
        // 中文：SimplePassChecker 的对手检查是静态距离比，未考虑球到达所需周期。
        // not account for how many cycles the ball needs to arrive. Reuse the
        // 中文：此处复用 fm::opponentInterceptEstimate()（原闲置函数）估算最快
        // fm::opponentInterceptEstimate() helper to estimate how fast the fastest
        // 中文：对手到达接球点的周期，若对手明显快于球则放弃该直塞候选。
        // observed opponent reaches the receive point; reject if it clearly beats
        // 中文：该估算对对手是乐观下界（偏快），故本身就是保守判据；再加小余量，
        // the ball. This only rejects candidates (never adds), so it is a safe,
        // 中文：只否决候选、不新增候选，属安全收紧，误杀时回退基线行为。
        // conservative tightening. (Reuse of previously-dead code.)
        //
        // Phase S8-a（2026-08-24，FM_ENABLE_WE_INTERCEPT）：估算内核换为
        // WrightEagle 解析拦截解 —— 把候选直塞当作飞行中的减速球，对手可
        // 沿线斜插提前截球，直线法看不到这类威胁。WE 模型中球从“现在”起飞，
        // 故对比基准为纯飞行周期（spend_time - kick_step），与旧口径（含
        // kick_step）相比等效收紧约 2 周期，延续 P 系列的保守化方向。
        // 中文：宏关闭时完整回退旧行为。
#ifdef FM_ENABLE_WE_INTERCEPT
        const double opp_reach_est
            = fm::opponentBallInterceptEstimate( wm, holder_pos, receive_point,
                                                 ball_speed,
                                                 11, VALID_PLAYER_THRESHOLD );
        const double ball_travel_cycles
            = static_cast< double >( spend_time ) - static_cast< double >( kick_step );
        if ( opp_reach_est + 1.0 < ball_travel_cycles )
        {
#ifdef DEBUG_PRINT
            dlog.addText( Logger::ACTION_CHAIN,
                          "through: to %d rejected, opp beats ball [WE] "
                          "(opp_est=%.1f travel=%.1f)",
                          receiver->unum(), opp_reach_est, ball_travel_cycles );
#endif
            continue;
        }
#else
        const double opp_reach_est
            = fm::opponentInterceptEstimate( wm, receive_point,
                                             11, VALID_PLAYER_THRESHOLD );
        if ( opp_reach_est + 1.0 < static_cast< double >( spend_time ) )
        {
#ifdef DEBUG_PRINT
            dlog.addText( Logger::ACTION_CHAIN,
                          "through: to %d rejected, opp beats ball "
                          "(opp_est=%.1f spend=%lu)",
                          receiver->unum(), opp_reach_est, spend_time );
#endif
            continue;
        }
#endif

        //
        // Build the Pass action and the predicted state
        // 中文：构造 Pass 动作与预测状态
        //
        PredictState::ConstPtr result_state( new PredictState( state,
                                                               spend_time,
                                                               receiver->unum(),
                                                               receive_point ) );

        CooperativeAction::Ptr action( new Pass( holder->unum(),
                                                 receiver->unum(),
                                                 receive_point,
                                                 ball_speed,
                                                 spend_time,
                                                 kick_step,
                                                 false,
                                                 "actgenThrough" ) );

        result->push_back( ActionStatePair( action, result_state ) );

#ifdef DEBUG_PRINT
        dlog.addText( Logger::ACTION_CHAIN,
                      "through: #%d -> #%d at (%.1f %.1f) step=%lu",
                      holder->unum(), receiver->unum(),
                      receive_point.x, receive_point.y, spend_time );
#endif
    }
}
