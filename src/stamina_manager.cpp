// -*-c++-*-

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "stamina_manager.h"

#include <rcsc/common/server_param.h>
#include <rcsc/common/logger.h>
#include <rcsc/player/world_model.h>
#include <rcsc/player/player_agent.h>
#include <rcsc/player/intercept_table.h>
#include <rcsc/game_mode.h>
#include <rcsc/geom/vector_2d.h>

#include <algorithm>
#include <cmath>

using namespace rcsc;

/*===================================================================*/
/*  常量                                                              */
/*===================================================================*/
namespace {
const int ADRENALINE_COOLDOWN_CYCLES = 50;
// adrenaline cooldown: 50 cycles
// 中文：肾上腺素冷却 50 周期
const double ADRENALINE_DEBT_COST = 0.5;
// adrenaline burst fatigue cost
// 中文：肾上腺素爆发的疲劳代价
const int SECOND_WIND_REST_THRESH = 30;
// Consecutive rest cycles needed to trigger second wind
// 中文：触发第二春所需连续休息周期
const double SECOND_WIND_DEBT_MULT = 1.5;
// second-wind trigger debt threshold multiplier
// 中文：第二春触发债务阈值倍数
const double SECOND_WIND_BUDGET_BOOST = 0.25;
// second-wind recovery amount
// 中文：第二春恢复量
const double SECOND_WIND_DEBT_REDUCE = 0.7;
// second-wind debt reduction factor
// 中文：第二春债务削减系数
}

/*===================================================================*/
/*  构造函数 — 7 套位置画像                                           */
/*===================================================================*/

StaminaManager::StaminaManager()
{
    /* ═══ POS_GK (0) — 门将 ═══
       几乎不跑，只在禁区内短距离扑救。
       无氧储备低（不需要反复冲刺），疲劳累积极慢。
       比赛阶段影响最小（始终保留体力给扑救）。
    */
    M_profiles[0] = {
        // v3.0 base
        // 中文：v3.0 基础
        /* 冲刺阈值      */ 0.85,
        /* 节能阈值    */ 0.40,
        /* 节能迟滞   */ 0.08,
        /* 冲刺功率          */ 0.75,
        /* 常规功率          */ 0.55,
        /* 节能功率        */ 0.35,
        /* 预算比率          */ 0.40,
        /* 紧急覆盖倍率    */ 1.20,
        /* 恢复优先级     */ 3,
        /* 终场加成         */ 1.10,
        /* 领先保全             */ 0.78,
        /* 落后拼命            */ 1.15,
        /* 角色阈值偏移 */ -0.06,
        // v4.0 anaerobic
        // 中文：v4.0 无氧
        /* 冲刺预算上限     */ 0.50,
        /* 每周期冲刺消耗  */ 0.08,
        /* 每周期冲刺恢复  */ 0.020,
        /* 休息时冲刺恢复   */ 0.040,
        // v4.0 fatigue debt
        // 中文：v4.0 疲劳债务
        /* 债务累积率       */ 0.002,
        /* 债务衰减率            */ 0.001,
        /* 债务阈值        */ 5.0,
        /* 每单位债务惩罚     */ 0.02,
        /* 债务曲线            */ DEBT_LINEAR,
        // v4.0 match phase
        // 中文：v4.0 比赛阶段
        /* 开局阶段倍率         */ 0.90,
        /* 主体阶段倍率            */ 1.00,
        /* 中后段倍率         */ 0.95,
        /* 疲劳阶段倍率         */ 0.90,
    };

    /* ═══ POS_CB (1) — 中后卫 ═══
       短促爆发型防守者：长休息 + 短冲刺回追。
       疲劳线性累积，恢复中优先级。
       比赛阶段影响中等——疲劳期会明显减速。
    */
    M_profiles[1] = {
        // v3.0
        0.70, 0.25, 0.08,  0.95, 0.70, 0.50,
        0.60, 1.30, 1, 1.12, 0.85, 1.20, 0.00,
        // v4.0 anaerobic
        // 中文：v4.0 无氧
        0.65, 0.06, 0.030, 0.060,
        // v4.0 fatigue
        // 中文：v4.0 疲劳
        0.003, 0.002, 4.0, 0.03, DEBT_LINEAR,
        // v4.0 phase
        // 中文：v4.0 阶段
        0.88, 1.00, 0.93, 0.88,
    };

    /* ═══ POS_SB (2) — 边后卫 ═══
       反复往返型：上下奔跑，冲刺频率高。
       无氧储备高（快肌纤维），但疲劳指数累积——反复冲刺越累越快。
       比赛阶段影响大——疲劳期和终场需要管理体能。
    */
    M_profiles[2] = {
        // v3.0
        0.65, 0.25, 0.06,  1.00, 0.80, 0.55,
        0.72, 1.25, 0, 1.18, 0.82, 1.25, -0.03,
        // v4.0 anaerobic — flank players have high anaerobic reserve
        // 中文：v4.0 无氧 — 边路球员无氧储备高
        0.80, 0.05, 0.035, 0.070,
        // v4.0 fatigue — exponential accumulation: repeated dashes tire faster
        // 中文：v4.0 疲劳 — 指数累积: 反复冲刺越累越快
        0.004, 0.002, 5.0, 0.03, DEBT_EXPONENTIAL,
        // v4.0 phase
        // 中文：v4.0 阶段
        0.85, 1.00, 0.90, 0.85,
    };

    /* ═══ POS_DM (3) — 防守中场 ═══
       全场引擎：持续中等强度跑动，偶尔冲刺。
       无氧储备最高（FM耐力最好），疲劳对数累积（越累越慢——耐力型）。
       恢复优先级最高（核心球员，需保持跑动能力）。
       比赛阶段影响最小——耐力好，全程稳定输出。
    */
    M_profiles[3] = {
        // v3.0
        0.60, 0.45, 0.05,  1.00, 0.82, 0.60,
        // v5.1: conserve 0.35→0.45
        // 中文：v5.1：保留体力阈值由 0.35→0.45
        0.68, 1.20, 2, 1.15, 0.88, 1.22, -0.05,
        // v4.0 anaerobic — highest reserve, lowest drain rate
        // 中文：v4.0 无氧 — 最高储备，最低消耗率
        0.85, 0.04, 0.040, 0.080,
        // v4.0 fatigue — logarithmic accumulation: endurance type, slows as it tires
        // 中文：v4.0 疲劳 — 对数累积: 耐力型，越累越慢
        0.003, 0.003, 6.0, 0.02, DEBT_LOGARITHMIC,
        // v4.0 phase — most stable
        // 中文：v4.0 阶段 — 最稳定
        0.90, 1.00, 0.95, 0.90,
    };

    /* ═══ POS_OH (4) — 进攻中场 ═══
       创造型中场：有球时爆发，无球时散步恢复。
       无氧储备中等，疲劳线性累积。
       开局保守（观察对手），主攻期全力。
    */
    M_profiles[4] = {
        // v3.0
        0.68, 0.25, 0.07,  0.95, 0.72, 0.52,
        0.65, 1.15, 1, 1.14, 0.85, 1.22, -0.01,
        // v4.0 anaerobic
        // 中文：v4.0 无氧
        0.75, 0.05, 0.035, 0.070,
        // v4.0 fatigue
        // 中文：v4.0 疲劳
        0.004, 0.002, 4.5, 0.03, DEBT_LINEAR,
        // v4.0 phase
        // 中文：v4.0 阶段
        0.85, 1.00, 0.90, 0.85,
    };

    /* ═══ POS_SF (5) — 边锋 ═══
       反复冲刺型：全场最高冲刺频率。
       无氧储备高，但疲劳指数累积（和SB一样，反复冲刺越累越快）。
       开局最保守（保存冲刺力），终场最拼命。
    */
    M_profiles[5] = {
        // v3.0
        0.65, 0.25, 0.06,  1.00, 0.78, 0.50,
        0.70, 1.10, 0, 1.20, 0.80, 1.28, -0.02,
        // v4.0 anaerobic — highest reserve (tied with DM), but faster drain
        // 中文：v4.0 无氧 — 最高储备（和DM并列），但消耗更快
        0.85, 0.05, 0.035, 0.070,
        // v4.0 fatigue — exponential accumulation: repeated dashes cost more
        // 中文：v4.0 疲劳 — 指数累积: 反复冲刺代价大
        0.005, 0.002, 5.0, 0.04, DEBT_EXPONENTIAL,
        // v4.0 phase — most conservative at kickoff, most aggressive at end
        // 中文：v4.0 阶段 — 开局最保守，终场最拼
        0.82, 1.00, 0.88, 0.82,
    };

    /* ═══ POS_CF (6) — 中锋 ═══
       爆发型刺客：平时散步，关键时刻全速冲刺。
       无氧储备中等（不需要反复冲刺，但每次冲刺都要全力）。
       疲劳指数累积（和SB/SF类似）。
       巡航强度最低（平时最省），但冲刺意愿最高。
    */
    M_profiles[6] = {
        // v3.0
        0.72, 0.25, 0.08,  0.95, 0.68, 0.45,
        0.75, 1.10, 0, 1.22, 0.80, 1.30, 0.00,
        // v4.0 anaerobic — moderate reserve, but high cost per dash
        // 中文：v4.0 无氧 — 中等储备，但每次冲刺消耗大
        0.70, 0.06, 0.030, 0.060,
        // v4.0 fatigue — exponential accumulation: burst-type players pay heavily for repeated dashes
        // 中文：v4.0 疲劳 — 指数累积: 爆发型球员反复冲刺代价大
        0.004, 0.002, 4.0, 0.03, DEBT_EXPONENTIAL,
        // v4.0 phase — conservative at kickoff, all-out at end
        // 中文：v4.0 阶段 — 开局保守，终场全力
        0.85, 1.00, 0.90, 0.85,
    };
}

