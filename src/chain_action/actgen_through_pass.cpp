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
//
// Phase S9-2（2026-08-24，FM_ENABLE_THROUGH_RACE_ONLY）：S9 诊断批证明
// SimplePassChecker 静态走廊以 99.86% 否决全部候选——其"线路上不得有对手"
// 的语义与"把球传向防线身后的空间"结构性冲突（线路必须穿过防线本身）。
// 宏开启时本生成器不再做静态线路检查，安全性完全交给时序竞速过滤；
// 宏关闭时完整回退基线行为。
// 中文：同上。
//
// Phase S9-3（2026-08-25，FM_ENABLE_THROUGH_GAP）：目标点几何重构——
// 按可见防线的真实空档采样（≤2 个，需距最近对手 ≥5m）、接应者限定前场
// 跑动位（unum≥7、≤20m）、接受判据改为对决式（跑动者赢追防 + 球不早到
// 太多）。候选硬上限 2 个，杜绝 S9-2 式搜索扰动。宏关闭完整回退基线。
// 中文：同上。
//
// Phase S9-5a/b（2026-08-26~27，GAP 分支内参数）：对决余量调参。
// S9-5a 把 +1.0 改 +2.0 方向搞反（放宽→C 批 acc 84→119、KPI 全恶化），
// S9-5b 修正为 -1.0（要求跑动者快追防 ≥1 周期才接受），真正收紧。
// 中文：同上。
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
#include "../fm_through_diag.h"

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

    // S9 diagnostics: funnel counters (no-ops unless FM_ENABLE_THROUGH_DIAG)
    // 中文：S9 诊断：漏斗计数器（未定义 FM_ENABLE_THROUGH_DIAG 时为空操作）
    FM_TD_BEGIN( wm.time().cycle() );
    FM_TD_MAYBE_FLUSH( state.self().unum(), wm.time().cycle() );

    //
    // Guard 1: only the first step of the chain
    // 中文：守卫 1：仅链第一步（直塞是持球者的第一脚决策）
    //
    if ( ! path.empty() )
    {
        FM_TD_GUARD( 1 );
        return;
    }

    //
    // Guard 2: PlayOn only (same guard style as actgen_hold)
    // 中文：守卫 2：仅 PlayOn 模式（与 actgen_hold 相同的守卫风格）
    //
    if ( state.gameMode().type() != GameMode::PlayOn )
    {
        FM_TD_GUARD( 2 );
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
        FM_TD_GUARD( 3 );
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
        FM_TD_GUARD( 4 );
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

    // S9 diagnostics: average defense line over guard-passing invocations
    // 中文：S9 诊断：统计通过守卫调用的防线 x 均值
    FM_TD_DEFENSE_LINE( defense_line_x );

    //
    // Sample receive points beyond the defense line
    // 中文：在防线身后采样接球点（基线为固定三点；S9-3 为真实空档，≤2 点）
    //
    const double receive_x = std::min( defense_line_x + 3.0,
                                       SP.pitchHalfLength() - 2.0 );

    std::vector< Vector2D > targets;

#if defined(FM_ENABLE_THROUGH_GAP)
    {
        // S9-3: sample at real gaps of the visible defensive line. Build
        // midpoints between adjacent defenders plus the two flanks 8 m
        // outside the widest defenders; each candidate must be ≥5 m clear
        // of EVERY opponent (goalkeeper included). Keep the two clearest.
        // 中文：S9-3 空档采样：取可见后卫（unum 2-6）相邻空档中点与两翼
        // 外扩 8m 点；每个候选须距所有对手（含门将）≥5m；保留最空的两个。
        std::vector< double > def_y;
        for ( PlayerCont::const_iterator o = state.opponents().begin(),
                  o_end = state.opponents().end();
              o != o_end;
              ++o )
        {
            if ( o->posCount() > VALID_PLAYER_THRESHOLD ) continue;
            if ( o->unum() >= 2 && o->unum() <= 6 )
            {
                def_y.push_back( o->pos().y );
            }
        }

        std::vector< double > cand_y;
        if ( ! def_y.empty() )
        {
            std::sort( def_y.begin(), def_y.end() );
            for ( std::size_t k = 0; k + 1 < def_y.size(); ++k )
            {
                const double mid = ( def_y[k] + def_y[k + 1] ) * 0.5;
                if ( cand_y.empty() || std::fabs( cand_y.back() - mid ) > 0.5 )
                {
                    cand_y.push_back( mid );
                }
            }
            const double flank_lo = def_y.front() - 8.0;
            const double flank_hi = def_y.back() + 8.0;
            if ( cand_y.empty() || std::fabs( cand_y.back() - flank_lo ) > 0.5 )
            {
                cand_y.push_back( flank_lo );
            }
            if ( cand_y.empty() || std::fabs( cand_y.back() - flank_hi ) > 0.5 )
            {
                cand_y.push_back( flank_hi );
            }
        }
        else
        {
            // no defender seen: fall back to the baseline three lanes
            // 中文：无可见后卫时回退基线三车道。
            cand_y.push_back( -12.0 );
            cand_y.push_back( 0.0 );
            cand_y.push_back( 12.0 );
        }

        FM_TD_GAP_RAW( static_cast< int >( cand_y.size() ) );

        const double y_lo = -SP.pitchHalfWidth() + 1.0;
        const double y_hi =  SP.pitchHalfWidth() - 1.0;

        int n_cleared = 0;
        double best_d2 = -1.0;
        double second_d2 = -1.0;
        Vector2D best_p( 0.0, 0.0 );
        Vector2D second_p( 0.0, 0.0 );

        for ( std::size_t k = 0; k < cand_y.size(); ++k )
        {
            Vector2D p( receive_x,
                        std::min( std::max( cand_y[k], y_lo ), y_hi ) );

            double nearest2 = 1.0e9;
            for ( PlayerCont::const_iterator o = state.opponents().begin(),
                      o_end = state.opponents().end();
                  o != o_end;
                  ++o )
            {
                if ( o->posCount() > VALID_PLAYER_THRESHOLD ) continue;
                const double d2 = o->pos().dist2( p );
                if ( d2 < nearest2 ) nearest2 = d2;
            }

            if ( nearest2 < 5.0 * 5.0 )
            {
                continue;
            }

            ++n_cleared;
            if ( nearest2 > best_d2 )
            {
                second_d2 = best_d2; second_p = best_p;
                best_d2 = nearest2;  best_p = p;
            }
            else if ( nearest2 > second_d2 )
            {
                second_d2 = nearest2; second_p = p;
            }
        }

        FM_TD_GAP_OK( n_cleared );
        if ( n_cleared > 0 ) targets.push_back( best_p );
        if ( n_cleared > 1 ) targets.push_back( second_p );
    }
#else
    {
        const double sample_y[3] = { -12.0, 0.0, 12.0 };
        for ( int i = 0; i < 3; ++i )
        {
            Vector2D p( receive_x, sample_y[i] );
            p.y = std::min( std::max( p.y,
                                      -SP.pitchHalfWidth() + 1.0 ),
                            SP.pitchHalfWidth() - 1.0 );
            targets.push_back( p );
        }
    }
#endif

#if !defined(FM_ENABLE_THROUGH_RACE_ONLY) && !defined(FM_ENABLE_THROUGH_GAP)
        //
        // Static lane check (baseline only). S9-2/S9-3 disable this for the
        // through generator: its corridor semantics veto balls played INTO
        // the space behind a defended line almost by construction (99.86%
        // rejection measured in the S9 diagnostic batch). Safety moves to
        // the temporal filters below instead.
        // 中文：静态线路检查（仅基线）。S9-2/S9-3 对直塞生成器停用：其
        // 走廊语义对"传向防线身后空间"近乎必然否决（S9 诊断批实测
        // 99.86%）；安全性改由下方时序过滤承担。
        const SimplePassChecker pass_check;
#endif

    for ( std::vector< Vector2D >::const_iterator
              tp = targets.begin(),
              tp_end = targets.end();
          tp != tp_end;
          ++tp )
    {
        FM_TD_SAMPLE();

        const Vector2D & receive_point = *tp;

        //
        // Find the nearest valid teammate to this receive point
        // 中文：找离该接球点最近的有效队友（S9-3 限定前场跑动位）
        //
        const AbstractPlayerObject * receiver = 0;
#if defined(FM_ENABLE_THROUGH_GAP)
        double min_dist2 = std::pow( 20.0, 2 );  // 中文：候选半径 20m（S9-3）
#else
        double min_dist2 = std::pow( 25.0, 2 );  // 中文：候选半径 25m
#endif

        for ( PredictPlayerPtrCont::const_iterator
                  t = state.ourPlayers().begin(),
                  t_end = state.ourPlayers().end();
              t != t_end;
              ++t )
        {
            if ( ! (*t)->isValid() ) continue;
            if ( (*t)->unum() == holder->unum() ) continue;
            if ( (*t)->posCount() > VALID_PLAYER_THRESHOLD ) continue;
#if defined(FM_ENABLE_THROUGH_GAP)
            if ( (*t)->unum() < 7 ) continue;  // 中文：仅前场跑动位（S9-3）
#endif

            const double d2 = (*t)->pos().dist2( receive_point );
            if ( d2 < min_dist2 )
            {
                min_dist2 = d2;
                receiver = t->get();
            }
        }

        if ( ! receiver )
        {
            FM_TD_NO_RECEIVER();
            continue;  // 中文：该接球点附近无合适队友
        }

        // runner travel to the receive point (duel criterion, S9-3 only)
        // 中文：接应者到接球点的跑动距离（仅 S9-3 对决判据使用）
#if defined(FM_ENABLE_THROUGH_GAP)
        const double recv_run_dist = std::sqrt( min_dist2 );
#endif

        //
        // Verify the pass lane is not intercepted
        // 中文：验证传球线路不会被拦截
        //
        const double dist = ( receive_point - holder_pos ).r();
        const double ball_speed = s_get_ball_speed_for_pass( dist );

#if !defined(FM_ENABLE_THROUGH_RACE_ONLY) && !defined(FM_ENABLE_THROUGH_GAP)
        if ( ! pass_check( state, *holder, *receiver, receive_point, ball_speed ) )
        {
            FM_TD_LANE_BLOCKED();
#ifdef DEBUG_PRINT
            dlog.addText( Logger::ACTION_CHAIN,
                          "through: can't pass from %d to %d (lane blocked)",
                          holder->unum(), receiver->unum() );
#endif
            continue;
        }
#endif // lane check (baseline only)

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

        // S9 diagnostics: candidate reached the race filter
        // 中文：S9 诊断：候选到达竞速过滤
        FM_TD_RACE_CHECKED();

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
        //
        // Phase S9-2：FM_ENABLE_THROUGH_RACE_ONLY 开启时，本过滤是该
        // 生成器唯一的安全筛（静态线路检查已停用）；其暴露量即实验暴露量。
        // 中文：同上。
#ifdef FM_ENABLE_THROUGH_GAP
        //
        // S9-3 duel acceptance: our runner must win the race against the
        // fastest chaser, and the ball must not arrive too early relative
        // to the runner (it would sit still and be collected).
        // 中文：S9-3 对决式接受：我方跑动者须赢下与最快追防者的竞速，
        // 且球相对跑动者不得早到太多（否则停在原地被收走）。
        //
        const double opp_reach_est
            = fm::opponentInterceptEstimate( wm, receive_point,
                                             11, VALID_PLAYER_THRESHOLD );
        const double ball_flight
            = static_cast< double >( spend_time )
            - static_cast< double >( kick_step );
        const PlayerType * runner_type = receiver->playerTypePtr();
        const double runner_speed
            = ( runner_type ? runner_type->realSpeedMax() : 1.0 );
        const double recv_arrival
            = recv_run_dist / ( runner_speed > 0.1 ? runner_speed : 0.1 )
            + 2.0;  // 中文：反应与起步延迟余量

        // S9-5b: correct the direction error of S9-5a. The original +1.0
        // ALLOWED the runner to be up to 1 cycle SLOWER than the chaser
        // (reject only if slower by >1). S9-5a's +2.0 loosened further
        // (C batch: acc 84→119, KPIs all worsened). The correct tightening
        // is -1.0: require the runner to be at least 1 cycle FASTER than
        // the chaser — actually win the race, not "almost lose it".
        // 中文：S9-5b 修正 S9-5a 方向错误。原 +1.0 允许跑动者比追防者慢
        // 最多 1 周期；S9-5a 的 +2.0 进一步放宽（C 批 acc 84→119、KPI 全
        // 面恶化）。正确收紧为 -1.0：要求跑动者至少快追防者 1 周期。
        if ( recv_arrival > opp_reach_est - 1.0 )
        {
            FM_TD_DUEL_RECV_LOST();
#ifdef DEBUG_PRINT
            dlog.addText( Logger::ACTION_CHAIN,
                          "through[gap]: to %d duel lost "
                          "(recv=%.1f opp=%.1f)",
                          receiver->unum(), recv_arrival, opp_reach_est );
#endif
            continue;
        }

        if ( ball_flight > recv_arrival + 3.0 )
        {
            FM_TD_DUEL_BALL_LATE();
#ifdef DEBUG_PRINT
            dlog.addText( Logger::ACTION_CHAIN,
                          "through[gap]: to %d ball mismatched vs runner "
                          "(flight=%.1f recv=%.1f)",
                          receiver->unum(), ball_flight, recv_arrival );
#endif
            continue;
        }
#else /* baseline / S9-2 race filter */
#ifdef FM_ENABLE_WE_INTERCEPT
        const double opp_reach_est
            = fm::opponentBallInterceptEstimate( wm, holder_pos, receive_point,
                                                 ball_speed,
                                                 11, VALID_PLAYER_THRESHOLD );
        const double ball_travel_cycles
            = static_cast< double >( spend_time ) - static_cast< double >( kick_step );
        if ( opp_reach_est + 1.0 < ball_travel_cycles )
        {
            FM_TD_RACE_REJECTED( ball_travel_cycles - opp_reach_est );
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
            FM_TD_RACE_REJECTED( static_cast< double >( spend_time )
                                 - opp_reach_est );
#ifdef DEBUG_PRINT
            dlog.addText( Logger::ACTION_CHAIN,
                          "through: to %d rejected, opp beats ball "
                          "(opp_est=%.1f spend=%lu)",
                          receiver->unum(), opp_reach_est, spend_time );
#endif
            continue;
        }
#endif
#endif // !FM_ENABLE_THROUGH_GAP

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

        // S9 diagnostics: one candidate survived every filter this cycle
        // 中文：S9 诊断：本周期一个候选通过了全部过滤
        FM_TD_ACCEPTED( wm.time().cycle() );
        // S9-4: register the receive point so the selection probe in
        //       ActionChainGraph::calculateResult can check if the best
        //       chain's first action actually targets it.
        // 中文：S9-4：登记接球点，供 calculateResult 的选择层探针比对。
        FM_TD_PENDING( receive_point );

        result->push_back( ActionStatePair( action, result_state ) );

#ifdef DEBUG_PRINT
        dlog.addText( Logger::ACTION_CHAIN,
                      "through: #%d -> #%d at (%.1f %.1f) step=%lu",
                      holder->unum(), receiver->unum(),
                      receive_point.x, receive_point.y, spend_time );
#endif
    }
}
