// -*-c++-*-

/*!
  \file tactical_context.cpp
  \brief 战术上下文评估器实现

  评估管道:
    原始角色 → 体力检查 → 激进度阈值 → 球区域修正 → 磁滞过滤
*/

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "tactical_context.h"

#include <rcsc/player/world_model.h>
#include <rcsc/player/intercept_table.h>
#include <rcsc/common/server_param.h>
#include <rcsc/common/logger.h>
#include <rcsc/geom/vector_2d.h>
#include <rcsc/game_time.h>

#include "fm_params.h"
#include "stamina_manager.h"
#include "strategy.h"
#include "tactical_helpers.h"

// A2 (2026-08-16): opponent-adaptation consumers. Default build has macro OFF
// and stays behavior-identical; macro ON modulates tactics by opponent profile.
// 中文：A2：对手自适应消费端。默认构建宏关闭、行为不变；开宏后按对手画像调制。
#ifdef FM_ENABLE_OPPONENT_ADAPTATION
#include "param_engine.h"
#endif

#include <cmath>
#include <algorithm>
#include <vector>
#include <cstring>

using namespace rcsc;

/*-------------------------------------------------------------------*/
/*!
  构造函数: 初始化状态记忆数组
*/
TacticalContext::TacticalContext()
    : M_aggression( 0.5 )
{
    for ( int i = 0; i < 11; ++i )
    {
        M_previous_role[i] = TACTICAL_HOLD_POSITION;
        M_role_stability_count[i] = 0;
        M_mark_target[i] = 0;
        M_mark_cycle[i] = 0;
    }
}

/*-------------------------------------------------------------------*/
/*!
  单例访问
*/
TacticalContext &
TacticalContext::instance()
{
    static TacticalContext s_instance;
    return s_instance;
}

/*-------------------------------------------------------------------*/
/*!
  获取战术角色的中文名称（调试用）
*/
const char *
TacticalContext::roleName( TacticalRole role )
{
    switch ( role ) {
    case TACTICAL_NONE:          return "NONE";
    case TACTICAL_BALL_CHASER:   return "CHASE";
    case TACTICAL_PRESSER:       return "PRESS";
    case TACTICAL_COVER:         return "COVER";
    case TACTICAL_HOLD_POSITION: return "HOLD";
    case TACTICAL_SUPPORT:       return "SUPP";
    case TACTICAL_RUNNER:        return "RUN";
    case TACTICAL_OVERLAP:       return "OVLAP";
    case TACTICAL_FINISH:        return "FINISH";
    case TACTICAL_MARK:          return "MARK";
    default:                     return "?";
    }
}