/*-------------------------------------------------------------------*/
StaminaManager &
StaminaManager::instance()
{
    static StaminaManager s_instance;
    return s_instance;
}

/*===================================================================*/
/*  每周期状态更新                                                    */
/*===================================================================*/

const StaminaProfile &
StaminaManager::getProfile( int pos_cat )
{
    static const StaminaProfile s_default = {};
    // Safe fallback for extreme cases
    // 中文：极端情况下的安全回退

    const int idx = pos_cat;
    if ( idx < 0 || idx > 6 )
    {
        return s_default;
    }
    return instance().M_profiles[idx];
}

void
StaminaManager::updatePlayer( const WorldModel & wm )
{
    instance().updatePlayerImpl( wm );
}

void
StaminaManager::updatePlayerImpl( const WorldModel & wm )
{
    const int unum = wm.self().unum();
    if ( unum < 1 || unum > 11 ) return;

    PlayerStaminaState & state = M_states[unum];
    const StaminaProfile & p = getProfile( fm::posCategory( unum ) );

    const int cycle = wm.time().cycle();
    const double current_stamina = wm.self().stamina();

    // First call
    // 中文：首次调用
    if ( state.last_cycle < 0 )
    {
        state.last_cycle = cycle;
        state.last_stamina = current_stamina;
        state.sprint_budget = p.sprint_budget_capacity;
        return;
    }

    int delta = cycle - state.last_cycle;
    if ( delta <= 0 ) return;
    if ( delta > 10 ) delta = 1;
    // Abnormal jump, handle conservatively
    // 中文：异常跳变，保守处理

#ifdef FM_ENABLE_MOVE_FIX
    // S10-B1: the server resets stamina/effort/recovery to full at half time,
    // but these internal states persisted — phantom fatigue throttled the
    // whole second half with a half-empty budget, stale debt, a spent
    // adrenaline cooldown, and a consumed second-wind flag. Reset them all so
    // the second half starts with the same internal bookkeeping as kickoff.
    // 中文：半场服务器重置体力，内部状态同步重置（含冷却/第二春/模式标记），
    //       消除下半场幻影疲劳
    if ( state.last_cycle <= 3000 && cycle > 3000 )
    {
        state.sprint_budget = p.sprint_budget_capacity;
        state.fatigue_debt = 0.0;
        state.consecutive_sprints = 0;
        state.consecutive_rests = 0;
        state.adrenaline_cooldown = 0;
        state.second_wind_available = true;
        state.was_sprinting = false;
        state.current_mode = STAMINA_NORMAL;
    }
#endif

    // check whether dashing last cycle
    // 中文：─── 判断上周期是否在冲刺 ───
    // Judge by stamina change: stamina drop = dash, stamina rise/unchanged = rest
    // 中文：通过体力变化判断: 体力下降 = 冲刺, 体力上升/不变 = 休息
    // BUG FIX: original `|| state.was_sprinting` caused permanent sprinting once sprinting
    // 中文：BUG FIX: 原代码 `|| state.was_sprinting` 导致一旦 sprinting 永远
    // sprinting, sprint_budget keeps draining and fatigue_debt keeps accumulating, forever
    // 中文：sprinting，sprint_budget 持续耗尽且 fatigue_debt 持续累积，永远
    // Do not take the recovery branch. All players' dash power gradually drops to a very low value.
    // 中文：不走恢复分支。所有球员的 dash power 会逐渐降到极低值。
    // Fix: judge only by actual stamina change, don't inherit last-cycle sprinting state.
    // 中文：修复: 仅根据实际体力变化判断，不继承上周期的 sprinting 状态。
    const double stamina_delta = current_stamina - state.last_stamina;
    const bool was_sprinting = ( stamina_delta < -1.0 );

    // proactive rest detection
    // 中文：─── 主动休息检测 ───
    const bool is_active_rest = detectActiveRest( wm );

    // --- Update anaerobic sprint budget ---
    // 中文：─── 更新无氧冲刺预算 ───
    if ( was_sprinting )
    {
        state.sprint_budget -= p.sprint_deplete_per_cycle * delta;
        state.sprint_budget = std::max( 0.0, state.sprint_budget );
        state.consecutive_sprints += delta;
        state.consecutive_rests = 0;

        // --- Fatigue debt accumulation (non-linear) ---
        // 中文：─── 疲劳债务累积 (非线性) ───
        double debt_rate = computeDebtAccumulation( p,
                                                     p.debt_accumulate_rate,
                                                     state.consecutive_sprints );
        state.fatigue_debt += debt_rate * delta;
    }
    else
    {
        double recover_rate = is_active_rest
            ? p.sprint_recover_rest
            : p.sprint_recover_per_cycle;
#ifdef FM_ENABLE_MOVE_FIX
        // S10-B1: the sprint detector (stamina_delta < -1.0) counts ANY dash
        // as a sprint, so the budget drains under a normal dash/rest mix and
        // stays near-empty (ratio -0.10, stamina_factor downgrade,
        // RUNNER/OVERLAP refused). 3x recovery makes it track recent burst
        // intensity instead of match-long accumulation.
        // 中文：恢复×3，预算反映近期冲刺强度而非历史累积
        recover_rate *= 3.0;
#endif
        state.sprint_budget += recover_rate * delta;
        state.sprint_budget = std::min( p.sprint_budget_capacity,
                                         state.sprint_budget );
        state.consecutive_sprints = 0;
        state.consecutive_rests += delta;

        // --- Fatigue debt decay ---
        // 中文：─── 疲劳债务衰减 ───
        // Faster decay during active rest
        // 中文：主动休息时衰减更快
        double decay = p.debt_decay_rate * delta;
        if ( is_active_rest ) decay *= 1.5;
        state.fatigue_debt -= decay;
        state.fatigue_debt = std::max( 0.0, state.fatigue_debt );
    }

    // --- Second wind: full rest after heavy fatigue -> recovery pulse ---
    // 中文：─── 第二春: 重度疲劳后充分休息 → 恢复脉冲 ───
    if ( state.second_wind_available
         && state.fatigue_debt > p.debt_threshold * SECOND_WIND_DEBT_MULT
         && state.consecutive_rests > SECOND_WIND_REST_THRESH
         && state.sprint_budget < 0.3 )
    {
        double old_budget = state.sprint_budget;
        double old_debt = state.fatigue_debt;

        state.sprint_budget = std::min( p.sprint_budget_capacity,
                                         state.sprint_budget + SECOND_WIND_BUDGET_BOOST );
        state.fatigue_debt *= SECOND_WIND_DEBT_REDUCE;
        state.consecutive_rests = 0;
        state.second_wind_available = false;
        // Once per match
        // 中文：每场仅一次

        dlog.addText( Logger::TEAM,
                      "Stamina: *** SECOND WIND *** unum=%d budget %.2f→%.2f debt %.2f→%.2f",
                      unum, old_budget, state.sprint_budget, old_debt, state.fatigue_debt );
    }

    // --- Adrenaline cooldown decay ---
    // 中文：─── 肾上腺素冷却递减 ───
    if ( state.adrenaline_cooldown > 0 )
    {
        state.adrenaline_cooldown -= delta;
        if ( state.adrenaline_cooldown < 0 )
            state.adrenaline_cooldown = 0;
    }

    // save state
    // 中文：─── 保存状态 ───
    state.last_stamina = current_stamina;
    state.last_cycle = cycle;
    state.was_sprinting = was_sprinting;
}

