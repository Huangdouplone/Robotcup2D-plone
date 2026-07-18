// -*-c++-*-

/*!
  \file voronoi_positioning.cpp
  \brief 基于 Voronoi 的空间定位优化实现
*/

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "voronoi_positioning.h"

#include <rcsc/player/world_model.h>
#include <rcsc/common/server_param.h>
#include <rcsc/geom/vector_2d.h>

#include <cmath>
#include <algorithm>

using namespace rcsc;

/*-------------------------------------------------------------------*/
/*!
  \brief 在 Voronoi 单元内搜索最优站位

  3 级步长（5m → 3m → 1.5m），每级 8 方向，
  逐步精化至最佳位置。
*/
Vector2D
VoronoiPositioning::computeOptimalPosition(
    const WorldModel & wm,
    int self_unum,
    const Vector2D & formation_target )
{
    const Vector2D self_pos = wm.self().pos();

    Vector2D best = formation_target;
    double best_score = evaluatePosition( best, wm, self_unum,
                                          formation_target );

    // 3-level step: coarse search -> fine search
    // 中文：3 级步长: 粗搜索 → 细搜索
    const double step_sizes[] = { 5.0, 3.0, 1.5 };

    for ( int s = 0; s < 3; ++s )
    {
        const double step = step_sizes[s];

        for ( int dir = 0; dir < 8; ++dir )
        {
            const double angle = dir * 45.0 * M_PI / 180.0;
            Vector2D candidate( best.x + step * std::cos( angle ),
                                best.y + step * std::sin( angle ) );

            // Field boundary limit
            // 中文：场地边界限制
            candidate.x = std::max( -51.5, std::min( 51.5, candidate.x ) );
            candidate.y = std::max( -33.5, std::min( 33.5, candidate.y ) );

            // Voronoi constraint: candidate point must lie within self's Voronoi cell
            // 中文：Voronoi 约束: 候选点必须在 self 的 Voronoi 单元内
            if ( ! isInVoronoiCell( candidate, self_pos, wm ) )
            {
                continue;
            }

            const double score = evaluatePosition( candidate, wm, self_unum,
                                                    formation_target );
            if ( score > best_score )
            {
                best_score = score;
                best = candidate;
            }
        }
    }

    return best;
}

/*-------------------------------------------------------------------*/
/*!
  \brief 评估候选位置的综合得分

  评分项:
  1. 阵型结构保持（离基点越近越好，权重 1.0）
  2. 远离对手（避免压迫，权重 2.0，上限 15m）
  3. 传球通道质量（有干净前传通道 +5.0）
  4. 远离队友（< 5m 惩罚，权重 3.0，避免扎堆）
*/
double
VoronoiPositioning::evaluatePosition(
    const Vector2D & candidate,
    const WorldModel & wm,
    int self_unum,
    const Vector2D & formation_target )
{
    double score = 0.0;

    // 1. maintain formation structure
    // 中文：1. 阵型结构保持
    score -= candidate.dist( formation_target ) * 1.0;

    // 2. stay away from opponents (avoid pressure)
    // 中文：2. 远离对手（避免压迫）
    {
        double min_opp_dist = 1000.0;
        for ( auto it = wm.opponents().begin();
              it != wm.opponents().end();
              ++it )
        {
            const double d = candidate.dist( it->pos() );
            if ( d < min_opp_dist )
            {
                min_opp_dist = d;
            }
        }
        score += std::min( min_opp_dist, 15.0 ) * 2.0;
    }

    // 3. pass lane quality
    // 中文：3. 传球通道质量
    if ( wm.existKickableTeammate()
         && ! wm.teammatesFromBall().empty() )
    {
        const Vector2D holder_pos = wm.teammatesFromBall().front()->pos();
        const Vector2D to_candidate = candidate - holder_pos;
        const double pass_dist = to_candidate.r();

        if ( pass_dist > 3.0 && pass_dist < 35.0 )
        {
            const Vector2D lane_dir = to_candidate / pass_dist;
            bool lane_clear = true;

            for ( auto it = wm.opponents().begin();
                  it != wm.opponents().end();
                  ++it )
            {
                const Vector2D to_opp = it->pos() - holder_pos;
                const double proj = to_opp.x * lane_dir.x
                                    + to_opp.y * lane_dir.y;

                if ( proj > 0.0 && proj < pass_dist )
                {
                    const Vector2D closest_on_lane = holder_pos
                                                     + lane_dir * proj;
                    if ( closest_on_lane.dist( it->pos() ) < 3.0 )
                    {
                        lane_clear = false;
                        break;
                    }
                }
            }

            if ( lane_clear )
            {
                score += 5.0;
            }
        }
    }

    // 4. stay away from teammates (avoid crowding)
    // 中文：4. 远离队友（避免扎堆）
    for ( auto it = wm.teammates().begin();
          it != wm.teammates().end();
          ++it )
    {
        if ( it->unum() == self_unum || it->unum() == 1 ) continue;

        const double d = candidate.dist( it->pos() );
        if ( d < 5.0 )
        {
            score -= ( 5.0 - d ) * 3.0;
        }
    }

    return score;
}

/*-------------------------------------------------------------------*/
/*!
  \brief 检查候选点是否在 self 的 Voronoi 单元内

  一个点在 self 的 Voronoi 单元内，当且仅当
  它离 self 比离其他队友更近（允许 1m 缓冲）。
*/
bool
VoronoiPositioning::isInVoronoiCell(
    const Vector2D & point,
    const Vector2D & self_pos,
    const WorldModel & wm )
{
    const double self_dist = point.dist( self_pos );

    for ( auto it = wm.teammates().begin();
          it != wm.teammates().end();
          ++it )
    {
        if ( it->unum() == 1 ) continue;
        // Skip goalkeeper
        // 中文：跳过门将

        if ( point.dist( it->pos() ) < self_dist - 1.0 )
        {
            return false;
            // Closer to another teammate -> not in self's cell
            // 中文：更靠近其他队友 → 不在 self 的单元内
        }
    }

    return true;
}