/*-------------------------------------------------------------------*/
/*!
  \brief 核心评估函数 — 每周期为当前球员计算战术角色

  后处理管道:
    原始角色 → 体力检查 → 球区域修正 → 磁滞过滤

  决策树:
  1. 防守局势（对手控球或对手先到球）
     → BALL_CHASER / PRESSER / COVER / HOLD_POSITION
  2. 进攻局势（队友控球）
     → RUNNER / OVERLAP / FINISH / SUPPORT
  3. 其他（球在空中/无控球者）
     → HOLD_POSITION
*/
TacticalRole
TacticalContext::evaluate( const WorldModel & wm,
                           const int self_unum )
{
    // --- Cache aggression factor per cycle (computed once per cycle) ---
    // 中文：─── 按周期缓存激进度因子（每周期只需计算一次）───
    static long s_aggression_cycle = -1;
    if ( s_aggression_cycle != wm.time().cycle() )
    {
        M_aggression = computeAggression( wm );
#ifdef FM_ENABLE_OPPONENT_ADAPTATION
        // A2: blend opponent-profile aggression around the neutral 0.5 —
        // with the engine at its default the blend is exactly zero.
        // 中文：A2：围绕中性值 0.5 混入对手画像激进度（引擎为默认值时增量为零）
        M_aggression += ( ParamEngine::instance().current().aggression - 0.5 ) * 0.5;
        M_aggression = std::max( 0.0, std::min( 1.0, M_aggression ) );
#endif
        s_aggression_cycle = wm.time().cycle();
    }

    // --- Goalkeeper always holds formation ---
    // 中文：─── 门将永远保持阵型 ───
    if ( self_unum == 1 )
    {
        return TACTICAL_HOLD_POSITION;
    }

    // ============================================================
    // Phase 1: compute raw roles
    // 中文：Phase 1: 计算原始角色
    // ============================================================
    TacticalRole raw = TACTICAL_HOLD_POSITION;

    const Vector2D ball_pos = wm.ball().pos();
    const Vector2D self_pos = wm.self().pos();
    const int self_min = wm.interceptTable()->selfReachCycle();
    const int mate_min = wm.interceptTable()->teammateReachCycle();
    const int opp_min  = wm.interceptTable()->opponentReachCycle();

    // --- Threshold for aggression adjustment ---
    // 中文：─── 激进度调整的阈值 ───
    // PRESSER press distance: tighten press range to stop defenders over-committing and getting beaten by through passes (5~10m)
    // 中文：PRESSER 逼抢距离: 收紧逼抢范围，防止后卫盲目压上被打直塞 (5~10m)
    double press_dist = 6.0 + ( M_aggression - 0.5 ) * 6.0;
    // Phase 1c（综合诊断 2026-08-07）: 8+14（1–15m）太松，对手持球时最近防守者
    // 均值 9.8m、42.8%>10m = "让对手散步"。收紧到 3–9m。
    // 中文：Phase 1c: tightened from 8+14 (1-15m) to 3-9m per 2026-08-07
    // diagnosis — nearest-defender distance averaged 9.8m vs opponent ball.
#ifdef FM_ENABLE_OPPONENT_ADAPTATION
    // A2: modulate by opponent press profile — ratio around the engine's
    // neutral 8.0 so the default value leaves the batch2 baseline untouched.
    // 中文：A2：按对手逼抢画像以 8.0 为中性值做比例调制，默认值下不改变基线。
    {
        const double press_ratio
            = ParamEngine::instance().current().press_distance / 8.0;
        press_dist *= press_ratio;
        if ( press_dist < 3.0 ) press_dist = 3.0;
        if ( press_dist > 12.0 ) press_dist = 12.0;
    }
#endif

    // RUNNER forward-run condition: higher aggression -> more eager forward runs
    // 中文：RUNNER 前插条件: 激进度越高，前插越积极
    const double run_x_threshold = 5.0 - ( M_aggression - 0.5 ) * 20.0;
    // v5.1: was 10.0
    // 中文：v5.1：原值为 10.0
    const int run_opp_max = ( M_aggression > 0.6 ) ? 6 : 5;
    // Phase 3d（综合诊断）: 4/3 → 6/5。诊断指出 RUNNER 因
    // countOpponentsBetweenBallAndGoal<3 永不满足而不可达（对手常有 3-4 人
    // 退防），放宽让 CF/边锋在攻转守瞬间就能起跑。
    // 中文：Phase 3d: 4/3 -> 6/5 — RUNNER never triggered with a normal
    // 3-4 man defensive block between ball and goal.

    // ============================================================
    // Defensive situation: opponent has kickable player, or reaches ball first.
    // 中文：防守局势: 对手有可踢球员, 或对手比我方先到球
    // ============================================================
    if ( wm.existKickableOpponent() || opp_min < mate_min )
    {
        // Find nearest field teammate to ball (exclude GK)
        // 中文：找离球最近的外场队友（排除门将）
        const int closest_unum = findClosestTeammateToBall( wm );

        // Am I nearest field player to ball and can arrive first (or tie)? -> ball chaser
        // 中文：我是离球最近的外场球员，且我能先到（或同时到）？→ 追球者
        if ( closest_unum == self_unum
             && self_min <= mate_min )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": [TC] #%d -> BALL_CHASER (self_min=%d mate_min=%d)",
                          self_unum, self_min, mate_min );
            raw = TACTICAL_BALL_CHASER;
        }
        // Am I a defender within press_dist of ball and the second-nearest defender? -> presser
        // 中文：我是后卫，距球 press_dist 以内，且是第二近防守者？→ 逼抢者
        else if ( isDefender( self_unum )
                  && self_pos.dist( ball_pos ) < press_dist
                  && isSecondClosestDefender( wm, self_unum, ball_pos ) )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": [TC] #%d -> PRESSER (dist=%.1f press_dist=%.1f)",
                          self_unum, self_pos.dist( ball_pos ), press_dist );
            raw = TACTICAL_PRESSER;
        }
        // v5.1: OH press threshold widened (agg>0.5, dist<18) — keep isSecondClosestDefender
        // 中文：v5.1: OH 逼抢门槛放宽 (agg>0.5, dist<18) — 保留 isSecondClosestDefender
        else if ( M_aggression > 0.5
                  && ( self_unum == 7 || self_unum == 8 )
                  && self_pos.dist( ball_pos ) < 18.0
                  && isSecondClosestDefender( wm, self_unum, ball_pos ) )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": [TC] #%d -> PRESSER (aggressive midfield, dist=%.1f)",
                          self_unum, self_pos.dist( ball_pos ) );
            raw = TACTICAL_PRESSER;
        }
        // Man-marking: defender has specific mark target and target nearby and threatening -> MARK
        // 中文：盯人: 后卫有具体的盯防目标且目标在附近且有威胁 → MARK
        else if ( isDefender( self_unum ) && self_unum <= 5 )
        {
            computeMarkingAssignments( wm );
            const int mark_target = M_mark_target[self_unum - 1];

            // Log evidence (2026-08-16, 10 matches): every goal conceded had
            // the ball at x≈-53 while the nearest defender averaged 13.4m away
            // (96% > 8m). Two causes here: the old `x > -48` filter EXCLUDED
            // attackers standing in our goal area, and the 15m mark range is
            // too short during fast breaks. In box emergencies mark anyone.
            // 中文：日志实证（2026-08-16 十场）：所有丢球球都在 x≈-53，最近防守者
            // 平均 13.4m（96%>8m）。旧 `x > -48` 过滤把站进我方球门区的进攻者
            // 排除在盯防外；15m 盯防半径在快速反击下也太短。禁区危急时全盯。
            const bool box_emergency
                = ServerParam::i().ourPenaltyArea().contains( ball_pos )
                  || ( ball_pos.x < -36.0
                       && wm.ball().vel().x < -0.5 );
            const double mark_range = box_emergency ? 25.0 : 15.0;

            if ( mark_target > 0 )
            {
                const AbstractPlayerObject * opp = wm.theirPlayer( mark_target );
                if ( opp
                     && opp->posCount() <= 5
                     && opp->pos().dist( self_pos ) < mark_range
                     && ( opp->pos().x > -48.0 || box_emergency ) )
                {
                    dlog.addText( Logger::TEAM,
                                  __FILE__": [TC] #%d -> MARK opp#%d (dist=%.1f)",
                                  self_unum, mark_target,
                                  opp->pos().dist( self_pos ) );
                    raw = TACTICAL_MARK;
                }
                else
                {
                    // Mark target unavailable, downgrade to COVER
                    // 中文：盯人目标不可用，降级为 COVER
                    dlog.addText( Logger::TEAM,
                                  __FILE__": [TC] #%d -> COVER (mark#%d unavailable)",
                                  self_unum, mark_target );
                    raw = TACTICAL_COVER;
                }
            }
            else
            {
                dlog.addText( Logger::TEAM,
                              __FILE__": [TC] #%d -> COVER", self_unum );
                raw = TACTICAL_COVER;
            }
        }
        // Other defenders (DM etc.) -> cover the gap
        // 中文：其他后卫(DM等) → 补位
        else if ( isDefender( self_unum ) )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": [TC] #%d -> COVER (DM)", self_unum );
            raw = TACTICAL_COVER;
        }
        // Midfield / forwards -> participate in defense based on distance
        // 中文：中场 / 前锋 → 根据距离参与防守
        else
        {
            double ball_dist = self_pos.dist( ball_pos );

            // --- Counter-press mode: immediate pressure after losing the ball ---
            // 中文：─── 反抢模式: 丢球后立即施压 ───
            // High counter-press urgency (> 0.5) + distance to ball < 10m -> force PRESSER
            // 中文：反抢紧迫度高 (> 0.5) + 距球 < 10m → 强制 PRESSER
            const double press_urgency = tactical::getCounterPressUrgency( wm, self_unum );
            if ( press_urgency > 0.5 && ball_dist < 10.0 )
            {
                dlog.addText( Logger::TEAM,
                              __FILE__": [TC] #%d -> PRESSER (counter-press! urgency=%.2f dist=%.1f)",
                              self_unum, press_urgency, ball_dist );
                raw = TACTICAL_PRESSER;
            }
            // Close to ball (< 15m) and no other presser → PRESSER
            // 中文：距离球较近(< 15m)且没有其他逼抢者 → PRESSER
            else if ( ball_dist < 15.0
                 && isSecondClosestDefender( wm, self_unum, ball_pos ) )
            {
                dlog.addText( Logger::TEAM,
                              __FILE__": [TC] #%d -> PRESSER (attack mid/forward, dist=%.1f)",
                              self_unum, ball_dist );
                raw = TACTICAL_PRESSER;
            }
            // Mid distance to ball (< 25m) → SUPPORT
            // 中文：距离球中等(< 25m) → SUPPORT 接应
            else if ( ball_dist < 25.0 )
            {
                dlog.addText( Logger::TEAM,
                              __FILE__": [TC] #%d -> SUPPORT (mid defense, dist=%.1f)",
                              self_unum, ball_dist );
                raw = TACTICAL_SUPPORT;
            }
            // Far from ball → HOLD_POSITION
            // 中文：距离球很远 → HOLD_POSITION
            else
            {
                dlog.addText( Logger::TEAM,
                              __FILE__": [TC] #%d -> HOLD (defense, dist=%.1f)",
                              self_unum, ball_dist );
                raw = TACTICAL_HOLD_POSITION;
            }
        }
    }
    // ============================================================
    // Attack situation: we have a kickable player
    // 中文：进攻局势: 我方有可踢球员
    // ============================================================
    else if ( wm.existKickableTeammate() )
    {
        // get ball-holding teammate position
        // 中文：获取持球队友的位置
        double holder_x = 0.0;
        if ( ! wm.teammatesFromBall().empty() )
        {
            holder_x = wm.teammatesFromBall().front()->pos().x;
        }

        // --- Counterattack mode detection: ball holder in our half -> quick counterattack ---
        // 中文：─── 反击模式检测: 持球者在我方半场 → 快速反击 ───
        const bool is_counter_attack = ( holder_x < -ServerParam::i().pitchHalfLength() * 0.1 );

        if ( is_counter_attack )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": [TC] COUNTER-ATTACK detected! holder_x=%.1f",
                          holder_x );
        }

        // On counter: lower RUNNER threshold, all forwards push up immediately
        // 中文：反击时: 降低 RUNNER 阈值, 所有前锋立即前插
        const double effective_run_x = is_counter_attack
            ? -10.0
            // On counter: push up as long as in front-field zone
            // 中文：反击时: 只要在前场区域就前插
            : run_x_threshold;
        const int effective_opp_max = is_counter_attack
            ? run_opp_max + 1
            // On counter: allow pushing up against more defenders
            // 中文：反击时: 允许面对更多防守者前插
            : run_opp_max;

        // Forward + in opponent half (dynamic) + thin opponent back line (dynamic) -> push up
        // 中文：前锋 + 在对方半场(动态阈值) + 对方防线人数少(动态阈值) → 前插
        if ( isForward( self_unum )
             && self_pos.x > effective_run_x
             && countOpponentsBetweenBallAndGoal( wm, ball_pos ) < effective_opp_max )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": [TC] #%d -> RUNNER (x_thr=%.1f opp_max=%d%s)",
                          self_unum, effective_run_x, effective_opp_max,
                          is_counter_attack ? " COUNTER" : "" );
            raw = TACTICAL_RUNNER;
        }
        // On counter: side half also joins the overlap
        // 中文：反击时: 边路中场也参与套边
        else if ( is_counter_attack
                  && isWingPlayer( self_unum )
                  && holder_x > -20.0 )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": [TC] #%d -> OVERLAP (counter-attack)", self_unum );
            raw = TACTICAL_OVERLAP;
        }
        // Wing player + ball-holding teammate in front field → overlap
        // 中文：边路球员 + 持球队友在前场 → 套边
        else if ( isWingPlayer( self_unum )
                  && holder_x > 8.0 )
                  // v5.1: was 15.0, trigger overlap earlier
                  // 中文：v5.1：原为 15.0，更早触发套边插上
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": [TC] #%d -> OVERLAP", self_unum );
            raw = TACTICAL_OVERLAP;
        }
        // Inside the shooting zone -> finish
        // 中文：在射门区域内 → 终结
        else
        {
            const Vector2D goal( ServerParam::i().pitchHalfLength(), 0.0 );
            if ( self_pos.dist( goal ) < 25.0
                 && std::fabs( self_pos.y ) < 15.0 )
            {
                dlog.addText( Logger::TEAM,
                              __FILE__": [TC] #%d -> FINISH", self_unum );
                raw = TACTICAL_FINISH;
            }
            // Default attack -> support.
            // 中文：默认进攻 → 支援
            else
            {
                dlog.addText( Logger::TEAM,
                              __FILE__": [TC] #%d -> SUPPORT", self_unum );
                raw = TACTICAL_SUPPORT;
            }
        }
    }
    // ============================================================
    // Ball in air / no ball owner
    // 中文：球在空中 / 无控球者
    // ============================================================
    else
    {
        // No teammate has kickable ball -> closest player chases
        const Vector2D & bp = wm.ball().pos();
        double our_min_dist = 100000.0;
        int our_closest = 0;

        // Check self
        // 中文：检查自身
        {
            double d = wm.self().pos().dist( bp );
            if ( d < our_min_dist )
            {
                our_min_dist = d;
                our_closest = self_unum;
            }
        }
        // Check teammates
        // 中文：检查队友
        const PlayerCont & mates = wm.teammates();
        for ( PlayerCont::const_iterator it = mates.begin(); it != mates.end(); ++it )
        {
            if ( it->unum() == 1 ) continue;
            // skip goalie
            // 中文：跳过门将
            if ( it->posCount() > 10 ) continue;
            double d = it->pos().dist( bp );
            if ( d < our_min_dist )
            {
                our_min_dist = d;
                our_closest = it->unum();
            }
        }

#ifdef FM_ENABLE_MOVE_FIX
        // S10-B3: locate the second-closest field player (deterministic;
        // candidates = self + outfield teammates, same filter as above)
        // 中文：B3：确定距球第二近的场员(候选=自身+非门将队友,过滤同上)
        int our_second_closest = 0;
        {
            std::vector< std::pair< double, int > > cand;
            cand.push_back( std::make_pair( wm.self().pos().dist( bp ), self_unum ) );
            for ( PlayerCont::const_iterator it = mates.begin(); it != mates.end(); ++it )
            {
                if ( it->unum() == 1 ) continue;
                if ( it->posCount() > 10 ) continue;
                cand.push_back( std::make_pair( it->pos().dist( bp ), it->unum() ) );
            }
            std::sort( cand.begin(), cand.end() );
            if ( cand.size() > 1 ) our_second_closest = cand[1].second;
        }
#endif

        if ( our_closest == self_unum )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": [TC] #%d -> BALL_CHASER (neutral, our_closest dist=%.1f)",
                          self_unum, our_min_dist );
            raw = TACTICAL_BALL_CHASER;
        }
