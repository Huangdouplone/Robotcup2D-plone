// -*-c++-*-

/*!
  \file formation_coverage.cpp
  \brief 阵型覆盖智能分析实现
*/

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "formation_coverage.h"

#include "strategy.h"
#include "tactical_context.h"
#include "voronoi_positioning.h"
#include "fm_params.h"

#include <rcsc/player/world_model.h>
#include <rcsc/common/server_param.h>
#include <rcsc/geom/vector_2d.h>
#include <rcsc/common/logger.h>

#include <cmath>
#include <algorithm>

using namespace rcsc;

/*-------------------------------------------------------------------*/
/*!
  \brief 位置分组（与 tactical_context.cpp 中的 formationAdjacency 一致）
  用于评估补位时"相邻位置优先"的协同偏好。
*/
namespace {
double formationAdjacency( int unum_a, int unum_b )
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
  \brief 自身防区空缺检测

  判断"阵型是否未能覆盖到我该守的区域"：
  - 自己当前位置偏离阵型基点 > GAP 阈值，且
  - 周围 COVER_RADIUS 内没有任何队友在点位附近补位
  → 说明我的防区空了，需要果断回位整型。
*/
bool
FormationCoverage::ownZoneUncovered( const WorldModel & wm,
                                     int self_unum,
                                     const Vector2D & home )
{
    static const double GAP_THRESHOLD = 8.0;
    // beyond this distance from home position = out of position
    // 中文：离点位超过此距离算"离位"
    static const double COVER_RADIUS  = 10.0;
    // Teammates within this radius count as covered.
    // 中文：队友在此半径内视为已补位

    const Vector2D self_pos = wm.self().pos();

    // self already at home point -> zone already covered
    // 中文：自己其实就站在点位上 → 防区已被自己覆盖
    if ( self_pos.dist( home ) < GAP_THRESHOLD ) return false;

    // Teammate covering near the point -> zone already covered
    // 中文：有队友在点位附近补位 → 防区已被覆盖
    for ( auto & mate : wm.teammates() )
    {
        if ( mate.unum() != self_unum
             && mate.pos().dist( home ) < COVER_RADIUS )
            return false;
    }

    // self out of position & nobody covers -> formation doesn't cover my zone, need self-realign
    // 中文：自己离位且无人补位 → 阵型未能覆盖我的区域，需要自我整型
    return true;
}

/*-------------------------------------------------------------------*/
/*!
  \brief 协调补位偏移（去中心化唯一认领者机制）

  遍历所有空缺槽位，对每个空缺：
  - 仅当自己是"当前离该空缺阵型位最近的外场球员"时才认领它。
    由于所有球员基于同一份本地 wm 做相同距离计算，
    每个空缺必然只有唯一一名认领者 → 不会发生多人扎堆同一空当。
  - 选取评分最高的空缺进行填补，偏移量有界。
  - 引入 FM 决断系数：越聪明的球员补位越果断（偏移更大）。
*/
Vector2D
FormationCoverage::coordinatedGapFill( const WorldModel & wm,
                                       int self_unum )
{
    static const double MAX_FILL_RANGE  = 22.0;
    // Beyond this distance, no gap fill considered
    // 中文：超过此距离不考虑补位
    static const double MAX_FILL_OFFSET = 7.0;
    // Single-step fill upper limit
    // 中文：单步填补上限

    // Only HOLD/SUPPORT/COVER roles fill gaps (consistent with computeGapFillOffset)
    // 中文：仅 HOLD / SUPPORT / COVER 角色参与补位（与 computeGapFillOffset 一致）
    const TacticalRole self_role = Strategy::i().getTacticalRole( self_unum, wm );
    if ( self_role != TACTICAL_HOLD_POSITION
         && self_role != TACTICAL_SUPPORT
         && self_role != TACTICAL_COVER )
        return Vector2D( 0.0, 0.0 );

    const Vector2D self_pos = wm.self().pos();

    int best_slot = 0;
    double best_score = -1.0;
    Vector2D best_offset( 0.0, 0.0 );

    for ( int s = 1; s <= 11; ++s )
    {
        if ( s == self_unum ) continue;

        if ( ! TacticalContext::isSlotVacant( wm, s ) ) continue;

        const Vector2D slot_pos = Strategy::i().getPosition( s );

        // --- Decentralized "unique claimer" decision ---
        // 中文：─── 去中心化"唯一认领者"判定 ───
        // Find player currently nearest to slot_pos (excluding slot owner s)
        // 中文：找到当前离 slot_pos 最近的球员（排除槽位主人 s 自己）。
        // if not self, drop claim to avoid clumping with teammates.
        // 中文：若不是自己，则放弃认领，避免与队友撞位扎堆。
        double nearest = self_pos.dist( slot_pos );
        bool self_is_claimant = true;
        for ( auto & mate : wm.teammates() )
        {
            if ( mate.unum() == s ) continue;
            const double d = mate.pos().dist( slot_pos );
            if ( d < nearest ) { nearest = d; self_is_claimant = false; break; }
        }
        if ( ! self_is_claimant ) continue;
        if ( nearest > MAX_FILL_RANGE ) continue;

        // Compute bounded fill offset
        // 中文：计算有界填补偏移
        Vector2D to_slot = slot_pos - self_pos;
        const double mag = to_slot.r();
        if ( mag > 1e-3 )
        {
            if ( mag > MAX_FILL_OFFSET ) to_slot *= MAX_FILL_OFFSET / mag;
        }
        else
        {
            to_slot = Vector2D( 0.0, 0.0 );
        }

        // Score: adjacency preference + FM decisiveness factor (smarter = more decisive) + closer first
        // 中文：评分：邻接度偏好 + FM 决断系数(越聪明越果断) + 距离近者优先
        const double adj = formationAdjacency( self_unum, s );
        double score = ( 0.6 + 0.4 * adj )
                       * fm::decisionFactor( static_cast<int>(
                             fm::posCategory( self_unum ) ) )
                       * ( 1.0 / ( nearest + 1.0 ) );

        if ( score > best_score )
        {
            best_score  = score;
            best_slot   = s;
            best_offset = to_slot;
        }
    }

    if ( best_slot != 0 )
    {
        dlog.addText( Logger::TEAM,
                      "FormationCoverage unum=%d claim slot %d offset=(%.1f,%.1f)",
                      self_unum, best_slot, best_offset.x, best_offset.y );
    }

    return best_offset;
}

/*-------------------------------------------------------------------*/
/*!
  \brief 统一决策入口
*/
Vector2D
FormationCoverage::decidePosition( const WorldModel & wm,
                                   int self_unum )
{
    const Vector2D home = Strategy::i().getPosition( self_unum );

    // GK (No.1) stays at formation base; excluded from cover analysis / coordination / Voronoi reshape.
    // 中文：门将（1 号）始终守在阵型基点，不参与覆盖分析 / 协调补位 / Voronoi 重排。
    // satisfies 'GK never leaves field' constraint; also keeps gap logic from pulling it off goal
    // 中文：符合"门将绝不离开场地"的架构约束，也避免其被空位逻辑带离球门。
    if ( self_unum == 1 ) return home;

    const TacticalRole role = Strategy::i().getTacticalRole( self_unum, wm );

    // Player with explicit tactical task: do not intervene, let its role logic handle it
    // 中文：明确带有主动战术任务的球员：不干预，交由其 role 自身逻辑
    if ( role == TACTICAL_BALL_CHASER
         || role == TACTICAL_PRESSER
         || role == TACTICAL_FINISH
         || role == TACTICAL_MARK )
        return home;

    Vector2D target = home;

    // 1) own-zone gap detection: formation doesn't cover my zone -> snap back into shape
    // 中文：─── 1) 自身防区空缺检测：阵型未覆盖到我该守的区域 → 果断回位整型
    // This is the core of "when self-reposition is needed" and the basis for resisting ball dragging.
    // 中文：这是"明确何时需要自我整型"的核心，也是抗球位拖动的根本。
    const bool own_uncovered = ownZoneUncovered( wm, self_unum, home );

    if ( own_uncovered )
    {
        // Prioritize recovering to own zone, not chasing the ball
        // 中文：优先回防自身区域，不被球牵着走
        target = home;
    }
    else
    {
        // 2) coordinated cover: only fill another gap once own zone is covered
        // 中文：─── 2) 协调补位：仅当自身区域已被覆盖，才去填补他处空缺
        // and use the "unique claimer" mechanism to avoid multiple players crowding the same gap
        // 中文：且通过"唯一认领者"机制避免多人扎堆同一空当
        target = home + coordinatedGapFill( wm, self_unum );
    }

    // 3) Voronoi spacing optimization: final spot must stay within own spatial cell,
    // 中文：─── 3) Voronoi 间距优化：最终落点必须在自己的空间单元内，
    // Avoid overlapping teammates -> keep formation spacing, no clustering.
    // 中文：防止与队友重叠 → 阵型有配合、不扎堆、不被带跑
    const Vector2D spaced = VoronoiPositioning::computeOptimalPosition(
        wm, self_unum, target );

    dlog.addText( Logger::TEAM,
                  "FormationCoverage unum=%d home=(%.1f,%.1f) "
                  "target=(%.1f,%.1f) spaced=(%.1f,%.1f) ownGap=%d",
                  self_unum, home.x, home.y,
                  target.x, target.y,
                  spaced.x, spaced.y,
                  own_uncovered ? 1 : 0 );

    return spaced;
}
