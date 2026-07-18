// -*-c++-*-

/*!
  \file tactical_context.h
  \brief 战术上下文评估器 — 在静态位置角色之上叠加动态战术角色
*/

/////////////////////////////////////////////////////////////////////

#ifndef TACTICAL_CONTEXT_H
#define TACTICAL_CONTEXT_H

#include <rcsc/geom/vector_2d.h>

namespace rcsc {
class WorldModel;
}

/*-------------------------------------------------------------------*/
/*!
  战术角色枚举

  每个周期根据比赛局势（控球方、球员位置、拦截表）为每名球员
  分配一个战术角色，用于微调 doMove 中的目标位置、冲刺功率和
  拦截积极性。
*/
enum TacticalRole {
    TACTICAL_NONE = 0,
    //!< !< not evaluated
    //!< 中文：未评估
    TACTICAL_BALL_CHASER,
    //!< !< chaser: nearest outfielder to the ball -> chases the ball at full speed
    //!< 中文：追球者: 离球最近的外场球员 → 全力追球
    TACTICAL_PRESSER,
    //!< !< presser: second nearest defender -> steps up to apply pressure
    //!< 中文：逼抢者: 第二近的防守者 → 上前施压
    TACTICAL_COVER,
    //!< !< cover: other defenders -> defensive line shrinks to fill the gap
    //!< 中文：补位者: 其他后卫 → 防线收缩填补空当
    TACTICAL_HOLD_POSITION,
    //!< !< Hold formation: default behavior
    //!< 中文：保持阵型: 默认行为
    TACTICAL_SUPPORT,
    //!< !< supporter: provides pass options when a teammate has the ball
    //!< 中文：支援者: 队友持球时提供传球选项
    TACTICAL_RUNNER,
    //!< !< Forward runner: run without the ball to create space
    //!< 中文：前插者: 无球前插创造空间
    TACTICAL_OVERLAP,
    //!< !< Overlapping runner: wide player makes an outside run
    //!< 中文：套边者: 边路球员外切跑位
    TACTICAL_FINISH,
    //!< !< finisher: ready to shoot inside the shooting zone
    //!< 中文：终结者: 在射门区域内准备射门
    TACTICAL_MARK
    //!< !< marker: tracks a specific opponent, stays between opponent and goal
    //!< 中文：盯防者: 跟踪特定对手，站在对手与球门之间
};

/*-------------------------------------------------------------------*/
/*!
  \class TacticalContext
  \brief 单例战术评估器

  使用方法（在 role_*.cpp 的 doMove 中）:
  \code
      TacticalRole role = TacticalContext::instance().evaluate(
          agent->world(), wm.self().unum() );
  \endcode

  也可通过 Strategy 查询:
  \code
      TacticalRole role = Strategy::i().getTacticalRole( unum );
  \endcode
*/
class TacticalContext {
public:

    static TacticalContext & instance();

    /*!
      \brief 评估指定球员的战术角色
      \param wm 当前世界模型
      \param self_unum 球员号码 (1-11)
      \return 战术角色枚举

      内部执行后处理管道:
        原始角色 → 体力检查 → 激进度动态阈值 → 球区域修正 → 磁滞过滤
    */
    TacticalRole evaluate( const rcsc::WorldModel & wm,
                           const int self_unum );

    /*!
      \brief 获取战术角色的中文名称（调试用）
    */
    static const char * roleName( TacticalRole role );

    /*!
      \brief 获取当前激进度因子 (0.0 = 保守, 1.0 = 全力进攻)
    */
    double aggressionFactor() const { return M_aggression; }

    /*!
      \brief 获取指定后卫的盯人目标对手号码
      \param defender_unum 后卫号码 (2-5)
      \return 对手号码, 0 表示无盯人目标
    */
    int getMarkTarget( int defender_unum ) const;

    /*!
      \brief 获取某球员当前角色的持续时间（周期数）
      \param unum 球员号码
      \return 角色已持续的周期数
    */
    int getRoleDuration( int unum ) const;

    /*!
      \brief 获取角色的最大 X 偏移（m）
      \param role 战术角色
      \return 沿 X 轴的最大偏移距离
    */
    static double getRoleMaxOffsetX( TacticalRole role );

    /*!
      \brief 获取角色的最大 Y 偏移（m）
      \param role 战术角色
      \return 沿 Y 轴的最大偏移距离
    */
    static double getRoleMaxOffsetY( TacticalRole role );

    // distributed gap detection and filling (HELIOS native: each player computes independently)
    // 中文：─── 分布式空位检测与填补（HELIOS 原生：每个球员独立计算）───

    /*!
      \brief 检查指定阵型槽位是否出现空缺
      \param wm 世界模型（含本地感知的队友位置）
      \param slot_unum 阵型槽位号码 (1-11)
      \return true 如果该位置球员偏离 > 8m 且无人在 10m 内补位
    */
    static bool isSlotVacant( const rcsc::WorldModel & wm,
                               int slot_unum );

    /*!
      \brief 去中心化空位填补偏移——每个球员独立判断"我是否该补位"
      \param wm 世界模型
      \param self_unum 自己的号码
      \param self_role 自己的当前战术角色
      \return 填补偏移向量（无填补需求时返回零向量）
    */
    static rcsc::Vector2D computeGapFillOffset( const rcsc::WorldModel & wm,
                                                  int self_unum,
                                                  TacticalRole self_role );

private:
    TacticalContext();
    TacticalContext( const TacticalContext & );
    const TacticalContext & operator=( const TacticalContext & );