/*-------------------------------------------------------------------*/
bool
StaminaManager::detectActiveRest( const WorldModel & wm ) const
{
    // 1. dead ball -> active rest
    // 中文：1. 死球 → 主动休息
    if ( wm.gameMode().type() != GameMode::PlayOn )
    {
        return true;
    }

    // 2. ball far -> active rest
    // 中文：2. 球很远 → 主动休息
    if ( wm.ball().distFromSelf() > 30.0 )
    {
        return true;
    }

    // 3. ball moving away from self -> active rest
    // 中文：3. 球正在远离自己 → 主动休息
    {
        Vector2D ball_to_self = wm.self().pos() - wm.ball().pos();
        double dot = ball_to_self.x * wm.ball().vel().x
                   + ball_to_self.y * wm.ball().vel().y;
        if ( dot < 0 && wm.ball().distFromSelf() > 15.0 )
        {
            return true;
        }
    }

    // 4. teammate possesses ball in opponent half, self in own half -> active rest
    // 中文：4. 队友控球在对方半场，自己在己方半场 → 主动休息
    if ( wm.existKickableTeammate()
         && wm.ball().pos().x > 0.0
         && wm.self().pos().x < 0.0 )
    {
        return true;
    }

    // 5. teammate about to intercept, self not nearest -> active rest
    // 中文：5. 队友即将截球，自己不是最近的 → 主动休息
    if ( ! wm.existKickableTeammate()
         && ! wm.existKickableOpponent() )
    {
        const int mate_min = wm.interceptTable()->teammateReachCycle();
        const int self_min = wm.interceptTable()->selfReachCycle();
        if ( mate_min < self_min - 3 && mate_min < 10 )
        {
            return true;
        }
    }

    return false;
}

