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
    // 在 Strategy::update() 中调用:
    StaminaManager::updatePlayer( wm );
    // 获取 dash power 比率:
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
    PHASE_OPENING  = 0,  // 0-1000 cycles (开局试探)
    PHASE_MAIN     = 1,  // 1000-3500 (主攻期)
    PHASE_MIDLATE  = 2,  // 3500-5000 (中后段)
    PHASE_FATIGUE  = 3,  // 5000-5500 (疲劳期)
    PHASE_ENDGAME  = 4   // 5500-6000 (终场)
};

/*-------------------------------------------------------------------*/
/*! 疲劳累积曲线类型 */
enum DebtCurveType {
    DEBT_LINEAR       = 0,  // 线性累积 (CB/GK/OH)
    DEBT_EXPONENTIAL  = 1,  // 指数累积 — 反复冲刺越累越快 (SB/SF/CF)
    DEBT_LOGARITHMIC  = 2   // 对数累积 — 耐力型越累越慢 (DM)
};

/*-------------------------------------------------------------------*/
/*!
  \struct StaminaProfile
  \brief 位置专属体力画像 (26 个参数)
*/
struct StaminaProfile {
    // ═══ v3.0 基础参数 (12) ═══

    // 模式切换阈值
    double sprint_threshold;
    double conserve_threshold;
    double conserve_hysteresis;

    // 各模式基准 dash power 比率
    double sprint_power;
    double normal_power;
    double conserve_power;

    // 体力预算
    double budget_ratio;
    double emergency_override;

    // 恢复优先级 (0=高, 3=低)
    int recharge_priority;

    // 比赛阶段适应性
    double endgame_boost;
    double lead_save;
    double trail_burn;

    // 角色门槛偏移
    double role_threshold_offset;

    // ═══ v4.0 仿生参数 (14) ═══

    // ─── 无氧冲刺预算 (Anaerobic Sprint Budget) ───
    double sprint_budget_capacity;       // 最大无氧储备 (0-1)
    double sprint_deplete_per_cycle;     // 冲刺时每周期消耗量
    double sprint_recover_per_cycle;     // 正常跑动时每周期恢复量
    double sprint_recover_rest;          // 主动休息时每周期恢复量

    // ─── 疲劳债务 (Fatigue Debt) ───
    double debt_accumulate_rate;         // 冲刺时每周期累积率
    double debt_decay_rate;              // 非冲刺时每周期衰减率
    double debt_threshold;              // 开始影响性能的债务水平
    double debt_penalty_per_unit;       // 每单位超额债务的性能惩罚
    DebtCurveType debt_curve;           // 累积曲线类型

    // ─── 比赛阶段配速 ───
    double phase_opening_mult;          // 开局强度系数 (0-1000)
    double phase_main_mult;             // 主攻期强度 (1000-3500)
    double phase_midlate_mult;          // 中后段强度 (3500-5000)
    double phase_fatigue_mult;          // 疲劳期强度 (5000-5500)
};

/*-------------------------------------------------------------------*/
/*!
  \struct PlayerStaminaState
  \brief 每球员的跨周期体力状态
*/
struct PlayerStaminaState {
    double sprint_budget;           // 无氧储备 (0 ~ capacity)
    double fatigue_debt;            // 累积疲劳债务 (0+)
    double last_stamina;            // 上周期体力值
    int last_cycle;                 // 上周期周期号
    int consecutive_sprints;        // 连续冲刺周期数
    int consecutive_rests;          // 连续休息周期数
    int adrenaline_cooldown;        // 肾上腺素冷却剩余周期
    StaminaMode current_mode;       // 当前体力模式
    bool was_sprinting;             // 上周期是否在冲刺
    bool second_wind_available;     // 第二春是否可用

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

    // ─── 每周期更新 (在 Strategy::update 中调用) ───
    static void updatePlayer( const rcsc::WorldModel & wm );

    // ─── 核心 API ───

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

    // ─── v4.0 新增查询 API ───

    //! 无氧冲刺预算 (0-1)
    static double getSprintBudget( int unum );

    //! 疲劳债务 (0+)
    static double getFatigueDebt( int unum );

    /*!
      疲劳决策修饰符 (0.5-1.0)
      1.0 = 完全清醒，0.5 = 严重疲劳影响决策
      可用于: 传球安全度调整、盘带倾向降低、铲球激进度降低
    */
    static double getFatigueDecisionModifier( int unum );

    //! 当前比赛阶段
    static MatchPhase getMatchPhase( int cycle );

    //! 当前体力模式
    static StaminaMode getCurrentMode( int unum );

    // ─── 调试辅助 ───
    static const char * modeName( StaminaMode mode );
    static const char * phaseName( MatchPhase phase );

private:
    StaminaManager();
    StaminaManager( const StaminaManager & );
    const StaminaManager & operator=( const StaminaManager & );

    StaminaProfile M_profiles[7];
    PlayerStaminaState M_states[12];  // unum 1-11, index 0 unused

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