#ifdef FM_ENABLE_MOVE_FIX
        // S10-B3: second chaser on lost races. Measured (10-match batch):
        // in loose-ball segments where we were closer, the first chaser was
        // already moving toward the ball 78-88% of the time and we still won
        // only 56% of the races, while the SECOND-closest player basically
        // never committed (7.6m -> 6.5m over 40 cycles). When even our
        // fastest reach-cycle trails the opponent's by 2+, the race is
        // already lost — the second-closest player then becomes a chaser
        // too, intercepting from his own angle (two intercept points =
        // natural pincer). Deterministic ordering keeps the decentralized
        // assignment convergent.
        // 中文：B3：竞速预计失败时的第二追逐者。实测:我方更近的自由球段
        // 第一追逐者 78-88% 在追、竞速胜率仍只有 56%,而第二近者完全不
        // 包抄(40 周期仅 7.6m→6.5m)。当全队最快到球周期仍落后对手 2+
        // 周期,竞速已输定——此时距球第二近的场员升级为第二追逐者,
        // 从自己的角度拦截(两个拦截点=天然包抄)。确定性排序保证
        // 去中心化分配收敛。
        else if ( self_unum <= 10
                  && our_second_closest == self_unum
                  && self_pos.dist( ball_pos ) < 25.0
                  && std::min( wm.interceptTable()->selfReachCycle(),
                               wm.interceptTable()->teammateReachCycle() )
                     > wm.interceptTable()->opponentReachCycle() + 2 )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": [TC] #%d -> BALL_CHASER (B3 second chaser, lost race)",
                          self_unum );
            raw = TACTICAL_BALL_CHASER;
        }
#endif
        else if ( self_unum <= 10
                  && self_pos.dist( ball_pos ) < 25.0 )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": [TC] #%d -> PRESSER (neutral support)",
                          self_unum );
            raw = TACTICAL_PRESSER;
        }
        else
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": [TC] #%d -> HOLD (neutral, not closest)", self_unum );
            raw = TACTICAL_HOLD_POSITION;
        }
    }

    // ============================================================
    // Phase 2: post-processing pipeline
    // 中文：Phase 2: 后处理管道
    // ============================================================

    // Step 2a: stamina check — downgrade if stamina is low
    // 中文：Step 2a: 体力检查 — 体力不足则降级
    // But BALL_CHASER is not demoted: a tired chaser > nobody chasing
    // 中文：但 BALL_CHASER 不降级：疲劳的追球者 > 无人追球
    if ( ! hasStaminaForRole( wm, raw )
         && raw != TACTICAL_BALL_CHASER )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": [TC] #%d stamina fallback: %s -> HOLD",
                      self_unum, roleName( raw ) );
        raw = TACTICAL_HOLD_POSITION;
    }

    // Step 2b: ball-zone correction — fine-tune based on ball zone
    // 中文：Step 2b: 球区域修正 — 根据球所在区域微调
    {
        const int area = static_cast< int >( Strategy::get_ball_area( wm ) );
        applyBallAreaModifiers( area, self_unum, raw );
    }

    // Step 2b.5: defensive retreat — when center density < 3, downgrade attacking roles
    // 中文：Step 2b.5: 防守回收 — 中路密度不足 3 人时降级进攻角色
    if ( needDefensiveRetreat( wm ) )
    {
        applyDefensiveRetreat( self_unum, raw );
    }

    // Step 2b.6: PRESSER fallback (v5.1) — if opponent has ball and no PRESSER was assigned,
    // the closest defender within 25m becomes PRESSER as last resort
    // 中文：Step 2b.6: PRESSER 兜底 (v5.1) — 对手持球且无人逼抢时，25m 内最近后卫强制 PRESSER
    // Phase 1b（综合诊断）: 20→25m，远端持球点也要有人认领。
    // 中文：Phase 1b: 20->25m so far-side ball holders also get contested.
    if ( wm.existKickableOpponent()
         && isDefender( self_unum )
         && raw != TACTICAL_PRESSER
         && raw != TACTICAL_BALL_CHASER
         && self_pos.dist( ball_pos ) < 25.0 )
    {
        // Check if I'm the closest defender to ball (among unum 2-6)
        bool i_am_closest = true;
        for ( int u = 2; u <= 6; ++u )
        {
            if ( u == self_unum ) continue;
            const auto & mates = wm.teammates();
            for ( const auto & m : mates )
            {
                if ( m.unum() == u && m.pos().dist( ball_pos ) < self_pos.dist( ball_pos ) )
                {
                    i_am_closest = false;
                    break;
                }
            }
            if ( ! i_am_closest ) break;
        }
        if ( i_am_closest )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": [TC] #%d -> PRESSER (fallback, dist=%.1f)",
                          self_unum, self_pos.dist( ball_pos ) );
            raw = TACTICAL_PRESSER;
        }
    }

    // v14 Design B: Role concurrency limits (decentralized approximation)
    // 中文：v14 Design B: 角色并发上限（去中心化近似）
    // Each player independently checks if its role is over-subscribed
    // 中文：每个球员独立检查自己的角色是否超额
    {
        const Vector2D opp_goal = ServerParam::i().theirTeamGoalPos();

        if ( raw == TACTICAL_FINISH )
        {
            // FINISH limit = 2: only the 2 closest forwards (unum 9-11) to opp goal keep FINISH
            // 中文：FINISH 上限=2: 仅 unum 9-11 中距对方球门最近的 2 人保留 FINISH
            int closer_count = 0;
            const double self_goal_dist = self_pos.dist( opp_goal );
            for ( const auto & mate : wm.teammates() )
            {
                if ( mate.unum() < 9 || mate.unum() > 11 ) continue;
                if ( mate.unum() == self_unum ) continue;
                if ( mate.pos().dist( opp_goal ) < self_goal_dist )
                    ++closer_count;
            }
            if ( closer_count >= 2 )
            {
                raw = TACTICAL_SUPPORT;  // 3rd+ forward becomes supporter
            }
        }
        else if ( raw == TACTICAL_RUNNER || raw == TACTICAL_OVERLAP )
        {
            // RUNNER/OVERLAP limit = 2: only 2 most advanced players keep these roles
            // 中文：RUNNER/OVERLAP 上限=2: 仅最靠前的 2 人保留
            int ahead_count = 0;
            for ( const auto & mate : wm.teammates() )
            {
                if ( mate.unum() == self_unum ) continue;
                if ( mate.unum() == 1 ) continue;  // skip GK
                if ( mate.pos().x > self_pos.x + 2.0 )
                    ++ahead_count;
            }
            if ( ahead_count >= 2 )
            {
                raw = TACTICAL_SUPPORT;
            }
        }
        else if ( raw == TACTICAL_PRESSER )
        {
            // PRESSER limit = 3: only 3 lowest-unum players near ball keep PRESSER
            // 中文：PRESSER 上限=3: 仅球附近 unum 最小的 3 人保留 PRESSER
            // Deterministic tie-break: lower unum always wins, ensures convergence
            // 中文：确定性 tie-break: unum 小者优先，确保全队收敛
            int lower_presser_count = 0;
            for ( const auto & mate : wm.teammates() )
            {
                if ( mate.unum() >= self_unum ) continue;  // only lower unum
                if ( mate.unum() == 1 ) continue;          // skip GK
                if ( mate.unum() > 10 ) continue;          // same eligibility
                if ( mate.pos().dist( ball_pos ) < 25.0 )
                    ++lower_presser_count;
            }
            if ( lower_presser_count >= 3 )
            {
                dlog.addText( Logger::TEAM,
                              __FILE__": [TC] #%d PRESSER->COVER (cap: %d lower)",
                              self_unum, lower_presser_count );
                raw = TACTICAL_COVER;
            }
        }
    }
    // Step 2c: hysteresis filter — prevent role flicker
    // 中文：Step 2c: 磁滞过滤 — 防止角色跳变
    return applyHysteresis( self_unum, raw );
}