/*===================================================================*/
/*  疲劳累积曲线计算                                                  */
/*===================================================================*/

double
StaminaManager::computeDebtAccumulation( const StaminaProfile & p,
                                         double base_rate,
                                         int consecutive_sprints ) const
{
    switch ( p.debt_curve )
    {
    case DEBT_EXPONENTIAL:
        // Repeated dashing gets faster while tired: 1.0, 1.05, 1.10, 1.16, 1.22, ...
        // 中文：反复冲刺越累越快: 1.0, 1.05, 1.10, 1.16, 1.22, ...
        return base_rate * ( 1.0 + consecutive_sprints * 0.05 );

    case DEBT_LOGARITHMIC:
        // endurance type slows with fatigue: 1.0, 0.98, 0.96, 0.94, ...
        // 中文：耐力型越累越慢: 1.0, 0.98, 0.96, 0.94, ...
        return base_rate / ( 1.0 + consecutive_sprints * 0.02 );

    case DEBT_LINEAR:
    default:
        return base_rate;
    }
}

/*===================================================================*/
/*  比赛阶段                                                          */
/*===================================================================*/

MatchPhase
StaminaManager::getMatchPhase( int cycle )
{
    if ( cycle < 1000 )  return PHASE_OPENING;
    if ( cycle < 3500 )  return PHASE_MAIN;
    if ( cycle < 5000 )  return PHASE_MIDLATE;
    if ( cycle < 5500 )  return PHASE_FATIGUE;
    return PHASE_ENDGAME;
}

double
StaminaManager::getMatchPhaseMultiplier( int pos_cat, int cycle ) const
{
    const StaminaProfile & p = M_profiles[
        std::max( 0, std::min( 6, pos_cat ) ) ];

    switch ( getMatchPhase( cycle ) )
    {
    case PHASE_OPENING:  return p.phase_opening_mult;
    case PHASE_MAIN:     return p.phase_main_mult;
    case PHASE_MIDLATE:  return p.phase_midlate_mult;
    case PHASE_FATIGUE:  return p.phase_fatigue_mult;
    case PHASE_ENDGAME:  return 1.0;
    // end game handled by score logic
    // 中文：终场由比分逻辑处理
    default:             return 1.0;
    }
}

/*===================================================================*/
/*  核心: dash power 比率计算                                         */
/*===================================================================*/

double
StaminaManager::getDashPowerRatio( int pos_cat,
                                   const WorldModel & wm,
                                   bool is_urgent )
{
    const double stamina = wm.self().stamina();
    const double stamina_max = ServerParam::i().staminaMax();
    const double stamina_rate = stamina / stamina_max;

    const int our_score = wm.ourSide() == LEFT
        ? wm.gameMode().scoreLeft() : wm.gameMode().scoreRight();
    const int opp_score = wm.ourSide() == LEFT
        ? wm.gameMode().scoreRight() : wm.gameMode().scoreLeft();
    const int goal_diff = our_score - opp_score;
    const int cycle = wm.time().cycle();
    const int unum = wm.self().unum();

#ifdef FM_ENABLE_MOVE_FIX
    // S10-B1b: healthy pass-through. If the server reports this player has
    // never dipped below the crash line (recovery still 1.0) and stamina is
    // comfortable, hand full power to the server's own stamina model — no
    // internal throttling. Only players who have actually stressed the tank
    // (recovery < 1) or are genuinely low fall back to managed pacing.
    // 中文：体力充足让权——服务器确认从未跌破崩溃线(recovery=1.0)且体力
    // 充裕时直接给满功率，内部不再限速；只有真正压过体力箱的球员才走管理配速
    if ( ! is_urgent
         && wm.self().recovery() >= 0.999
         && stamina_rate > 0.50 )
    {
        // S10-B2R: apply phase pacing (0.82-0.95) ONLY in the 3500-5500
        // window. Natural experiment from the B1b batch: the two halves ran
        // the same volume at the same score pressure, yet the MAIN phase
        // (multiplier 1.00) produced 62 floor-hits vs 7 under the
        // midlate/fatigue multipliers (0.82-0.95). OPENING / MAIN / ENDGAME
        // stay at full power — no new throttling beyond the proven window.
        // 中文：B2-R：仅在 3500-5500 窗口让权值乘阶段配速。B1b 批自然实验：
        // 两个半场跑动量/失球压力相同,MAIN 乘数 1.00 触底 62 人次 vs
        // MIDLATE/FATIGUE 乘数 0.82-0.95 仅 7 人次。开局/主攻/终场保持满功率
        if ( cycle >= 3500 && cycle < 5500 && goal_diff > -2 )
        {
            return instance().getMatchPhaseMultiplier( pos_cat, cycle );
        }
        return 1.0;
    }
#endif

    return instance().computeDashPowerRatio( pos_cat, stamina_rate,
                                             getSprintBudget( unum ),
                                             getFatigueDebt( unum ),
                                             is_urgent, goal_diff,
                                             cycle, unum );
}

