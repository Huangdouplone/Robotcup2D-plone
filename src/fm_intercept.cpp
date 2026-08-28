// -*-c++-*-

/*!
  \file fm_intercept.cpp
  \brief 拦截价值评估封装 — 实现

  将 rcsc 整数拦截周期升级为带体力代价、成功概率的连续效用值。
  仅使用 WorldModel 可观测数据，符合 HELIOS 框架约束。
*/

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "fm_intercept.h"

#include <rcsc/player/world_model.h>
#include <rcsc/player/intercept_table.h>
#include <rcsc/player/player_object.h>
#include <rcsc/common/server_param.h>
#include <rcsc/common/player_type.h>

#ifdef FM_ENABLE_WE_INTERCEPT
#include "we_intercept.h"
#endif

#include <cmath>
#include <algorithm>

namespace fm {

/*-------------------------------------------------------------------*/
/*!
  二进制验证探针说明（2026-08-24 定稿；strings 方案作废）：
  作废原因——宏分支内的 dlog 字符串包在 #ifdef DEBUG_PRINT 里，正式构建
  未定义 DEBUG_PRINT，字符串根本不入二进制（宏开也只会查到 0，假阴性）；
  且匿名命名空间常量会被 -O2 消除，同样不可用作探针。
  正确手段：检查对象文件的未定义符号（U 条目 = 真实调用点，两个调用点
  都只存在于各自宏分支内；本构建无 LTO，不会被内联消除）：
    nm -C ../.bulidpack/src/chain_action/actgen_through_pass.o \
        | grep -c opponentBallInterceptEstimate   # 宏开 = 1，宏关 = 0
    nm -C ../.bulidpack/src/fm_intercept.o \
        | grep -c discreteInterceptCycle          # 宏开 = 1，宏关 = 0
*/

/*-------------------------------------------------------------------*/
/*!
  本机拦截价值（精确路径）

  遍历 selfCache() 找 reachCycle 最小的有效项，提取：
  - arrival_pos: InterceptInfo.selfPos()
  - stamina_cost: 1.0 - stamina() / staminaMax()
  - success_prob: 1.0 / (1.0 + posCount * 0.15)
  - ball_dist: ballDist()（普通距离，非平方；勿再开方）
*/
InterceptValue selfInterceptValue( const rcsc::WorldModel & wm )
{
    InterceptValue result;

    const rcsc::InterceptTable * table = wm.interceptTable();
    if ( ! table )
    {
        return result; // valid = false
    }

    const std::vector< rcsc::InterceptInfo > & cache = table->selfCache();
    if ( cache.empty() )
    {
        return result;
    }

    // 找 reachCycle 最小的有效项
    const rcsc::InterceptInfo * best = nullptr;
    int best_cycle = 10000;

    for ( const auto & ii : cache )
    {
        if ( ! ii.isValid() )
        {
            continue;
        }
        const int rc = ii.reachCycle();
        if ( rc < best_cycle )
        {
            best_cycle = rc;
            best = &ii;
        }
    }

    if ( ! best )
    {
        return result;
    }

    // 填充结果
    result.valid = true;
    result.reach_cycle = best->reachCycle();
    result.arrival_pos = best->selfPos();

    // Fix: InterceptInfo::ballDist() returns the PLAIN distance (every
    // construction site in self_intercept_v13.cpp passes my_pos.dist(ball)).
    // The header comment claiming "squared" is wrong; the old sqrt()
    // systematically underestimated ball distance (4m -> 2m).
    // 中文：修复：InterceptInfo::ballDist() 返回的是普通距离
    // （self_intercept_v13.cpp 所有构造点都传入 my_pos.dist(ball)）。
    // 头文件注释"距离的平方"是错的；原先开方会系统性低估球距（4m→2m）。
    result.ball_dist = std::max( 0.0, best->ballDist() );

    // 体力代价: 1.0 - 剩余体力/最大体力
    const double stamina_max = rcsc::ServerParam::i().staminaMax();
    const double remaining = best->stamina();
    result.stamina_cost = 1.0 - std::max( 0.0, remaining ) / stamina_max;
    // clamp 到 [0, 1]
    result.stamina_cost = std::max( 0.0, std::min( 1.0, result.stamina_cost ) );

    // 成功概率: 基于自身观测不确定度 posCount
    // posCount 在 PlayerObject (wm.self()) 上，不在 InterceptInfo 上
    const int pos_count = wm.self().posCount();
    result.success_prob = 1.0 / ( 1.0 + pos_count * 0.15 );

    return result;
}

/*-------------------------------------------------------------------*/
/*!
  对手到达目标点的最快周期估算（简化路径）

  rcsc 仅缓存 opponentReachCycle() (int)，无对手结构化 InterceptInfo。
  对最近 N 个 posCount≤阈值的对手做简化估算：
    cycles = dist(opp_pos, target) / realSpeedMax

  这是乐观估算（直线满速），实际需转向+加速，真实值通常大 1-3 周期。
*/
double opponentInterceptEstimate( const rcsc::WorldModel & wm,
                                  const rcsc::Vector2D & target_point,
                                  int max_opponents,
                                  int pos_count_threshold )
{
    double best_cycles = 1000.0;
    int considered = 0;

    // opponentsFromSelf() 已按距自身距离排序
    const rcsc::PlayerPtrCont & opps = wm.opponentsFromSelf();

    for ( const auto & opp : opps )
    {
        if ( ! opp )
        {
            continue;
        }

        // 跳过观测不确定度过高的对手（信息太旧，估算无意义）
        if ( opp->posCount() > pos_count_threshold )
        {
            continue;
        }

        // 跳过守门员（unum == 1 的对手通常是 GK，活动范围受限）
        // 注意：对手 unum 不一定能准确获取，但 posCount 低时通常可信
        // 这里不做 GK 过滤，因为对手 unum 可能未知

        const rcsc::Vector2D & opp_pos = opp->pos();
        const double dist = opp_pos.dist( target_point );

        // 获取对手最大速度
        const rcsc::PlayerType * ptype = opp->playerTypePtr();
        if ( ! ptype )
        {
            continue;
        }
        const double max_speed = ptype->realSpeedMax();
        if ( max_speed < 0.01 )
        {
            continue;
        }

        // 简化估算: 直线距离 / 最大速度
        // 加 1.0 周期作为转向+加速的基本补偿
        const double cycles = dist / max_speed + 1.0;

        if ( cycles < best_cycles )
        {
            best_cycles = cycles;
        }

        ++considered;
        if ( considered >= max_opponents )
        {
            break;
        }
    }

    return best_cycles;
}

/*-------------------------------------------------------------------*/
/*!
  对手截获飞行球的最早周期（S8-a）。

  宏开：对每个可信对手调 we::discreteInterceptCycle（WE 资产整数周期
  精确版；模型假设为匀速直线机动 + cycle_delay=0 + 可控半径
  kickableArea+0.15），取最早截球周期。解析失败时回落直线法。
  宏关：直线满速到 ball_to（与 opponentInterceptEstimate 同式）。
*/
double opponentBallInterceptEstimate( const rcsc::WorldModel & wm,
                                      const rcsc::Vector2D & ball_from,
                                      const rcsc::Vector2D & ball_to,
                                      const double first_ball_speed,
                                      int max_opponents,
                                      int pos_count_threshold )
{
    double best_cycles = 1000.0;
    int considered = 0;

    if ( first_ball_speed < 0.01
         || ! ball_from.isValid() || ! ball_to.isValid() )
    {
        return 1000.0;
    }

#ifdef FM_ENABLE_WE_INTERCEPT
    const double decay = rcsc::ServerParam::i().ballDecay();
    const rcsc::Vector2D ball_vel
        = rcsc::Vector2D::polar2vector( first_ball_speed,
                                        ( ball_to - ball_from ).th() );
    int we_solved = 0;

    for ( const auto & opp : wm.opponentsFromSelf() )
    {
        if ( ! opp || opp->posCount() > pos_count_threshold )
        {
            continue;
        }

        const rcsc::PlayerType * ptype = opp->playerTypePtr();
        if ( ! ptype )
        {
            continue;
        }

        // 整数周期精确版（服务器离散语义；见 we_intercept.cpp 注释）
        const int n = we::discreteInterceptCycle( ball_from,
                                                  ball_vel,
                                                  opp->pos(),
                                                  ptype->realSpeedMax(),
                                                  ptype->kickableArea() + 0.15,
                                                  0.0,
                                                  decay,
                                                  150 );
        if ( n >= 0 )
        {
            best_cycles = std::min( best_cycles, static_cast< double >( n ) );
            ++we_solved;
        }

        if ( ++considered >= max_opponents )
        {
            break;
        }
    }

    if ( we_solved > 0 )
    {
        return best_cycles;
    }
    // 全部解析失败（理论上仅参数退化时发生）——回落直线法
#endif

    const rcsc::PlayerPtrCont & opps = wm.opponentsFromSelf();
    considered = 0;
    for ( const auto & opp : opps )
    {
        if ( ! opp || opp->posCount() > pos_count_threshold )
        {
            continue;
        }

        const rcsc::PlayerType * ptype = opp->playerTypePtr();
        if ( ! ptype )
        {
            continue;
        }
        const double max_speed = ptype->realSpeedMax();
        if ( max_speed < 0.01 )
        {
            continue;
        }

        const double cycles = opp->pos().dist( ball_to ) / max_speed + 1.0;
        if ( cycles < best_cycles )
        {
            best_cycles = cycles;
        }

        if ( ++considered >= max_opponents )
        {
            break;
        }
    }

    return best_cycles;
}

/*-------------------------------------------------------------------*/
/*!
  快速本机拦截周期（轻量路径）
*/
int selfReachCycleFast( const rcsc::WorldModel & wm )
{
    const rcsc::InterceptTable * table = wm.interceptTable();
    if ( ! table )
    {
        return 1000;
    }
    return table->selfReachCycle();
}

} // namespace fm