/*===================================================================*/
/*  后处理管道组件                                                    */
/*===================================================================*/

/*-------------------------------------------------------------------*/
/*!
  \brief 体力检查: 委托给 StaminaManager v3.0
*/
bool
TacticalContext::hasStaminaForRole( const WorldModel & wm,
                                    TacticalRole role )
{
    const double stamina = wm.self().stamina();
    const double stamina_rate = stamina / ServerParam::i().staminaMax();

    // Position category (see fm::posCategory for unified mapping)
    // 中文：位置类别 (统一映射见 fm::posCategory)
    const int unum = wm.self().unum();
    int pos_cat = static_cast< int >( fm::posCategory( unum ) );

    const bool ok = StaminaManager::canExecuteRole( unum, pos_cat, stamina_rate,
                                                    static_cast< int >( role ) );
    if ( ! ok )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (hasStamina) #%d reject %s: rate=%.2f (pos=%d)",
                      unum, roleName( role ), stamina_rate, pos_cat );
    }

    return ok;
}

/*-------------------------------------------------------------------*/
/*!
  \brief 磁滞过滤: 防止角色每周期跳变

  规则:
  - 如果新角色 == 旧角色: 保持，稳定性计数 +1
  - 如果旧角色已持续 >= 3 周期: 允许切换
  - 如果新角色是 BALL_CHASER 且旧角色是 COVER/HOLD: 立即切换（紧急防守）
  - 否则: 保持旧角色
*/
TacticalRole
TacticalContext::applyHysteresis( int unum,
                                  TacticalRole raw_role )
{
    const int idx = unum - 1;
    if ( idx < 0 || idx >= 11 )
    {
        return raw_role;
    }

    const TacticalRole prev = M_previous_role[idx];

    if ( raw_role == prev )
    {
        // role unchanged: increase stability count
        // 中文：角色不变: 增加稳定性计数
        M_role_stability_count[idx]++;
        return raw_role;
    }

    // role change request - check if allowed
    // 中文：角色变化请求 — 判断是否允许

    // 1. emergency defense: BALL_CHASER may immediately cover COVER/HOLD
    // 中文：1. 紧急防守: BALL_CHASER 可以立即覆盖 COVER/HOLD
    // PRESSER/COVER/MARK can immediately cover attacking roles (no wait on transition)
    // 中文：PRESSER/COVER/MARK 可以立即覆盖进攻角色（攻防转换不等待）
    const bool urgent_defense =
        ( raw_role == TACTICAL_BALL_CHASER
          && ( prev == TACTICAL_COVER
               || prev == TACTICAL_HOLD_POSITION ) )
        || ( ( raw_role == TACTICAL_PRESSER
               || raw_role == TACTICAL_COVER
               || raw_role == TACTICAL_MARK )
             && ( prev == TACTICAL_RUNNER
                  || prev == TACTICAL_OVERLAP
                  || prev == TACTICAL_SUPPORT
                  || prev == TACTICAL_FINISH ) );

    // 2. old role stable for > 3 cycles: allow natural switch
    // 中文：2. 旧角色已稳定超过 3 周期: 允许自然切换
    const bool stable_enough = ( M_role_stability_count[idx] >= 2 );
    // v5.1: was 3, faster transitions
    // 中文：v5.1：原为 3，加快攻防转换

    if ( urgent_defense || stable_enough )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": [TC] hysteresis: #%d %s -> %s (%s)",
                      unum, roleName( prev ), roleName( raw_role ),
                      urgent_defense ? "urgent" : "stable" );
        M_previous_role[idx] = raw_role;
        M_role_stability_count[idx] = 0;
        return raw_role;
    }

    // Condition not met: keep the old role
    // 中文：不满足条件: 保持旧角色
    M_role_stability_count[idx]++;
    return prev;
}

/*-------------------------------------------------------------------*/
/*!
  \brief 计算激进度因子 (0.0~1.0)

  基于:
  - 比分差: 落后越多 → 越激进; 领先越多 → 越保守
  - 比赛时间: 最后 25% 时间放大比分效应
*/
double
TacticalContext::computeAggression( const WorldModel & wm )
{
    const long cycle = wm.time().cycle();

    int our_score = wm.ourSide() == LEFT
        ? wm.gameMode().scoreLeft() : wm.gameMode().scoreRight();
    int opp_score = wm.ourSide() == LEFT
        ? wm.gameMode().scoreRight() : wm.gameMode().scoreLeft();
    int score_diff = our_score - opp_score;
    // Positive = leading
    // 中文：正值 = 领先

    // Base aggressiveness
    // 中文：基础激进度
    double aggression = 0.5;

    // Score correction
    // 中文：比分修正
    if ( score_diff < 0 )
    {
        // behind: +0.12 per goal down, +0.03 base offset, cap 0.35
        // 中文：落后: 每落后一球 +0.12, 加基础偏移 +0.03, 上限 0.35
        double bonus = std::abs( score_diff ) * 0.12 + 0.03;
        aggression += std::min( 0.35, bonus );
    }
    else if ( score_diff > 0 )
    {
        // Leading: -0.10 per goal ahead, floor -0.30.
        // 中文：领先: 每领先一球 -0.10, 下限 -0.30
        aggression -= std::min( 0.30, score_diff * 0.10 );
    }

    // Time pressure: last 1500 cycles (~25 min); extra +0.15 when behind
    // 中文：时间压力: 最后 1500 周期（约 25 分钟），落后时额外 +0.15
    if ( cycle > 4500 && score_diff < 0 )
    {
        double time_factor = ( cycle - 4500.0 ) / 1500.0;
        aggression += time_factor * 0.15;
    }

    // Clamp [0.0, 1.0]
    // 中文：钳位 [0.0, 1.0]
    return std::max( 0.0, std::min( 1.0, aggression ) );
}

