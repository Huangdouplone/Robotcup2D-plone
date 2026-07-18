// -*-c++-*-
/*!
  \file stamina_manager.h
  \brief 仿生体力管理系统 v4.0 — Biomimetic Stamina System

  核心设计理念:
  - 双能量系统: 有氧(服务器stamina) + 无氧(冲刺预算 sprint_budget)
  - 疲劳债务: 全场累积，非线性曲线(指数/对数/线性)，影响性能基线
  - 比赛阶段配速: 开局试探→主攻→中后段→疲劳期→终场，各阶段强度不同
  - 主动休息: 球远/死球/队友控球时恢复加速
  - 肾上腺素爆发: 紧急情况临时透支，但事后代价
  - 第二春: 重度疲劳后充分休息触发的恢复脉冲
  - 疲劳决策影响: 疲劳越高，决策越保守(传球>盘带, 安全>冒险)
  - FM镇定效率: 镇定高的球员浪费更少能量
  - 7套位置专属画像，每套含 26 个参数
  - 长期可调: 所有参数集中在 profile 表中

  使用方式:
    #include "stamina_manager.h"
    // Called in Strategy::update():
    // 中文：在 Strategy::update() 中调用:
    StaminaManager::updatePlayer( wm );
    // get dash power ratio:
    // 中文：获取 dash power 比率:
    double ratio = StaminaManager::getDashPowerRatio( pos_cat, wm );
*/

#ifndef STAMINA_MANAGER_H
#define STAMINA_MANAGER_H

#include "fm_params.h"

namespace rcsc {
class WorldModel;
}

/*-------------------------------------------------------------------*/
/*! 体力模式 */
enum StaminaMode {
    STAMINA_SPRINT = 0,
    STAMINA_NORMAL = 1,
    STAMINA_CONSERVE = 2
};

/*-------------------------------------------------------------------*/
/*! 比赛阶段 */
enum MatchPhase {
    PHASE_OPENING  = 0,
    // 0-1000 cycles (opening probe)
    // 中文：0-1000 cycles (开局试探)
    PHASE_MAIN     = 1,
    // 1000-3500 (main attack phase)
    // 中文：1000-3500 (主攻期)
    PHASE_MIDLATE  = 2,
    // 3500-5000 (mid-late phase)
    // 中文：3500-5000 (中后段)
    PHASE_FATIGUE  = 3,
    // 5000-5500 (fatigue phase)
    // 中文：5000-5500 (疲劳期)
    PHASE_ENDGAME  = 4
    // 5500-6000 (end game)
    // 中文：5500-6000 (终场)
};

/*-------------------------------------------------------------------*/
/*! 疲劳累积曲线类型 */
enum DebtCurveType {
    DEBT_LINEAR       = 0,
    // linear accumulation (CB/GK/OH)
    // 中文：线性累积 (CB/GK/OH)
    DEBT_EXPONENTIAL  = 1,
    // Exponential accumulation - repeated dashes get tired faster (SB/SF/CF)
    // 中文：指数累积 — 反复冲刺越累越快 (SB/SF/CF)
    DEBT_LOGARITHMIC  = 2
    // Logarithmic accumulation — stamina type slows more when tired (DM)
    // 中文：对数累积 — 耐力型越累越慢 (DM)
};

/*-------------------------------------------------------------------*/
/*!
  \struct StaminaProfile
  \brief 位置专属体力画像 (26 个参数)
*/
struct StaminaProfile {
    // === v3.0 base parameters (12) ===
    // 中文：═══ v3.0 基础参数 (12) ═══

    // Mode-switch threshold
    // 中文：模式切换阈值
    double sprint_threshold;
    double conserve_threshold;
    double conserve_hysteresis;

    // Baseline dash power ratio per mode
    // 中文：各模式基准 dash power 比率
    double sprint_power;
    double normal_power;
    double conserve_power;