double
StaminaManager::computeDashPowerRatio( int pos_cat,
                                       double stamina_rate,
                                       double sprint_budget,
                                       double fatigue_debt,
                                       bool is_urgent,
                                       int goal_diff,
                                       int cycle,
                                       int unum )
{
    const StaminaProfile & p = getProfile( pos_cat );
    double ratio = 0.0;

#ifdef FM_ENABLE_MOVE_FIX
    // S10-B1: the server starts decaying effort/recovery below stamina_rate
    // 0.30 (the crash line). Several profiles (CB/SB/OH/SF/CF) had
    // conserve_threshold 0.25 < 0.30, so cruise kept draining past the crash
    // line before conserve engaged — the direct cause of SB/DM collapsing
    // before half time. Clamp the conserve floor above the crash line:
    // spend down to ~0.32, then protect the tank.
    // 中文：服务器在体力率<0.30 开始衰减 effort/recovery(崩溃线)；
    // 原 conserve 阈值 0.25<0.30,巡航会烧过崩溃线才节能——
    // 边后卫/后腰半场前崩盘的直接原因。节能地板抬到 0.32(崩溃线之上)。
    const double conserve_thr = std::max( p.conserve_threshold, 0.32 );
#else
    const double conserve_thr = p.conserve_threshold;
#endif

    // --- Physical limits ---
    // 中文：─── 物理极限 ───
    if ( stamina_rate < 0.01 )
    {
        return 0.05;
    }

    // --- Adrenaline burst: emergency + anaerobic depleted + cooldown ready ---
    // 中文：─── 肾上腺素爆发: 紧急 + 无氧见底 + 冷却就绪 ───
    if ( is_urgent )
    {
        PlayerStaminaState & state = M_states[unum];

        if ( state.adrenaline_cooldown <= 0 && sprint_budget < 0.3 )
        {
            // adrenaline trigger: ignore all fatigue, full burst
            // 中文：肾上腺素触发: 无视一切疲劳，全力爆发
            state.adrenaline_cooldown = ADRENALINE_COOLDOWN_CYCLES;
            state.fatigue_debt += ADRENALINE_DEBT_COST;
            state.was_sprinting = true;

            dlog.addText( Logger::TEAM,
                          "Stamina: *** ADRENALINE *** unum=%d budget=%.2f debt=%.2f→%.2f",
                          unum, sprint_budget, fatigue_debt, state.fatigue_debt );

            return 1.0;
        }

        // Normal urgency: still full effort but no extra overdraft
        // 中文：普通紧急: 仍全力但无额外透支
#ifdef FM_ENABLE_MOVE_FIX
        // S10-B2R: urgent taper — the 0.85/0.65 curve that used to live in
        // strategy.cpp's front bypass now guards EVERY urgent path here
        // (LINE_BREACH and OFFSIDE now fall through; FREE_BALL never had a
        // taper at all). A near-empty tank never answers an emergency at
        // full power.
        // 中文：B2-R：紧急收敛——原前置旁路的 0.85/0.65 曲线移入此处,
        // 守护所有紧急路径(LINE_BREACH/OFFSIDE 现在落入;FREE_BALL 原本
        // 完全没有 taper);油箱见底不以满功率应急
        ratio = std::min( 1.0, p.sprint_power * p.emergency_override );
        if ( stamina_rate < 0.25 ) return std::min( ratio, 0.65 );
        if ( stamina_rate < 0.45 ) return std::min( ratio, 0.85 );
        return ratio;
#else
        ratio = std::min( 1.0, p.sprint_power * p.emergency_override );
        return ratio;
#endif
    }

    // --- Anaerobic depleted: cannot sprint; fall back to NORMAL or CONSERVE ---
    // 中文：─── 无氧见底: 不能冲刺，降级到 NORMAL 或 CONSERVE ───
    bool can_sprint = ( sprint_budget > 0.15 && stamina_rate > p.sprint_threshold );

    // --- Fatigue debt effect: raise sprint threshold ---
    // 中文：─── 疲劳债务影响: 提高冲刺门槛 ───
    double effective_sprint_thr = p.sprint_threshold;
    if ( fatigue_debt > p.debt_threshold )
    {
        double excess = fatigue_debt - p.debt_threshold;
        effective_sprint_thr += excess * p.debt_penalty_per_unit;
        effective_sprint_thr = std::min( 0.95, effective_sprint_thr );
        can_sprint = can_sprint && ( stamina_rate > effective_sprint_thr );
    }

    // --- Determine stamina mode ---
    // 中文：─── 确定体力模式 ───
    StaminaMode mode;

    if ( ! can_sprint
         && stamina_rate < conserve_thr )
    {
        mode = STAMINA_CONSERVE;
    }
    else if ( ! can_sprint )
    {
        mode = STAMINA_NORMAL;
    }
    else if ( stamina_rate < conserve_thr )
    {
        mode = STAMINA_CONSERVE;
    }
    else if ( cycle > 5000 && goal_diff <= 0
              && stamina_rate > effective_sprint_thr - 0.05 )
    {
        mode = STAMINA_SPRINT;
        // end game: losing or drawing
        // 中文：终场落后/平局
    }
    else if ( goal_diff >= 2 && cycle > 4000 )
    {
        mode = STAMINA_CONSERVE;
        // Large lead
        // 中文：大比分领先
    }
    else if ( goal_diff >= 1 && cycle > 5500 )
    {
        mode = STAMINA_CONSERVE;
    }
    else
    {
        mode = STAMINA_NORMAL;
    }

    // Save mode
    // 中文：保存模式
    M_states[unum].current_mode = mode;

    // --- Mode-specific baseline power ---
    // 中文：─── 模式对应基准功率 ───
    switch ( mode )
    {
    case STAMINA_SPRINT:   ratio = p.sprint_power;  break;
#ifdef FM_ENABLE_MOVE_FIX
    // S10-B1: NORMAL cruise = near-full power. Old normal_power (0.68-0.82)
    // capped the whole team ~20% below opponent speed for 5000/6000 cycles
    // (SPRINT mode unreachable before cycle 5000). Measured p90 0.699 vs 0.905.
    // 中文：巡航=接近满功率；节能仍由 CONSERVE 模式负责
    case STAMINA_NORMAL:   ratio = p.sprint_power;  break;
#else
    case STAMINA_NORMAL:   ratio = p.normal_power;  break;
#endif
    case STAMINA_CONSERVE: ratio = p.conserve_power; break;
    }

    // gradual stamina-rate tuning
    // 中文：─── 体力率渐进微调 ───
    if ( stamina_rate > 0.80 )      ratio += 0.05;
    else if ( stamina_rate > 0.65 ) { /* 不变 */ }
    else if ( stamina_rate > 0.50 ) ratio -= 0.05;
    else                            ratio -= 0.10;

    // --- Anaerobic reserve fine-tuning ---
    // 中文：─── 无氧储备微调 ───
    // Anaerobic sufficient: +3%, anaerobic low: -5~10%
    // 中文：无氧充足: +3%, 无氧偏低: -5~10%
    if ( sprint_budget > 0.7 )      ratio += 0.03;
    else if ( sprint_budget < 0.2 ) ratio -= 0.10;
    else if ( sprint_budget < 0.4 ) ratio -= 0.05;

    // --- Fatigue debt penalty ---
    // 中文：─── 疲劳债务惩罚 ───
    if ( fatigue_debt > p.debt_threshold )
    {
        double excess = fatigue_debt - p.debt_threshold;
        double penalty = excess * p.debt_penalty_per_unit * 0.5;
        penalty = std::min( 0.40, penalty );
        // Up to -40%
        // 中文：最多 -40%
        ratio *= ( 1.0 - penalty );
    }

    // --- Match-phase pacing ---
    // 中文：─── 比赛阶段配速 ───
    ratio *= getMatchPhaseMultiplier( pos_cat, cycle );

    // --- Score awareness ---
    // 中文：─── 比分感知 ───
    if ( goal_diff >= 2 )
    {
        ratio *= p.lead_save;
    }
    else if ( goal_diff == 1 )
    {
        ratio *= ( p.lead_save + 0.05 );
    }
    else if ( goal_diff == -1 )
    {
        ratio *= p.trail_burn;
    }
    else if ( goal_diff <= -2 )
    {
#ifdef FM_ENABLE_MOVE_FIX
        // S10-B2R: trail_burn guard — this multiply sits AFTER the fatigue
        // debt, phase pacing and conserve floor, so it multiplied every
        // guard back up to the clamp and burned low-stamina players through
        // the crash line (B1b batch: 74 floor-hits, 100% while trailing by
        // 3+). Below 45% of the tank the comeback multiplier no longer
        // applies; profile pacing and the 0.32 conserve floor take over.
        // 中文：B2-R：追分乘数护栏——此乘法位于疲劳债务/阶段配速/节能地板
        // 之后,曾把所有守护乘回钳位值,把低体力球员烧穿崩溃线(B1b 批 74
        // 人次触底,100% 发生在落后 3+ 时)。体力率<0.45 时不乘,画像配速
        // 与 0.32 节能地板接管
        if ( stamina_rate >= 0.45 )
        {
            ratio *= std::min( 1.35, p.trail_burn + 0.08 );
        }
#else
        ratio *= std::min( 1.35, p.trail_burn + 0.08 );
#endif
    }

    // --- End-game bonus ---
    // 中文：─── 终场加成 ───
    if ( cycle > 5500 && goal_diff <= 0 )
    {
        ratio *= p.endgame_boost;
    }

    // FM composure efficiency: calmer players waste less energy
    // 中文：─── FM 镇定效率: 镇定高的球员浪费更少能量 ───
    // Calm 1.0 (DM) → ratio *= 0.9925 (saves 0.75%)
    // 中文：镇定 1.0 (DM) → ratio *= 0.9925 (省 0.75%)
    // Calm 0.70 (GK) → ratio *= 1.0 (unchanged)
    // 中文：镇定 0.70 (GK) → ratio *= 1.0 (不变)
    {
        double composure = fm::composureFactor( pos_cat );
        ratio *= ( 1.0 - ( composure - 0.70 ) * 0.025 );
    }

    // --- Clamp ---
    // 中文：─── 夹紧 ───
    ratio = std::max( 0.20, std::min( 1.0, ratio ) );

    dlog.addText( Logger::TEAM,
                  "Stamina: #%d pos=%d mode=%s stam=%.2f budget=%.2f debt=%.2f"
                  " phase=%s ratio=%.3f",
                  unum, pos_cat, modeName( mode ), stamina_rate,
                  sprint_budget, fatigue_debt,
                  phaseName( getMatchPhase( cycle ) ), ratio );

    return ratio;
}