/*-------------------------------------------------------------------*/
/*!
  \brief 球区域修正: 根据 Strategy::BallArea 微调角色

  使用 int 而非枚举避免头文件依赖 strategy.h。
  BallArea 值对应:
    0=CrossBlock, 1=DribbleBlock, 2=DribbleAttack, 3=Cross,
    5=DefMidField, 6=OffMidField, 7=ShootChance, 8=Danger
*/
void
TacticalContext::applyBallAreaModifiers( int ball_area,
                                         int self_unum,
                                         TacticalRole & role )
{
    // BA_Danger = 8: ball near our penalty area -- all defend
    // 中文：BA_Danger = 8: 球在我方禁区附近 — 全员防守
    if ( ball_area == 8 )
    {
        // Forward should not keep pushing up
        // 中文：前锋不应继续前插
        if ( isForward( self_unum ) && role == TACTICAL_RUNNER )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": [TC] BA_Danger: #%d RUNNER -> SUPPORT", self_unum );
            role = TACTICAL_SUPPORT;
        }
        // Upgrade defender's HOLD to COVER
        // 中文：后卫的 HOLD 升级为 COVER
        if ( isDefender( self_unum ) && role == TACTICAL_HOLD_POSITION )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": [TC] BA_Danger: #%d HOLD -> COVER", self_unum );
            role = TACTICAL_COVER;
        }
        return;
    }

    // BA_CrossBlock = 0: ball in our deep flank -- same-side SB presses
    // 中文：BA_CrossBlock = 0: 球在我方深位边路 — 同侧 SB 逼抢
    if ( ball_area == 0 )
    {
        if ( ( self_unum == 4 || self_unum == 5 )
             && role == TACTICAL_HOLD_POSITION )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": [TC] BA_CrossBlock: #%d HOLD -> PRESSER", self_unum );
            role = TACTICAL_PRESSER;
        }
        return;
    }

    // BA_ShootChance = 7: ball in shooting zone before opponent goal -- reinforce attack
    // 中文：BA_ShootChance = 7: 球在对方球门前的射门区 — 加强进攻
    if ( ball_area == 7 )
    {
        // Upgrade forward's SUPPORT to FINISH
        // 中文：前锋的 SUPPORT 升级为 FINISH
        if ( isForward( self_unum ) && role == TACTICAL_SUPPORT )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": [TC] BA_ShootChance: #%d SUPPORT -> FINISH", self_unum );
            role = TACTICAL_FINISH;
        }
        // Midfield (OH) HOLD upgraded to SUPPORT
        // 中文：中场(OH)的 HOLD 升级为 SUPPORT
        if ( ( self_unum == 7 || self_unum == 8 )
             && role == TACTICAL_HOLD_POSITION )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": [TC] BA_ShootChance: #%d HOLD -> SUPPORT", self_unum );
            role = TACTICAL_SUPPORT;
        }
        return;
    }

    // BA_Cross = 3: ball in front-field flank crossing zone -- flank player overlaps
    // 中文：BA_Cross = 3: 球在前场边路传中位 — 边路球员套边
    if ( ball_area == 3 )
    {
        if ( isWingPlayer( self_unum ) && role == TACTICAL_SUPPORT )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": [TC] BA_Cross: #%d SUPPORT -> OVERLAP", self_unum );
            role = TACTICAL_OVERLAP;
        }
        return;
    }
}

/*-------------------------------------------------------------------*/
/*!
  \brief 检测是否需要全队防守回收 — 中路密度守卫

  触发条件（同时满足）:
    1. 球在我方半场中路 (ball.x < 0 且 |ball.y| < penaltyAreaHalfWidth)
    2. 禁区弧顶区域（球门前方 penaltyAreaLength 内、y ± penaltyAreaHalfWidth × 0.6）
       的我方人数 < 3 人

  完全基于本地 WorldModel，无全知数据。
*/
bool
TacticalContext::needDefensiveRetreat( const WorldModel & wm )
{
    const ServerParam & SP = ServerParam::i();
    const Vector2D ball_pos = wm.ball().pos();

    // Condition 1: ball in our half center
    // 中文：条件 1: 球在我方半场中路
    if ( ball_pos.x >= 0.0 )
    {
        return false;
    }
    if ( std::fabs( ball_pos.y ) >= SP.penaltyAreaHalfWidth() )
    {
        return false;
    }

    // Condition 2: count teammates in penalty arc area
    // 中文：条件 2: 统计禁区弧顶区域的我方人数
    // Zone: x in [goal_x, goal_x + penaltyAreaLength], y in [-penaltyAreaHalfWidth*0.6, +penaltyAreaHalfWidth*0.6]
    // 中文：区域: x ∈ [球门x, 球门x + 禁区长度], y ∈ ±禁区半宽 × 0.6
    const double goal_x = -SP.pitchHalfLength();
    const double zone_x_min = goal_x;
    const double zone_x_max = goal_x + SP.penaltyAreaLength();
    const double zone_y_max = SP.penaltyAreaHalfWidth() * 0.6;

    int count = 0;

    // Check self
    // 中文：检查自己
    {
        const Vector2D self_pos = wm.self().pos();
        if ( self_pos.x >= zone_x_min && self_pos.x <= zone_x_max
             && std::fabs( self_pos.y ) <= zone_y_max )
        {
            ++count;
        }
    }

    // Check visible teammates
    // 中文：检查可见队友
    for ( auto & mate : wm.teammates() )
    {
        if ( mate.posCount() > 10 ) continue;
        const Vector2D pos = mate.pos();
        if ( pos.x >= zone_x_min && pos.x <= zone_x_max
             && std::fabs( pos.y ) <= zone_y_max )
        {
            ++count;
        }
    }

    const bool retreat = ( count < 3 );

    if ( retreat )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (needDefensiveRetreat) TRUE: %d mates in penalty arc (ball=%.1f,%.1f)",
                      count, ball_pos.x, ball_pos.y );
    }

    return retreat;
}

/*-------------------------------------------------------------------*/
/*!
  \brief 防守回收修正 — 中路暴露时降级进攻角色

  当 needDefensiveRetreat 触发时:
    - BALL_CHASER 不变（有人必须追球）
    - RUNNER → SUPPORT（前锋回撤接应）
    - OVERLAP → SUPPORT（套边球员回撤）
    - FINISH → SUPPORT（终结者回撤）
    - 非后卫的 PRESSER → SUPPORT（中场逼抢者回撤）
    - COVER / HOLD / SUPPORT / MARK 不变（已是防守角色）
*/
void
TacticalContext::applyDefensiveRetreat( int self_unum,
                                         TacticalRole & role )
{
    switch ( role )
    {
    case TACTICAL_RUNNER:
        dlog.addText( Logger::TEAM,
                      __FILE__": [TC] Retreat: #%d RUNNER -> SUPPORT", self_unum );
        role = TACTICAL_SUPPORT;
        break;

    case TACTICAL_OVERLAP:
        dlog.addText( Logger::TEAM,
                      __FILE__": [TC] Retreat: #%d OVERLAP -> SUPPORT", self_unum );
        role = TACTICAL_SUPPORT;
        break;

    case TACTICAL_FINISH:
        dlog.addText( Logger::TEAM,
                      __FILE__": [TC] Retreat: #%d FINISH -> SUPPORT", self_unum );
        role = TACTICAL_SUPPORT;
        break;

    case TACTICAL_PRESSER:
        // Only non-defenders retreat from PRESSER
        // 中文：仅非后卫从 PRESSER 回撤
        if ( ! isDefender( self_unum ) )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": [TC] Retreat: #%d PRESSER -> SUPPORT (non-defender)",
                          self_unum );
            role = TACTICAL_SUPPORT;
        }
        break;

    default:
        // BALL_CHASER, COVER, HOLD, SUPPORT, MARK — no change
        // 中文：BALL_CHASER, COVER, HOLD, SUPPORT, MARK — 不变
        break;
    }
}

