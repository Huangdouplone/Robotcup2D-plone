// -*-c++-*-

/*!
  \file formation_coverage.h
  \brief 阵型覆盖智能分析 —— 去中心化的"何时整型 / 如何配合"决策

  本模块把之前分散在 7 个 role（含已删除的 Bhv_BasicMove）中的"站位移微调"
  收敛为一个统一、可共享的智能分析，解决比赛中出现的
  "没有阵型策略的混杂式 / 群体扎堆被对方带跑" 问题。

  核心三件事：
  1. 自身防区空缺检测（明确何时需要自我整型）
     当自己的阵型点位无人（自己被球带跑离位、且无人补位）时，
     果断回位 —— 这是抗"被球带跑"的根本。
  2. 协调补位（自决定阵型必须有配合）
     仅当自身防区已被覆盖，才去填补他处空缺；
     且通过"唯一认领者"机制保证每个空缺只有一名球员去补，
     杜绝多人扎堆同一空当。
  3. Voronoi 间距优化（落点有配合、不重叠）
     最终目标点必须落在自己的空间单元内，天然保持队形间距。

  完全基于本地 WorldModel，不引入任何全知数据（HELIOS 架构合规）。
*/

#ifndef FORMATION_COVERAGE_H
#define FORMATION_COVERAGE_H

namespace rcsc {
class WorldModel;
class Vector2D;
}

class FormationCoverage {
public:

    /*!
      \brief 计算某球员的智能目标站位

      \param wm      本地世界模型
      \param self_unum 自身号码 (1-11)
      \return 经过"覆盖分析 + 协调 + 间距"后的目标坐标

      调用方（各 role）拿到坐标后照常 Body_GoToPoint 即可。
      明确带有主动战术任务（追球 / 逼抢 / 终结 / 盯人）的球员，
      本函数不干预，直接返回阵型基点，交由各自 role 逻辑驱动。
    */
    static rcsc::Vector2D decidePosition( const rcsc::WorldModel & wm,
                                          int self_unum );

private:

    /*!
      \brief 自身防区是否空缺（阵型未能覆盖到我该守的区域）
    */
    static bool ownZoneUncovered( const rcsc::WorldModel & wm,
                                  int self_unum,
                                  const rcsc::Vector2D & home );

    /*!
      \brief 协调补位偏移：仅当自身是唯一认领者时返回非零偏移
    */
    static rcsc::Vector2D coordinatedGapFill( const rcsc::WorldModel & wm,
                                             int self_unum );

    // disallow instantiation
    // 中文：禁止实例化
    FormationCoverage();
};

#endif // FORMATION_COVERAGE_H