/*===================================================================*/
/*  角色执行检查                                                      */
/*===================================================================*/

bool
StaminaManager::canExecuteRole( int unum,
                                int pos_cat,
                                double stamina_rate,
                                int tactical_role )
{
    const StaminaProfile & p = getProfile( pos_cat );

    // Very low stamina: only BALL_CHASER allowed
    // 中文：极低体力: 只允许 BALL_CHASER
    if ( stamina_rate < 0.15 )
    {
        return ( tactical_role == 1 );
    }

    // GK passes unconditionally.
    // 中文：门将无条件通过
    if ( pos_cat == fm::POS_GK )
    {
        return true;
    }

    // Base threshold
    // 中文：基础门槛
    const double role_base = fm::roleStaminaThreshold( pos_cat, tactical_role );
    const double threshold = role_base + p.role_threshold_offset;

    if ( stamina_rate <= threshold )
    {
        return false;
    }

    // v4.0: high-intensity roles must also check anaerobic reserve and fatigue debt
    // 中文：v4.0: 高强度角色还需检查无氧储备和疲劳债务
    // Fix: wrong role constants. RUNNER=6 (not 5), OVERLAP=7
    // 中文：修复：角色常量有误。RUNNER=6（非5），OVERLAP=7
    // BALL_CHASER exempt -- chasing ball is never optional
    // 中文：BALL_CHASER 豁免——追球永远不是可选项
    if ( tactical_role == 6 // RUNNER
         || tactical_role == 7 ) // OVERLAP
    {
        const PlayerStaminaState & state = instance().M_states[unum];

        // Anaerobic depleted -> cannot perform dash role
        // 中文：无氧见底 → 不能执行冲刺角色
        if ( state.sprint_budget < 0.10 )
        {
            return false;
        }

        // Fatigue debt too high -> cannot perform dash role
        // 中文：疲劳债务过高 → 不能执行冲刺角色
        if ( state.fatigue_debt > p.debt_threshold * 2.0 )
        {
            return false;
        }
    }

    return true;
}