/*-------------------------------------------------------------------*/
/*!
  \brief 获取指定后卫的盯人目标对手号码
*/
int
TacticalContext::getMarkTarget( int defender_unum ) const
{
    if ( defender_unum < 1 || defender_unum > 11 )
    {
        return 0;
    }
    return M_mark_target[defender_unum - 1];
}

/*-------------------------------------------------------------------*/
/*!
  \brief 计算所有后卫的盯人分配

  每 5 周期重新计算一次，避免频繁更换盯防目标。
  对每个后卫 (unum 2-5) 分配一个对手进行盯防，
  避免两个后卫盯同一个对手。
*/
void
TacticalContext::computeMarkingAssignments( const WorldModel & wm )
{
    const long cycle = wm.time().cycle();

    // Check if recomputation needed (update every 5 cycles)
    // 中文：检查是否需要重新计算（每 5 周期更新一次）
    bool need_recompute = false;
    for ( int def = 2; def <= 5; ++def )
    {
        if ( cycle - M_mark_cycle[def - 1] >= 5 )
        {
            need_recompute = true;
            break;
        }
    }

    if ( ! need_recompute )
    {
        return;
    }

    // List of assigned opponent numbers (avoid duplicate assignment)
    // 中文：已分配的对手号码列表（避免重复分配）
    int already_assigned[11] = { 0 };
    int assign_count = 0;

    // Assign by defender order: CB(2,3) first, then SB(4,5)
    // 中文：按后卫顺序分配: 先 CB(2,3)，再 SB(4,5)
    const int defenders[] = { 2, 3, 4, 5 };

    for ( int d = 0; d < 4; ++d )
    {
        const int def_unum = defenders[d];
        const int target = findMarkTarget( wm, def_unum, already_assigned );

        if ( target > 0 )
        {
            M_mark_target[def_unum - 1] = target;
            M_mark_cycle[def_unum - 1] = cycle;
            already_assigned[assign_count++] = target;
        }
    }
}

/*-------------------------------------------------------------------*/
/*!
  \brief 为指定后卫找最佳盯防目标

  评分标准:
  - 对手距球越近 → 分越高（威胁更大）
  - 对手在球前方 → 额外加分
  - 对手在后卫的防区内 → 额外加分（CB 管中路, SB 管边路）
  - 已被分配给其他后卫 → 排除

  \param wm 世界模型
  \param defender_unum 后卫号码
  \param already_assigned 已分配的对手号码列表（以 0 结尾）
*/
int
TacticalContext::findMarkTarget( const WorldModel & wm,
                                 int defender_unum,
                                 const int * already_assigned )
{
    const Vector2D ball_pos = wm.ball().pos();

    // Defender's zone center Y
    // 中文：后卫的防区中心 Y
    // CB(2,3) -> center; SB(4) -> left; SB(5) -> right
    // 中文：CB(2,3) → 中路; SB(4) → 左侧; SB(5) → 右侧
    double home_y = 0.0;
    if ( defender_unum == 4 )
    {
        home_y = -15.0;
    }
    else if ( defender_unum == 5 )
    {
        home_y = 15.0;
    }

    int best_opp = 0;
    double best_score = -1000.0;

    for ( auto it = wm.opponents().begin();
          it != wm.opponents().end();
          ++it )
    {
        const int opp_unum = it->unum();
        if ( opp_unum < 1 || opp_unum > 11 ) continue;
        if ( it->posCount() > 10 ) continue;
        // Position info too old
        // 中文：位置信息太旧

        // Check if already assigned to another defender
        // 中文：检查是否已被分配给其他后卫
        bool assigned = false;
        for ( int a = 0; already_assigned[a] != 0; ++a )
        {
            if ( already_assigned[a] == opp_unum )
            {
                assigned = true;
                break;
            }
        }
        if ( assigned ) continue;

        const double opp_dist_to_ball = it->pos().dist( ball_pos );

        // Score: close to ball + in front of ball + in defensive zone
        // 中文：评分: 距球近 + 在球前方 + 在防区内
        double score = 0.0;

        // Closer to ball is better (max 30m)
        // 中文：距球越近越好（最大 30m）
        score -= opp_dist_to_ball * 0.5;

        // Fix: "in front of the ball" for the opponent attack means goal-side
        // (between ball and OUR goal, x < ball_x). Those runners are the real
        // marking targets; the old code subtracted there and marked trailers.
        // 中文：修复：对手进攻方向的"球前方"是靠我方球门一侧 (x < 球)，
        // 那些前插者才是真正的盯防对象；旧代码方向反了，优先盯了拖后的人
        const double goal_side = ball_pos.x - it->pos().x;
        if ( goal_side > 2.0 )
        {
            score += std::min( goal_side, 20.0 ) * 1.5;
        }
        else if ( goal_side < -2.0 )
        {
            // trailing behind the ball toward the opponent goal: only a
            // cutback threat, lower priority
            // 中文：拖在球身后（对方半场方向）只有回敲威胁，低优先
            score += std::max( goal_side, -20.0 ) * 0.5;
        }

        // Within the defender's zone
        // 中文：在后卫防区内
        score -= std::fabs( it->pos().y - home_y ) * 0.3;

        // Ignore opponents too far (beyond 30m)
        // 中文：忽略太远的对手（30m 以外）
        if ( opp_dist_to_ball > 30.0 ) continue;

        if ( score > best_score )
        {
            best_score = score;
            best_opp = opp_unum;
        }
    }

    return best_opp;
}

/*===================================================================*/
/*  辅助函数                                                          */
/*===================================================================*/

/*-------------------------------------------------------------------*/
/*!
  判断是否为后卫（含后腰 DM）
*/
bool
TacticalContext::isDefender( int unum )
{
    return ( unum >= 2 && unum <= 6 );
}

/*-------------------------------------------------------------------*/
/*!
  判断是否为前锋
*/
bool
TacticalContext::isForward( int unum )
{
    return ( unum == 9 || unum == 10 || unum == 11 );
}

/*-------------------------------------------------------------------*/
/*!
  判断是否为边路球员（SB / SH / SF）
*/
bool
TacticalContext::isWingPlayer( int unum )
{
    return ( unum == 4 || unum == 5    // SB
             || unum == 7 || unum == 8 // SH
             || unum == 9 || unum == 10 ); // SF
}

/*-------------------------------------------------------------------*/
/*!
  找离球最近的外场队友（排除门将）

  wm.teammates() 返回 std::list<PlayerObject>（值对象，用 . 访问）
*/
int
TacticalContext::findClosestTeammateToBall( const WorldModel & wm,
                                            int exclude_unum )
{
    int closest_unum = 0;
    double min_dist = 1000.0;

    // ---- check self first (wm.teammates() does NOT include self) ----
    if ( wm.self().unum() != 1
    // not goalie
    // 中文：非门将
         && wm.self().unum() != exclude_unum
         && wm.self().pos().isValid() )
    {
        min_dist = wm.self().pos().dist( wm.ball().pos() );
        closest_unum = wm.self().unum();
    }

    for ( auto it = wm.teammates().begin();
          it != wm.teammates().end();
          ++it )
    {
        // Exclude GK
        // 中文：排除门将
        if ( it->unum() == 1 ) continue;
        // Exclude specified numbers
        // 中文：排除指定号码
        if ( it->unum() == exclude_unum ) continue;

        const double dist = it->pos().dist( wm.ball().pos() );
        if ( dist < min_dist )
        {
            min_dist = dist;
            closest_unum = it->unum();
        }
    }

    return closest_unum;
}

