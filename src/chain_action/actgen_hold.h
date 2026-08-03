// -*-c++-*-

/*!
  \file actgen_hold.h
  \brief Hold（护球）动作生成器头文件 — v15 Phase 2.1
*/

/*
 * 本文件作用：定义 ActGen_Hold，为动作链生成"护球/控球等待"候选。
 * 所属子系统：chain_action 动作链决策系统（候选动作生成器层）。
 * 设计来源：v15 计划 Phase 2.1（借鉴 HELIOS/CYRUS 的 Hold 平等候选思想）。
 *
 * 解决的问题：此前动作链只有 射门/传球/盘带 三类候选，持球者在没有
 * 安全出球线路时只能"强行出球"，导致大量被断（16-20 次/场）。
 * Hold 作为第四类平等候选，让"控球等待队友跑位"也能参与链评分竞争。
 *
 * 生成候选（仅链第一步、仅本机持球时）：
 *   候选 1：原地护球 1 周期（稳住球权，观察局势）
 *   候选 2：原地护球 3 周期（等待队友跑位拉开接应点）
 *   候选 3：回拉护球 2m（沿远离最近对手方向拉开距离）
 *
 * 执行侧无需改动：Bhv_ChainAction 已有 CooperativeAction::Hold 分支
 * （走 Body_HoldBall()，并带定位球取消 / 门前沿卫清球保护）。
 * 注意：回拉候选的目标点只影响 PredictState 评分，实际执行为原地护球，
 * 详见 actgen_hold.cpp 头注释第 6 点的语义缺口说明。
 *
 * 关键设计点：所有判断基于本地 WorldModel 与 PredictState（去中心化，
 * 严禁使用 Ball::i()/WorldModel::i() 等全知单例）。
 */

/////////////////////////////////////////////////////////////////////

#ifndef ACTGEN_HOLD_H
#define ACTGEN_HOLD_H

#include "action_generator.h"

// ! Hold action generator: generate ball-holding candidates for the action chain
// 中文：! 护球（Hold）动作生成器：为动作链生成控球等待候选
class ActGen_Hold
    : public ActionGenerator {

public:
    virtual
    // ! generate hold candidates from local wm and predicted state, append to result
    // 中文：! 依据本地 wm 与当前预测状态 state，生成护球候选并追加到 result
    void generate( std::vector< ActionStatePair > * result,
                   const PredictState & state,
                   const rcsc::WorldModel & wm,
                   const std::vector< ActionStatePair > & path ) const;
};

#endif
