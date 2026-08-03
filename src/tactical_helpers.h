// -*-c++-*-

/*!
  \file tactical_helpers.h
  \brief 防守战术辅助函数集 — 基于 WorldModel 的局部感知

  所有函数仅使用 WorldModel 可观测数据（本地视觉 + 通信记忆），
  不引入任何全知视角。符合 HELIOS 框架约束。

  9 个辅助函数:
    1. getDefensiveLineX()      — 统一防线 X 坐标
    2. getDefensiveShiftY()     — 防线横向平移量
    3. getWeakSideTuckOffset()  — 弱侧内收偏移
    4. getDefensiveSpacing()    — 后卫间距评估
    5. countOpponentsInZone()   — 区域对手计数
    6. countTeammatesInZone()   — 区域队友计数
    7. isDefensiveOverload()    — 区域过载检测
    8. getCounterAttackTarget() — 反击目标位置
    9. getCounterPressUrgency() — 反抢紧迫度
*/

#ifndef TACTICAL_HELPERS_H
#define TACTICAL_HELPERS_H

#include <rcsc/geom/vector_2d.h>

namespace rcsc {
class WorldModel;
}

namespace tactical {

/*-------------------------------------------------------------------*/
/*!
  \brief 计算统一防线 X 坐标

  所有后卫 (CB/SB) 和 DM 使用同一公式，确保防线水平对齐。
  基于球位动态调整，含越位陷阱和深度防守模式。

  \param wm 世界模型
  \param ball_x 球 X 坐标
  \return 防线 X 坐标 (已 clamp 到合法范围)

  公式: 85% 阵型锚点 + 15% 球位偏移
  越位陷阱: 球在前场(+20x)时防线前推 5m
  深度防守: 球在后方(-20x)时防线收缩
*/
double getDefensiveLineX( const rcsc::WorldModel & wm,
                          double ball_x );

/*-------------------------------------------------------------------*/
/*!
  \brief 计算防线横向平移量

  防线整体向球所在侧平移，压缩有球侧空间。
  平移量受球 Y 位置影响，clamp 到 [-8, 8]。

  \param wm 世界模型
  \return Y 方向平移量 (正值 = 向右侧平移)
*/
double getDefensiveShiftY( const rcsc::WorldModel & wm );

/*-------------------------------------------------------------------*/
/*!
  \brief 弱侧内收偏移

  远离球的后卫应向中路收缩，防止对手利用弱侧空当。
  收缩量与球到该侧的距离成正比。

  \param wm 世界模型
  \param self_unum 球员号码 (2-5 后卫)
  \param home_y 球员阵型 Y 坐标
  \return Y 方向内收偏移量 (朝向球侧为正)
*/
double getWeakSideTuckOffset( const rcsc::WorldModel & wm,
                              int self_unum,
                              double home_y );

/*-------------------------------------------------------------------*/
/*!
  \brief 评估后卫间距

  计算指定后卫与最近后卫队友的间距。
  用于判断防线是否出现过大空隙。

  \param wm 世界模型
  \param self_unum 球员号码
  \return 到最近后卫队友的距离 (无队友时返回 999.0)
*/
double getDefensiveSpacing( const rcsc::WorldModel & wm,
                            int self_unum );

/*-------------------------------------------------------------------*/
/*!
  \brief 统计指定区域内的对手数量

  \param wm 世界模型
  \param center 区域中心
  \param radius 区域半径
  \return 区域内的可见对手数量
*/
int countOpponentsInZone( const rcsc::WorldModel & wm,
                          const rcsc::Vector2D & center,
                          double radius );

/*-------------------------------------------------------------------*/
/*!
  \brief 统计指定区域内的队友数量

  \param wm 世界模型
  \param center 区域中心
  \param radius 区域半径
  \return 区域内的可见队友数量 (含自己)
*/
int countTeammatesInZone( const rcsc::WorldModel & wm,
                          const rcsc::Vector2D & center,
                          double radius );

/*-------------------------------------------------------------------*/
/*!
  \brief 检测区域是否过载

  区域内对手比队友多 2 人以上视为过载。
  用于决定是否避免向该区域传球或需要补位。

  \param wm 世界模型
  \param center 区域中心
  \param radius 区域半径
  \return true 如果对手比队友多 >= 2
*/
bool isDefensiveOverload( const rcsc::WorldModel & wm,
                          const rcsc::Vector2D & center,
                          double radius );

/*-------------------------------------------------------------------*/
/*!
  \brief 计算反击目标位置

  断球后寻找最佳反击跑位方向。
  基于可见的前场空当和对手防线缺口。

  \param wm 世界模型
  \param ball_pos 断球位置
  \return 反击跑位目标点 (对方球门方向)
*/
rcsc::Vector2D getCounterAttackTarget( const rcsc::WorldModel & wm,
                                       const rcsc::Vector2D & ball_pos );

/*-------------------------------------------------------------------*/
/*!
  \brief 评估反抢紧迫度

  丢球后判断是否需要立即反抢。
  基于球附近对手数量、距球距离、比赛局势。

  \param wm 世界模型
  \param self_unum 球员号码
  \return 反抢紧迫度 (0.0=不需要, 1.0=全力反抢)
*/
double getCounterPressUrgency( const rcsc::WorldModel & wm,
                               int self_unum );

/*-------------------------------------------------------------------*/
/*!
  \brief v14 D2: 获取封堵射门线路的目标位置
  \param wm 世界模型
  \param self_unum 本球员号码（用于唯一性约束：仅最近防守者执行）
  \return 封堵目标位置（ball→我门连线上，距球 3m 朝球门方向）。
          若无射门威胁或本球员不是最近防守者，返回 Vector2D::INVALIDATED
*/
rcsc::Vector2D getShotBlockTarget( const rcsc::WorldModel & wm,
                                   int self_unum );

/*-------------------------------------------------------------------*/
/*!
  \brief 阵型完整度指标（提炼自 formation_coordinator 的 formationIntegrity）

  纯本地计算：对本球员可见的队友（含自己）逐一求
  "实际位置 − 阵型基准位" 的偏差距离，取均值后
  integrity = clamp( 1 − avg_dev / 20m, 0, 1 )。

  语义：20m 平均偏差 = 完整度 0，0m = 完整度 1。
  用于 debug / 自适应信号（阵型崩坏检测），不依赖任何通信。

  \param wm 世界模型
  \return 阵型完整度 [0,1]，无可信队友时返回 1.0
*/
double getFormationIntegrity( const rcsc::WorldModel & wm );

}
// namespace tactical
// 中文：tactical 命名空间

#endif