/*-------------------------------------------------------------------*/
/*!
  判断 self_unum 是否为第二近的防守者

  在防守者（unum 2-6）中，找离球最近的两个。
  如果 self_unum 是第二近的，返回 true。
*/
bool
TacticalContext::isSecondClosestDefender( const WorldModel & wm,
                                          int self_unum,
                                          const Vector2D & ball_pos )
{
    int first_unum = 0;
    int second_unum = 0;
    double first_dist = 1000.0;
    double second_dist = 1000.0;

    // Iterate all defenders (unum 2-6: CB/SB/DM)
    // 中文：遍历所有防守者（unum 2-6: CB/SB/DM）
    for ( auto it = wm.teammates().begin();
          it != wm.teammates().end();
          ++it )
    {
        const int mate_unum = it->unum();
        if ( mate_unum < 2 || mate_unum > 6 ) continue;

        const double dist = it->pos().dist( ball_pos );

        if ( dist < first_dist )
        {
            second_unum = first_unum;
            second_dist = first_dist;
            first_unum = mate_unum;
            first_dist = dist;
        }
        else if ( dist < second_dist )
        {
            second_unum = mate_unum;
            second_dist = dist;
        }
    }

    // Include self as well (wm.teammates() excludes self)
    // 中文：也要把自己算进去（wm.teammates() 不含 self）
    const double self_dist = wm.self().pos().dist( ball_pos );
    if ( self_dist < first_dist )
    {
        // self is nearest -> not the second nearest
        // 中文：self 是最近的 → 不是第二近
        return false;
    }
    else if ( self_dist < second_dist )
    {
        // self is the second nearest
        // 中文：self 是第二近的
        return true;
    }

    // self ranked after second -> not the second nearest
    // 中文：self 排在第二之后 → 不是第二近
    // But if first == self (already found via teammate list), self cannot be second
    // 中文：但如果 first == self（已通过队友列表找到了 first），self 不可能是 second
    return false;
}

/*-------------------------------------------------------------------*/
/*!
  计算在球与对方球门之间的对手数量

  我们默认在左半场进攻（攻向 x=52.5），所以"球与球门之间"
  指 x 坐标在 ball_x 和 52.5 之间的对手。
*/
int
TacticalContext::countOpponentsBetweenBallAndGoal( const WorldModel & wm,
                                                   const Vector2D & ball_pos )
{
    int count = 0;

    for ( auto it = wm.opponents().begin();
          it != wm.opponents().end();
          ++it )
    {
        // Opponent is in front of the ball (closer to the opponent goal) and not too far
        // 中文：对手在球前方（更靠近对方球门）且不太远
        if ( it->pos().x > ball_pos.x + 2.0
             && it->pos().x < ServerParam::i().pitchHalfLength()
             && std::fabs( it->pos().y ) < 25.0 )
             // Consider only in-field positions
             // 中文：只看场内
        {
            count++;
        }
    }

    return count;
}

/*-------------------------------------------------------------------*/
/*!
  判断球是否处于"空球"状态

  条件:
  1. 无 kickable 队友 (existKickableTeammate == false)
  2. 无 kickable 对手 (existKickableOpponent == false)
  3. 最近球员（22人任意一方）距球 > kickableArea * 2.5 米

  意义: 球正在自由滚动/弹跳，无人能立刻控制 → 抢占先机
*/
bool
TacticalContext::isBallFree( const rcsc::WorldModel & wm )
{
    // Must be no one able to kick the ball
    // 中文：必须无人能踢球
    if ( wm.existKickableTeammate() || wm.existKickableOpponent() )
    {
        return false;
    }

    // If ball position confidence is very low (> 5 cycles since update), don't risk it
    // 中文：如果球位置置信度极低（> 5 周期未更新），不冒险
    if ( wm.ball().posCount() > 5 )
    {
        return false;
    }

    const Vector2D & ball_pos = wm.ball().pos();
    const double threshold = ServerParam::i().defaultKickableArea() * 2.5;
    double min_dist = 100000.0;

    // Check all outfield teammates
    // 中文：检查所有外场队友
    // NOTE: wm.teammates() returns PlayerCont (std::list<PlayerObject>),
    // a VALUE container — NOT PlayerPtrCont (std::vector<PlayerObject*>).
    // Iterate with it->method(), not (*it)->method().
    const PlayerCont & mates = wm.teammates();
    for ( PlayerCont::const_iterator it = mates.begin(); it != mates.end(); ++it )
    {
        if ( it->unum() == 1 ) continue;
        // Skip GK
        // 中文：跳门将
        if ( it->posCount() > 10 ) continue;
        // confidence too low, skip
        // 中文：置信度太低，跳过
        const double dist = it->pos().dist( ball_pos );
        if ( dist < min_dist ) min_dist = dist;
    }

    // Check self (teammate list excludes self)
    // 中文：检查自己（队友列表不含 self）
    {
        const double self_dist = wm.self().pos().dist( ball_pos );
        if ( self_dist < min_dist ) min_dist = self_dist;
    }

    // Check opponent
    // 中文：检查对手
    const PlayerCont & opps = wm.opponents();
    for ( PlayerCont::const_iterator it = opps.begin(); it != opps.end(); ++it )
    {
        if ( it->unum() == 1 ) continue;
        if ( it->posCount() > 10 ) continue;
        const double dist = it->pos().dist( ball_pos );
        if ( dist < min_dist ) min_dist = dist;
    }

    // Nearest player-to-ball distance > threshold -> ball free
    // 中文：最近球员距球 > 阈值 → 空球
    const bool free_ball = ( min_dist > threshold );

    if ( free_ball )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (isBallFree) TRUE min_dist=%.1f > %.1f",
                      min_dist, threshold );
    }

    return free_ball;
}

/*-------------------------------------------------------------------*/
/*!
  找离球最近的外场球员（双方22人，排除门将）

  \return 正数 = 我方球员号码 (self 可能返回自己的 unum)
          负数 = 对手号码 (取负)
           0   = 找不到（极罕见）
*/
int
TacticalContext::findClosestFieldPlayerToBall( const rcsc::WorldModel & wm )
{
    const Vector2D & ball_pos = wm.ball().pos();
    double min_dist = 100000.0;
    int closest_unum = 0;
    bool is_teammate = false;

    // Check teammate
    // 中文：检查队友
    const PlayerCont & mates = wm.teammates();
    for ( PlayerCont::const_iterator it = mates.begin(); it != mates.end(); ++it )
    {
        if ( it->unum() == 1 ) continue;
        if ( it->posCount() > 10 ) continue;
        const double dist = it->pos().dist( ball_pos );
        if ( dist < min_dist )
        {
            min_dist = dist;
            closest_unum = it->unum();
            is_teammate = true;
        }
    }

    // Check self
    // 中文：检查自己
    {
        const double self_dist = wm.self().pos().dist( ball_pos );
        if ( self_dist < min_dist )
        {
            min_dist = self_dist;
            closest_unum = wm.self().unum();
            is_teammate = true;
        }
    }

    // Check opponent
    // 中文：检查对手
    const PlayerCont & opps = wm.opponents();
    for ( PlayerCont::const_iterator it = opps.begin(); it != opps.end(); ++it )
    {
        if ( it->unum() == 1 ) continue;
        if ( it->posCount() > 10 ) continue;
        const double dist = it->pos().dist( ball_pos );
        if ( dist < min_dist )
        {
            min_dist = dist;
            closest_unum = it->unum();
            is_teammate = false;
        }
    }

    if ( closest_unum == 0 )
    {
        return 0;
    }

    // Positive = teammate/self, negative = opponent
    // 中文：正 = 队友/self, 负 = 对手
    return is_teammate ? closest_unum : -closest_unum;
}

/*-------------------------------------------------------------------*/
/*!
  \brief how many cycles a player has continuously held his current role
  中文：查询某球员连续持有当前战术角色的周期数

  用于角色稳定度判断：频繁换岗会造成协调抖动，长持岗说明分配收敛。
*/
int
TacticalContext::getRoleDuration( int unum ) const
{
    if ( unum < 1 || unum > 11 ) return 0;
    return M_role_stability_count[unum - 1];
}

/*-------------------------------------------------------------------*/
/*!
  \brief allowed maximum positional offset in X for each tactical role
  中文：各战术角色允许的 X 方向最大偏移 (m)

  追球者几乎不受限，补位/守位几乎不动；角色偏移越界时
  站位层会把它钳回。
*/
double
TacticalContext::getRoleMaxOffsetX( TacticalRole role )
{
    switch ( role )
    {
    case TACTICAL_BALL_CHASER:   return 50.0;
    case TACTICAL_PRESSER:       return 20.0;
    // v5.1: was 8.0
    // 中文：v5.1：原值为 8.0
    case TACTICAL_COVER:         return 5.0;
    case TACTICAL_HOLD_POSITION: return 2.0;
    case TACTICAL_SUPPORT:       return 8.0;
    case TACTICAL_RUNNER:        return 15.0;
    case TACTICAL_OVERLAP:       return 25.0;
    case TACTICAL_FINISH:        return 20.0;
    case TACTICAL_MARK:          return 12.0;
    case TACTICAL_NONE:
    default:                     return 0.0;
    }
}

