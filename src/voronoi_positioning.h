// -*-c++-*-

/*!
  \file voronoi_positioning.h
  \brief 基于 Voronoi 的空间定位优化

  在球员的 Voronoi 单元内，用梯度搜索找到最优站位：
  - 远离对手（避免压迫）
  - 靠近阵型基点（维持结构）
  - 传球通道畅通
  - 远离队友（避免扎堆）

  仅对 TACTICAL_HOLD_POSITION 角色启用（默认站位状态）。
  有明确战术任务的球员（CHASE/PRESS/RUNNER 等）遵循战术覆盖逻辑。
*/

/////////////////////////////////////////////////////////////////////

#ifndef VORONOI_POSITIONING_H
#define VORONOI_POSITIONING_H

namespace rcsc {
class WorldModel;
class Vector2D;
}

class VoronoiPositioning {
public:

    /*!
      \brief 在球员的 Voronoi 单元内搜索最优站位

      \param wm 世界模型
      \param self_unum 球员号码
      \param formation_target 阵型基点（来自 Strategy::getPosition）
      \return 优化后的目标位置

      算法: 3 级步长（5m, 3m, 1.5m）× 8 方向的梯度搜索。
      每级在上一级最优点周围搜索，逐步精化。
    */
    static rcsc::Vector2D computeOptimalPosition(
        const rcsc::WorldModel & wm,
        int self_unum,
        const rcsc::Vector2D & formation_target );

private:

    /*!
      \brief 评估候选位置的得分
    */
    static double evaluatePosition(
        const rcsc::Vector2D & candidate,
        const rcsc::WorldModel & wm,
        int self_unum,
        const rcsc::Vector2D & formation_target );

    /*!
      \brief 检查位置是否在球员的 Voronoi 单元内

      一个点在 self 的 Voronoi 单元内，当且仅当
      它离 self 比离其他队友更近（允许 1m 缓冲）。
    */
    static bool isInVoronoiCell(
        const rcsc::Vector2D & point,
        const rcsc::Vector2D & self_pos,
        const rcsc::WorldModel & wm );

    // disallow instantiation
    // 中文：禁止实例化
    VoronoiPositioning();
};

#endif