    // Stamina budget
    // 中文：体力预算
    double budget_ratio;
    double emergency_override;

    // Recovery priority (0=high, 3=low)
    // 中文：恢复优先级 (0=高, 3=低)
    int recharge_priority;

    // Match phase adaptability
    // 中文：比赛阶段适应性
    double endgame_boost;
    double lead_save;
    double trail_burn;

    // Role threshold offset
    // 中文：角色门槛偏移
    double role_threshold_offset;

    // === v4.0 bionic parameters (14) ===
    // 中文：═══ v4.0 仿生参数 (14) ═══

    // --- Anaerobic sprint budget (Anaerobic Sprint Budget) ---
    // 中文：─── 无氧冲刺预算 (Anaerobic Sprint Budget) ───
    double sprint_budget_capacity;
    // Max anaerobic reserve (0-1)
    // 中文：最大无氧储备 (0-1)
    double sprint_deplete_per_cycle;
    // Dash consumption per cycle
    // 中文：冲刺时每周期消耗量
    double sprint_recover_per_cycle;
    // Stamina recovered per cycle during normal run
    // 中文：正常跑动时每周期恢复量
    double sprint_recover_rest;
    // Recovery per cycle during active rest
    // 中文：主动休息时每周期恢复量

    // --- Fatigue debt (Fatigue Debt) ---
    // 中文：─── 疲劳债务 (Fatigue Debt) ───
    double debt_accumulate_rate;
    // Dash accumulation rate per cycle
    // 中文：冲刺时每周期累积率
    double debt_decay_rate;
    // Per-cycle decay rate when not dashing.
    // 中文：非冲刺时每周期衰减率
    double debt_threshold;
    // Debt level that starts affecting performance
    // 中文：开始影响性能的债务水平
    double debt_penalty_per_unit;
    // Performance penalty per unit of excess debt
    // 中文：每单位超额债务的性能惩罚
    DebtCurveType debt_curve;
    // accumulation curve type
    // 中文：累积曲线类型

    // --- Match-phase pacing ---
    // 中文：─── 比赛阶段配速 ───
    double phase_opening_mult;
    // Opening intensity factor (0-1000)
    // 中文：开局强度系数 (0-1000)
    double phase_main_mult;
    // Main attack phase intensity (1000-3500)
    // 中文：主攻期强度 (1000-3500)
    double phase_midlate_mult;
    // Mid-late game intensity (3500-5000)
    // 中文：中后段强度 (3500-5000)
    double phase_fatigue_mult;
    // Fatigue period intensity (5000-5500)
    // 中文：疲劳期强度 (5000-5500)
};

/*-------------------------------------------------------------------*/
/*!
  \struct PlayerStaminaState
  \brief 每球员的跨周期体力状态
*/
struct PlayerStaminaState {
    double sprint_budget;
    // Anaerobic reserve (0 ~ capacity)
    // 中文：无氧储备 (0 ~ capacity)
    double fatigue_debt;
    // accumulated fatigue debt (0+)
    // 中文：累积疲劳债务 (0+)
    double last_stamina;
    // Stamina value of previous cycle
    // 中文：上周期体力值
    int last_cycle;
    // Cycle number of previous cycle
    // 中文：上周期周期号
    int consecutive_sprints;
    // Number of consecutive dash cycles
    // 中文：连续冲刺周期数
    int consecutive_rests;
    // Number of consecutive rest cycles
    // 中文：连续休息周期数
    int adrenaline_cooldown;
    // adrenaline cooldown remaining cycles
    // 中文：肾上腺素冷却剩余周期
    StaminaMode current_mode;
    // Current stamina mode
    // 中文：当前体力模式
    bool was_sprinting;
    // Whether sprinting in previous cycle
    // 中文：上周期是否在冲刺
    bool second_wind_available;
    // second-wind available?
    // 中文：第二春是否可用