/*-------------------------------------------------------------------*/
/*!
  \brief allowed maximum positional offset in Y for each tactical role
  中文：各战术角色允许的 Y 方向最大偏移 (m)

  与 getRoleMaxOffsetX 同一语义，横向（Y）幅度整体小于纵向，
  防止全队横向扎堆。
*/
double
TacticalContext::getRoleMaxOffsetY( TacticalRole role )
{
    switch ( role )
    {
    case TACTICAL_BALL_CHASER:   return 35.0;
    case TACTICAL_PRESSER:       return 12.0;
    // v5.1: was 6.0
    // 中文：v5.1：原值为 6.0
    case TACTICAL_COVER:         return 4.0;
    case TACTICAL_HOLD_POSITION: return 2.0;
    case TACTICAL_SUPPORT:       return 8.0;
    case TACTICAL_RUNNER:        return 5.0;
    case TACTICAL_OVERLAP:       return 10.0;
    case TACTICAL_FINISH:        return 12.0;
    case TACTICAL_MARK:          return 10.0;
    case TACTICAL_NONE:
    default:                     return 0.0;
    }
}

/*-------------------------------------------------------------------*/
/*!
  阵型邻接度 — 量化两个阵型位置之间的"关联紧密度"

  位置分组:
    0=GK(1), 1=CB(2-3), 2=SB(4-5), 3=DM(6),
    4=SH(7-8), 5=SF(9-10), 6=CF(11)

  返回: 同组=1.0, 相邻组=0.7, 隔一组=0.4, 更远=0.1
*/
namespace {
inline
double
formationAdjacency( int unum_a, int unum_b )
{
    auto group = []( int u ) -> int {
        if ( u == 1 )  return 0;  // GK
        if ( u <= 3 )  return 1;  // CB
        if ( u <= 5 )  return 2;  // SB
        if ( u == 6 )  return 3;  // DM
        if ( u <= 8 )  return 4;  // SH
        if ( u <= 10 ) return 5;  // SF
        return 6;                 // CF
    };
    int g_dist = std::abs( group( unum_a ) - group( unum_b ) );
    if ( g_dist == 0 ) return 1.0;
    if ( g_dist == 1 ) return 0.7;
    if ( g_dist == 2 ) return 0.4;
    return 0.1;
}
}

/*-------------------------------------------------------------------*/
/*!
  去中心化空位检测:
  每个球员在每个周期独立调用此方法，检查指定阵型槽位是否空缺。

  空缺条件:
  1. 该槽位球员的实际位置偏离阵型位 > GAP_THRESHOLD (8m)
  2. 且无任何队友在阵型位 10m 内补位
*/
bool
TacticalContext::isSlotVacant( const WorldModel & wm,
                                int slot_unum )
{
    static const double GAP_THRESHOLD = 8.0;
    static const double COVER_RADIUS  = 10.0;

    if ( slot_unum < 1 || slot_unum > 11 ) return false;

    const Vector2D form_pos = Strategy::i().getPosition( slot_unum );

    // --- Find the actual position of the player in this slot ---
    // 中文：─── 找到该槽位球员的实际位置 ───
    Vector2D actual;
    bool found = false;

    if ( slot_unum == wm.self().unum() )
    {
        actual = wm.self().pos();
        found = true;
    }
    else
    {
        // PlayerCont = std::list<PlayerObject> (value container, access via .)
        // 中文：PlayerCont = std::list<PlayerObject>（值容器，用 . 访问）
        for ( auto & mate : wm.teammates() )
        {
            if ( mate.unum() == slot_unum )
            {
                actual = mate.pos();
                found = true;
                break;
            }
        }
    }

    if ( ! found ) return false;
    // Cannot see this player, cannot judge
    // 中文：看不到该球员，无法判断

    // --- Player deviation > threshold? ---
    // 中文：─── 球员偏离 > 阈值? ───
    if ( actual.dist( form_pos ) < GAP_THRESHOLD )
        return false;

    // --- Is anyone covering near the formation position? ---
    // 中文：─── 有人在阵型位附近补位? ───
    // Check teammate
    // 中文：检查队友
    for ( auto & mate : wm.teammates() )
    {
        if ( mate.unum() != slot_unum
             && mate.pos().dist( form_pos ) < COVER_RADIUS )
            return false;
    }
    // Check self
    // 中文：检查自己
    if ( slot_unum != wm.self().unum()
         && wm.self().pos().dist( form_pos ) < COVER_RADIUS )
        return false;

    return true;
}

/*-------------------------------------------------------------------*/
/*!
  去中心化空位填补偏移 — HELIOS 原生架构的核心方法

  每个球员在 doMove() 中调用此方法，独立判断:
  "是否存在阵型空缺? 我是最合适补位的人吗?"

  填补规则:
  - BALL_CHASER / FINISH 不补位（有更高优先级的任务）
  - MAR/PRESSER 也不补位（有自己的盯人/逼抢目标）
  - HOLD_POSITION / COVER / SUPPORT 是主要补位候选
  - 候选评分: (1/(dist+1)) × (0.6 + 0.4×邻接度)
  - 填补距离上限: 20m（太远不补）
  - 偏移上限: 8m（单步不补太多）
*/
Vector2D
TacticalContext::computeGapFillOffset( const WorldModel & wm,
                                         int self_unum,
                                         TacticalRole self_role )
{
    static const double MAX_FILL_RANGE  = 20.0;
    // Beyond this distance, no gap fill considered
    // 中文：超过此距离不考虑补位
    static const double MAX_FILL_OFFSET = 8.0;
    // Single-step fill upper limit
    // 中文：单步填补上限

    // BALL_CHASER / FINISH / MARK do not cover (have tasks)
    // 中文：BALL_CHASER / FINISH / MARK 不补位（有任务在身）
    if ( self_role == TACTICAL_BALL_CHASER
         || self_role == TACTICAL_FINISH
         || self_role == TACTICAL_MARK )
    {
        return Vector2D( 0.0, 0.0 );
    }

    const Vector2D self_pos = wm.self().pos();

    int best_slot = 0;
    double best_score = -1.0;
    Vector2D best_offset( 0.0, 0.0 );

    for ( int unum = 1; unum <= 11; ++unum )
    {
        if ( unum == self_unum ) continue;
        if ( unum == 1 ) continue;
        // Skip goalkeeper; do not fill GK position
        // 中文：跳过门将，不要补门将的位置

        if ( ! isSlotVacant( wm, unum ) ) continue;

        const Vector2D slot_pos = Strategy::i().getPosition( unum );

        // --- Decentralized "unique claimer" ---
        // 中文：─── 去中心化"唯一认领者" ───
        // Claim only if self is the nearest outfield player to that gap's formation position
        // 中文：仅当自己是当前离该空当阵型位最近的外场球员时才认领，
        // Ensure each gap is filled by only one player, no clustering on the same gap.
        // 中文：保证每个空缺只有一名球员去补，杜绝多人扎堆同一空当。
        double nearest = self_pos.dist( slot_pos );
        bool self_is_claimant = true;
        for ( auto & mate : wm.teammates() )
        {
            if ( mate.unum() == unum ) continue;
            const double d = mate.pos().dist( slot_pos );
            if ( d < nearest ) { nearest = d; self_is_claimant = false; break; }
        }
        if ( ! self_is_claimant ) continue;
        if ( nearest > MAX_FILL_RANGE ) continue;

        const double adj   = formationAdjacency( self_unum, unum );
        const double score = ( 1.0 / ( nearest + 1.0 ) ) * ( 0.6 + 0.4 * adj );

        if ( score > best_score )
        {
            best_score  = score;
            best_slot   = unum;

            // Compute bounded fill offset
            // 中文：计算有界填补偏移
            Vector2D to_slot = slot_pos - self_pos;
            const double mag = to_slot.r();
            // Defensive: skip offset when too close (avoid divide-by-zero).
            // 中文：防御性编程：距离过近时无需偏移，避免除以零
            if ( mag < 1e-3 )
            {
                to_slot = Vector2D( 0.0, 0.0 );
            }
            else if ( mag > MAX_FILL_OFFSET )
            {
                to_slot *= MAX_FILL_OFFSET / mag;
            }
            best_offset = to_slot;
        }
    }

    return best_offset;
}