/*===================================================================*/
/*  角色修饰符                                                        */
/*===================================================================*/

double
StaminaManager::getRoleDashModifier( int pos_cat,
                                     int tactical_role,
                                     double stamina_rate )
{
    const StaminaProfile & p = getProfile( pos_cat );

#ifdef FM_ENABLE_MOVE_FIX
    // S10-B1b: role modifiers exist to save stamina, but when the tank is
    // comfortable (stamina > 50%) saving is exactly what the server does not
    // need — a role cap here is pure speed loss (measured: SUPPORT capped the
    // team at ~0.72x even after the base ratio had already reached 1.0).
    // Healthy players move at full power regardless of role; the role curve
    // only applies once stamina is genuinely tight.
    // 中文：角色修饰符的初衷是省体力；体力充裕(>50%)时省体力正是多余的——
    // 实测 SUPPORT 在基础比率已到 1.0 时仍把全队压在 0.72x。健康时角色
    // 一律满功率，仅当体力真正紧张时才按角色曲线降速
    if ( stamina_rate > 0.50 )
    {
        return 1.0;
    }
#endif

    // Fix: role constants mismatch. Correct mapping based on
    // 中文：修复：角色常量不匹配。正确的映射依据
    // TacticalRole enum: NONE=0, BALL_CHASER=1, PRESSER=2, COVER=3,
    // 中文：TacticalRole 枚举：NONE=0, BALL_CHASER=1, PRESSER=2, COVER=3,
    // HOLD_POSITION=4, SUPPORT=5, RUNNER=6, OVERLAP=7, FINISH=8, MARK=9
    switch ( tactical_role )
    {
    case 1:  return 1.0;                                    // BALL_CHASER
    case 2:  return std::min( 1.0, p.normal_power + 0.15 ); // PRESSER
    case 3:  return std::min( 0.85, p.normal_power - 0.05 );// COVER
    case 4:  return p.conserve_power + 0.05;                // HOLD_POSITION
    case 5:  return std::min( 0.90, p.normal_power );
    // SUPPORT (energy-saving)
    // 中文：SUPPORT(节能)
    case 6:  return std::min( 1.0, p.sprint_power * 0.95 );
    // RUNNER (sprint forward)
    // 中文：RUNNER(向前冲刺)
    case 7:  return std::min( 1.05, p.sprint_power + 0.05 );// OVERLAP
    case 8:  return p.sprint_power;                         // FINISH
    case 9:  return std::min( 0.95, p.normal_power + 0.10 );// MARK
    default: return p.normal_power;                         // NONE
    }
}

/*===================================================================*/
/*  接球者专用                                                        */
/*===================================================================*/