    PlayerStaminaState()
        : sprint_budget( 1.0 )
        , fatigue_debt( 0.0 )
        , last_stamina( 0.0 )
        , last_cycle( -1 )
        , consecutive_sprints( 0 )
        , consecutive_rests( 0 )
        , adrenaline_cooldown( 0 )
        , current_mode( STAMINA_NORMAL )
        , was_sprinting( false )
        , second_wind_available( true )
    { }
};

/*-------------------------------------------------------------------*/
/*!
  \class StaminaManager
  \brief 仿生体力管理单例 v4.0
*/
class StaminaManager {
public:
    static StaminaManager & instance();

    // --- Per-cycle update (called from Strategy::update) ---
    // 中文：─── 每周期更新 (在 Strategy::update 中调用) ───
    static void updatePlayer( const rcsc::WorldModel & wm );

    // --- Core API ---
    // 中文：─── 核心 API ───

    static const StaminaProfile & getProfile( int pos_cat );

    static double getDashPowerRatio( int pos_cat,
                                     const rcsc::WorldModel & wm,
                                     bool is_urgent = false );

    static bool canExecuteRole( int unum,
                                int pos_cat,
                                double stamina_rate,
                                int tactical_role );

    static double getRoleDashModifier( int pos_cat,
                                       int tactical_role,
                                       double stamina_rate );

    static double getReceiverDashPower( int unum,
                                        int pos_cat,
                                        double stamina_rate,
                                        double dist_to_target,
                                        double ball_eta,
                                        int near_opp_count,
                                        bool is_scoring_chance );

    // v4.0 new query API
    // 中文：─── v4.0 新增查询 API ───

    // ! anaerobic dash budget (0-1)
    // 中文：! 无氧冲刺预算 (0-1)
    static double getSprintBudget( int unum );

    // ! Fatigue debt (0+)
    // 中文：! 疲劳债务 (0+)
    static double getFatigueDebt( int unum );

    /*!
      疲劳决策修饰符 (0.5-1.0)
      1.0 = 完全清醒，0.5 = 严重疲劳影响决策
      可用于: 传球安全度调整、盘带倾向降低、铲球激进度降低
    */
    static double getFatigueDecisionModifier( int unum );

    // ! current match phase
    // 中文：! 当前比赛阶段
    static MatchPhase getMatchPhase( int cycle );

    // ! current stamina mode
    // 中文：! 当前体力模式
    static StaminaMode getCurrentMode( int unum );

    /*!
      \brief DM 体能保护: 判断 DM 是否体力不足，应减少逼抢
      \param wm 本地世界模型
      \return true 当 DM stamina < 0.4 × max
    */
    static bool isDMLowStamina( const rcsc::WorldModel & wm );

    // --- Debug helper ---
    // 中文：─── 调试辅助 ───
    static const char * modeName( StaminaMode mode );
    static const char * phaseName( MatchPhase phase );

private:
    StaminaManager();
    StaminaManager( const StaminaManager & );
    const StaminaManager & operator=( const StaminaManager & );

    StaminaProfile M_profiles[7];
    PlayerStaminaState M_states[12];
    // unum 1-11, index 0 unused
    // 中文：unum 1-11，索引 0 未使用

    void updatePlayerImpl( const rcsc::WorldModel & wm );
    bool detectActiveRest( const rcsc::WorldModel & wm ) const;
    double getMatchPhaseMultiplier( int pos_cat, int cycle ) const;
    double computeDebtAccumulation( const StaminaProfile & p,
                                    double base_rate,
                                    int consecutive_sprints ) const;

    /*!
      \brief 内部: 已知全部状态时计算 dash power 比率
    */
    double computeDashPowerRatio( int pos_cat,
                                  double stamina_rate,
                                  double sprint_budget,
                                  double fatigue_debt,
                                  bool is_urgent,
                                  int goal_diff,
                                  int cycle,
                                  int unum );
};

#endif // STAMINA_MANAGER_H
