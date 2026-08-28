// -*-c++-*-

/*!
  \file fm_intercept.h
  \brief intercept-value evaluation wrapper — upgrades rcsc integer intercept cycle to continuous utility
  中文：拦截价值评估封装 — 将 rcsc 整数拦截周期升级为连续效用值

  核心思想（借鉴 WrightEagle InterceptModel）：
  把"谁先到球"从简单 int 比较升级为带体力代价、成功概率、到达位置的
  连续量，供行为竞争 / 传球安全 / 逼抢决策共同消费。

  API 来源（已核实 intercept_table.h）：
  - selfReachCycle()   :396  → int
  - selfCache()        :504  → vector<InterceptInfo>&
  - opponentReachCycle():441 → int
  InterceptInfo 字段：
  - reachCycle() = turnCycle()+dashCycle()  :186
  - selfPos()    :216  (到达位置)
  - ballDist()   :226  (到球距离，普通距离非平方——2026-08-16 已核实修正)
  - stamina()    :236  (拦截后剩余体力)
  - dashPower()  :196  (冲刺功率, 非体力代价)

  注意：posCount() 在 PlayerObject 上，不在 InterceptInfo 上。

  符合 HELIOS 框架约束：仅使用 WorldModel 可观测数据。
*/

#ifndef FM_INTERCEPT_H
#define FM_INTERCEPT_H

#include <rcsc/geom/vector_2d.h>

namespace rcsc {
class WorldModel;
}

namespace fm {

/*-------------------------------------------------------------------*/
/*!
  \struct InterceptValue
  \brief continuous multi-dimensional representation of intercept value
  中文：拦截价值的连续量表示

  将 rcsc 的整数拦截周期扩展为多维效用，供决策层消费。
*/
struct InterceptValue {
    int    reach_cycle;    //!< 到达周期 (turnCycle + dashCycle)
    rcsc::Vector2D arrival_pos; //!< 拦截到达位置
    double stamina_cost;   //!< 归一化体力代价 [0,1]，0=无消耗，1=耗尽
    double success_prob;   //!< 成功概率 [0,1]，基于观测不确定度
    double ball_dist;      //!< 到达时与球的距离 (m)
    bool   valid;          //!< 数据是否有效

    InterceptValue()
        : reach_cycle( 1000 )
        , arrival_pos( 0.0, 0.0 )
        , stamina_cost( 1.0 )
        , success_prob( 0.0 )
        , ball_dist( 999.0 )
        , valid( false )
      { }
};

/*-------------------------------------------------------------------*/
/*!
  \brief compute self intercept value (precise path, uses selfCache)
  中文：计算本机拦截价值（精确路径，使用 selfCache）

  从 InterceptTable::selfCache() 中选取 reachCycle 最小的有效项，
  提取到达位置、体力代价、成功概率。

  \param wm 世界模型
  \return InterceptValue 结构体（valid=false 表示无有效拦截方案）

  体力代价公式: 1.0 - InterceptInfo.stamina() / SP.staminaMax()
  成功概率公式: 1.0 / (1.0 + wm.self().posCount() * 0.15)
*/
InterceptValue selfInterceptValue( const rcsc::WorldModel & wm );

/*-------------------------------------------------------------------*/
/*!
  \brief estimate fastest opponent cycle to a target point (simplified path)
  中文：估算对手到达目标点的最快周期（简化路径）

  rcsc 不缓存对手结构化 InterceptInfo，仅有 opponentReachCycle() (int)。
  本函数对最近 N 个 posCount≤阈值的对手做简化估算：
    cycles = dist(opp_pos, target) / realSpeedMax

  \param wm 世界模型
  \param target_point 目标点（通常是传球落点或球的预测位置）
  \param max_opponents 最多考虑几个对手（默认 3）
  \param pos_count_threshold 观测不确定度阈值（默认 10，超过则跳过）
  \return 最快对手估算周期 (double)，无有效对手时返回 1000.0

  注意：这是乐观估算（直线/满速），实际对手需转向+加速，
  真实周期通常比估算值大 1-3 周期。用于传球安全判断时建议
  加 1.5 周期安全余量。
*/
double opponentInterceptEstimate( const rcsc::WorldModel & wm,
                                  const rcsc::Vector2D & target_point,
                                  int max_opponents = 3,
                                  int pos_count_threshold = 10 );

/*-------------------------------------------------------------------*/
/*!
  \brief estimate earliest opponent interception cycle of an in-flight ball (S8-a: WE analytic solution)
  中文：估算对手截获“飞行中的球”的最早周期（S8-a：WE 解析解）

  Phase S8-a（2026-08-24，FM_ENABLE_WE_INTERCEPT 宏门控，默认关）：
  与 opponentInterceptEstimate 的区别 —— 那个是“对手到静态落点的
  直线满速估算”；这个把候选传球/直塞的球路（起点+首速）作为运动球，
  用 WrightEagle 解析拦截解求对手沿线最早触球周期。球在飞行中减速，
  解析解能捕捉“对手提前斜插截球路径中段”的威胁，直线法看不到。

  宏关闭时退化为直线法（对球路终点），行为与旧版完全一致。

  \param wm 世界模型
  \param ball_from 球路起点（通常是持球者位置）
  \param ball_to 球路终点（通常是接球点）
  \param first_ball_speed 球路首速（候选的出球速度）
  \param max_opponents 最多考虑几个对手（默认 11）
  \param pos_count_threshold 观测不确定度阈值（默认 10）
  \return 最快对手截球周期（连续值），无有效估算返回 1000.0
*/
double opponentBallInterceptEstimate( const rcsc::WorldModel & wm,
                                      const rcsc::Vector2D & ball_from,
                                      const rcsc::Vector2D & ball_to,
                                      const double first_ball_speed,
                                      int max_opponents = 11,
                                      int pos_count_threshold = 10 );

/*-------------------------------------------------------------------*/
/*!
  \brief fast self intercept cycle (lightweight path, direct int)
  中文：快速本机拦截周期（轻量路径，直接取 int）

  当只需要周期数不需要完整 InterceptValue 时使用，
  避免遍历 selfCache 的开销。

  \param wm 世界模型
  \return selfReachCycle() 的 int 值
*/
int selfReachCycleFast( const rcsc::WorldModel & wm );

} // namespace fm

#endif // FM_INTERCEPT_H