double
StaminaManager::getReceiverDashPower( int unum,
                                      int pos_cat,
                                      double stamina_rate,
                                      double dist_to_target,
                                      double ball_eta,
                                      int near_opp_count,
                                      bool is_scoring_chance )
{
    const StaminaProfile & p = getProfile( pos_cat );
    const double max_power = ServerParam::i().maxDashPower();
    const PlayerStaminaState & state = instance().M_states[unum];

#ifdef FM_ENABLE_MOVE_FIX
    // S10-B1: same conserve-floor clamp as computeDashPowerRatio — keep the
    // receiver path consistent with the dash path so a receiver protects the
    // tank above the 0.30 crash line exactly like everyone else.
    // 中文：与主路径同一节能地板,接球路径不早于主路径透支
    const double conserve_thr = std::max( p.conserve_threshold, 0.32 );
#else
    const double conserve_thr = p.conserve_threshold;
#endif

    // --- Very close -> no sprint needed ---
    // 中文：─── 非常近 → 不需要冲刺 ───
    if ( dist_to_target < 2.0 )
    {
        return max_power * 0.35;
    }

    // --- Factor 1: distance ---
    // 中文：─── 因素 1: 距离 ───
    double dist_factor = std::max( 0.25, std::min( 1.0, dist_to_target / 15.0 ) );

    // --- Factor 2: time urgency ---
    // 中文：─── 因素 2: 时间紧迫度 ───
    double time_factor;
    if ( ball_eta < 6.0 )
    {
        time_factor = 1.0;
    }
    else if ( ball_eta < 15.0 )
    {
        time_factor = 1.0 - ( ball_eta - 6.0 ) / 9.0 * 0.45;
    }
    else
    {
        time_factor = 0.55;
    }

    // --- Factor 3: opponent pressure ---
    // 中文：─── 因素 3: 对手压力 ───
    double pressure_factor = 1.0;
    if ( near_opp_count > 0 )
    {
        pressure_factor = std::min( 1.6, 1.0 + near_opp_count * 0.12 );
    }

    // --- Factor 4: positional stamina strategy (incl. anaerobic + fatigue) ---
    // 中文：─── 因素 4: 位置体力策略 (含无氧+疲劳) ───
    double stamina_factor;
    if ( stamina_rate > p.sprint_threshold
         && state.sprint_budget > 0.4 )
    {
        stamina_factor = p.sprint_power;
    }
    else if ( stamina_rate > conserve_thr )
    {
        stamina_factor = p.normal_power;
    }
    else
    {
        stamina_factor = p.conserve_power;
    }

    // v4.0: fatigue debt penalty
    // 中文：v4.0: 疲劳债务惩罚
    if ( state.fatigue_debt > p.debt_threshold )
    {
        double excess = state.fatigue_debt - p.debt_threshold;
        double penalty = std::min( 0.30, excess * p.debt_penalty_per_unit * 0.5 );
        stamina_factor *= ( 1.0 - penalty );
    }

    // --- Factor 5: scoring opportunity ---
    // 中文：─── 因素 5: 得分机会 ───
    double scoring_factor = is_scoring_chance ? 1.20 : 1.0;

    // --- Combined ---
    // 中文：─── 综合 ───
    double optimal = max_power
                     * dist_factor
                     * time_factor
                     * stamina_factor
                     * std::max( pressure_factor, scoring_factor );

#ifdef FM_ENABLE_MOVE_FIX
    // S10-B1: a contested reception is a race. The dist×time×stamina product
    // routinely capped receivers at 0.3-0.5×max while opponents cut passes at
    // full speed. Contested receptions now run near-full power when the tank
    // allows; the floor respects the same 0.32 conserve floor as the dash
    // path — an empty tank is never pushed into a sprint race.
    // S10-B1b: a healthy receiver contests at FULL power (any margin loses
    // the race against a full-speed chaser); the 0.92 fallback only applies
    // once stamina drops below 0.50.
    // 中文：贴防接球=赛跑。健康(>50%)时全速接球；0.92 只在半油箱兜底；
    // 体力低于节能地板时不抬升，与主路径同一 0.32 地板，油箱见底不硬撑
    if ( near_opp_count > 0
         && stamina_rate > conserve_thr )
    {
        const double floor_power = ( stamina_rate > 0.50 )
            ? max_power
            : max_power * 0.92;
        optimal = std::max( optimal, floor_power );
    }
#endif

    optimal = std::max( max_power * 0.25, std::min( max_power, optimal ) );

    return optimal;
}

/*===================================================================*/
/*  DM 体能保护                                                        */
/*===================================================================*/

/*-------------------------------------------------------------------*/
/*!
  \brief DM 体能保护: 当 DM stamina < 0.4 × max 时返回 true
  DM 是全场跑动最多的位置，低体力时应减少逼抢范围，优先站位防守
*/
bool
StaminaManager::isDMLowStamina( const WorldModel & wm )
{
    const int unum = wm.self().unum();
    // Only applies to DM (unum 6 in our 4-2-3-1)
    // 中文：仅对 DM 生效 (4-2-3-1 阵型中 unum=6)
    if ( fm::posCategory( unum ) != fm::POS_DM )
    {
        return false;
    }

    const double stamina = wm.self().stamina();
    const double stamina_max = ServerParam::i().staminaMax();

    return stamina < 0.50 * stamina_max;
    // v5.1: was 0.4, DM conserves earlier
    // 中文：v5.1：原为 0.4，防守中场更早进入保留体力
}

/*===================================================================*/
/*  v4.0 查询 API                                                     */
/*===================================================================*/

double
StaminaManager::getSprintBudget( int unum )
{
    if ( unum < 1 || unum > 11 ) return 0.5;
    return instance().M_states[unum].sprint_budget;
}

double
StaminaManager::getFatigueDebt( int unum )
{
    if ( unum < 1 || unum > 11 ) return 0.0;
    return instance().M_states[unum].fatigue_debt;
}

double
StaminaManager::getFatigueDecisionModifier( int unum )
{
    if ( unum < 1 || unum > 11 ) return 1.0;

    const PlayerStaminaState & state = instance().M_states[unum];

    // Position category (see fm::posCategory for unified mapping)
    // 中文：位置类别 (统一映射见 fm::posCategory)
    int pos_cat = static_cast< int >( fm::posCategory( unum ) );

    const StaminaProfile & p = getProfile( pos_cat );

    double modifier = 1.0;

    // Fatigue debt affects decision
    // 中文：疲劳债务影响决策
    if ( state.fatigue_debt > p.debt_threshold )
    {
        double excess = state.fatigue_debt - p.debt_threshold;
        modifier -= excess * p.debt_penalty_per_unit * 0.3;
        modifier = std::max( 0.50, modifier );
    }

    // Anaerobic depleted -> more conservative
    // 中文：无氧见底 → 更保守
    if ( state.sprint_budget < 0.2 )
    {
        modifier *= 0.85;
    }

    return modifier;
}

StaminaMode
StaminaManager::getCurrentMode( int unum )
{
    if ( unum < 1 || unum > 11 ) return STAMINA_NORMAL;
    return instance().M_states[unum].current_mode;
}

/*===================================================================*/
/*  调试辅助                                                          */
/*===================================================================*/

const char *
StaminaManager::modeName( StaminaMode mode )
{
    switch ( mode )
    {
    case STAMINA_SPRINT:   return "SPRINT";
    case STAMINA_NORMAL:   return "NORMAL";
    case STAMINA_CONSERVE: return "CONSERVE";
    default:               return "UNKNOWN";
    }
}

const char *
StaminaManager::phaseName( MatchPhase phase )
{
    switch ( phase )
    {
    case PHASE_OPENING:  return "OPENING";
    case PHASE_MAIN:     return "MAIN";
    case PHASE_MIDLATE:  return "MIDLATE";
    case PHASE_FATIGUE:  return "FATIGUE";
    case PHASE_ENDGAME:  return "ENDGAME";
    default:             return "UNKNOWN";
    }
}