    // --- Post-processing pipeline components ---
    // 中文：─── 后处理管道组件 ───

    // ! stamina check: whether the role has enough stamina to execute
    // 中文：! 体力检查: 该角色是否有足够体力执行
    static bool hasStaminaForRole( const rcsc::WorldModel & wm,
                                   TacticalRole role );

    // ! Hysteresis filter: prevent role from changing every cycle
    // 中文：! 磁滞过滤: 防止角色每周期跳变
    TacticalRole applyHysteresis( int unum, TacticalRole raw_role );

    // ! Compute aggression factor (based on score difference + match time)
    // 中文：! 计算激进度因子 (基于比分差 + 比赛时间)
    static double computeAggression( const rcsc::WorldModel & wm );

    // ! Ball-area adjustment: fine-tune role by the ball's area (int area = Strategy::BallArea)
    // 中文：! 球区域修正: 根据球所在区域微调角色 (int area = Strategy::BallArea)
    static void applyBallAreaModifiers( int ball_area,
                                         int self_unum,
                                         TacticalRole & role );

    // ! Check whether team needs defensive retreat: penalty arc area has < 3 teammates
    // 中文：! 检测是否需要防守回收: 禁区弧顶区域我方人数 < 3 人
    static bool needDefensiveRetreat( const rcsc::WorldModel & wm );

    // ! Defensive retreat modifier: downgrade attacking roles when center is exposed
    // 中文：! 防守回收修正: 中路暴露时降级进攻角色
    static void applyDefensiveRetreat( int self_unum,
                                        TacticalRole & role );

    // --- Man-marking assignment ---
    // 中文：─── 盯人分配 ───

    // ! Compute man-marking assignments for all defenders (update every 5 cycles)
    // 中文：! 计算所有后卫的盯人分配（每 5 周期更新一次）
    void computeMarkingAssignments( const rcsc::WorldModel & wm );

    // ! find best man-marking target for the given defender
    // 中文：! 为指定后卫找最佳盯防目标
    static int findMarkTarget( const rcsc::WorldModel & wm,
                               int defender_unum,
                               const int * already_assigned );

    // --- Helper functions ---
    // 中文：─── 辅助函数 ───

    // ! whether defender (CB=2,3 / SB=4,5 / DM=6)
    // 中文：! 是否为后卫 (CB=2,3 / SB=4,5 / DM=6)
    static bool isDefender( int unum );

    // ! whether forward (CF=11 / SF=9,10)
    // 中文：! 是否为前锋 (CF=11 / SF=9,10)
    static bool isForward( int unum );

    // ! whether wing player (SB=4,5 / SF=9,10 / SH=7,8)
    // 中文：! 是否为边路球员 (SB=4,5 / SF=9,10 / SH=7,8)
    static bool isWingPlayer( int unum );

    // ! check whether the ball is free (no players around)
    // 中文：! 判断球是否处于"空球"状态（周围无球员，自由球）
    // ! condition: no kickable teammate/opponent, and nearest player to ball > kickableArea * 2
    // 中文：! 条件: 无 kickable 队友/对手, 且最近球员距球 > kickableArea * 2
    static bool isBallFree( const rcsc::WorldModel & wm );

    // ! find nearest field teammate to ball (excluding GK and optional exclude_unum)
    // 中文：! 找离球最近的外场队友（排除门将和可选的 exclude_unum）
    static int findClosestTeammateToBall( const rcsc::WorldModel & wm,
                                          int exclude_unum = 0 );

    // ! find nearest field player to ball (our team + opponents, excluding GK); positive = our unum, negative = opponent unum
    // 中文：! 找离球最近的外场球员（本队+对手，排除门将），返回正=我方unum, 负=对手unum
    static int findClosestFieldPlayerToBall( const rcsc::WorldModel & wm );

    // ! check whether self_unum is the second nearest defender
    // 中文：! 判断 self_unum 是否为第二近的防守者
    static bool isSecondClosestDefender( const rcsc::WorldModel & wm,
                                         int self_unum,
                                         const rcsc::Vector2D & ball_pos );

    // ! Count opponents between the ball and the opponent goal
    // 中文：! 计算在球与对方球门之间的对手数量
    static int countOpponentsBetweenBallAndGoal( const rcsc::WorldModel & wm,
                                                 const rcsc::Vector2D & ball_pos );

    // --- State memory ---
    // 中文：─── 状态记忆 ───

    // ! last tactical role per player (unum-1 indexed)
    // 中文：! 每球员的上一次战术角色 (unum-1 索引)
    TacticalRole M_previous_role[11];

    // ! cycles the current role has persisted (unum-1 indexed)
    // 中文：! 当前角色已持续的周期数 (unum-1 索引)
    int M_role_stability_count[11];

    // ! current aggressiveness factor (0.0~1.0, default 0.5)
    // 中文：! 当前激进度因子 (0.0~1.0, 默认 0.5)
    double M_aggression;

    // ! Man-marking assignment: M_mark_target[defender_unum-1] = opponent number (0 = no target)
    // 中文：! 盯人分配: M_mark_target[defender_unum-1] = 对手号码 (0=无目标)
    int M_mark_target[11];

    // ! Man-marking assignment time: M_mark_cycle[defender_unum-1] = last assigned cycle
    // 中文：! 盯人分配时间: M_mark_cycle[defender_unum-1] = 上次分配的周期
    long M_mark_cycle[11];
};

#endif
