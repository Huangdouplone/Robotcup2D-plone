// -*-c++-*-

/*
 *Copyright:

 Copyright (C) Hidehisa AKIYAMA

 This code is free software; you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation; either version 3, or (at your option)
 any later version.

 This code is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.

 You should have received a copy of the GNU General Public License
 along with this code; see the file COPYING.  If not, write to
 the Free Software Foundation, 675 Mass Ave, Cambridge, MA 02139, USA.

 *EndCopyright:
 */

/*
 * 文件：intention_receive.h
 * 作用：声明“接球”意图类 IntentionReceive，集成 ReceiverIntelligence
 *   智能定位、体力策略与行动链预规划。
 * 所属子系统：意图系统（intention_*）。
 * 关键类/函数：IntentionReceive（继承 rcsc::SoccerIntention），提供
 *   computeSmartPlan()、finished()、execute() 及三种子模式 doIntercept()/
 *   doShieldMove()/doNormalMove()。详见对应 .cpp。
 * 关键设计点：所有信息来自本地 WorldModel（agent->world()）；
 *   智能规划结果保存在 M_plan 中，首次 execute 时计算一次。
 */

/////////////////////////////////////////////////////////////////////

#ifndef TOKYOTECH_INTENAION_RECEIVE_H
#define TOKYOTECH_INTENAION_RECEIVE_H

#include "receiver_intelligence.h"

#include <rcsc/game_time.h>
#include <rcsc/geom/vector_2d.h>

#include <rcsc/player/soccer_intention.h>

/*!
  \class IntentionReceive
  \brief 增强版接球意图 — 集成 ReceiverIntelligence 智能定位、体力策略、行动链预规划
*/
class IntentionReceive
    : public rcsc::SoccerIntention {
private:
    const rcsc::Vector2D M_target_point;
    // Original pass target point (global coordinates)
    // 中文：原始传球目标点（全局坐标）
    const rcsc::Vector2D M_ball_vel;
    // Ball velocity (for arrival time estimate)
    // 中文：球速（用于到达时间估算）
    const double M_dash_power;
    // Baseline dash power (used if the smart module is unavailable)
    // 中文：基准冲刺力度（若智能模块不可用）
    const double M_buffer;
    int M_step;

    rcsc::GameTime M_last_execute_time;

    // --- Intelligent module integration ---
    // 中文：─── 智能模块集成 ───
    ReceivePlan M_plan;
    // Smart planning result
    // 中文：智能规划结果
    bool M_plan_computed_;
    // Smart planning already done?
    // 中文：是否已完成智能规划
    int M_plan_age_;
    // Cycles since the last (re)plan — plan is refreshed every few cycles
    // so it tracks a moving world instead of freezing on cycle one.
    // 中文：距上次（重新）规划的周期数 —— 每几个周期刷新一次，
    // 让规划跟随变化的世界，而不是冻结在第一周期。

public:
    /*!
      \brief 构造函数
      \param target_point 原始传球目标点
      \param ball_vel 预判的球速度
      \param dash_power 基准冲刺力度
      \param buf 到达缓冲距离
      \param max_step 最大执行步数
      \param start_time 开始时间
    */
    IntentionReceive( const rcsc::Vector2D & target_point,
                      const rcsc::Vector2D & ball_vel,
                      const double & dash_power,
                      const double & buf,
                      const int max_step,
                      const rcsc::GameTime & start_time );

    bool finished( const rcsc::PlayerAgent * agent );

    bool execute( rcsc::PlayerAgent * agent );

private:
    /*!
      \brief 执行智能规划（首个 execute 周期计算，之后定期刷新）
    */
    void computeSmartPlan( const rcsc::PlayerAgent * agent );

    /*!
      \brief 执行截球模式
    */
    bool doIntercept( rcsc::PlayerAgent * agent );

    /*!
      \brief 执行卡位移动模式
    */
    bool doShieldMove( rcsc::PlayerAgent * agent );

    /*!
      \brief 执行普通移动模式
    */
    bool doNormalMove( rcsc::PlayerAgent * agent );
};

#endif
