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
 *本文件作用：定义颈部（视角）动作 Neck_TurnToReceiver，使球员把视线转向"传球接应者"——
 *           即动作链图中第一个动作的目标接球点/接球者，以便确认传球线路是否安全。
 *所属子系统：chain_action 动作链决策系统（颈部视角行为，基于动作链结果）。
 *关键类：Neck_TurnToReceiver（继承自 rcsc::NeckAction；持有对 ActionChainGraph 的引用
 *           M_chain_graph；execute 执行、executeImpl 具体实现、clone 克隆自身）。
 *关键设计点：视线目标由本地 WorldModel 推演出的动作链结果给出（去中心化，不使用全局
 *           球/世界模型单例）。
 */

/////////////////////////////////////////////////////////////////////

#ifndef NECK_TURN_TO_RECEIVER_H
#define NECK_TURN_TO_RECEIVER_H

#include <rcsc/player/soccer_action.h>

class ActionChainGraph;

class Neck_TurnToReceiver
    : public rcsc::NeckAction {
private:
    const ActionChainGraph & M_chain_graph;
    //!< !< computed action chain graph (read-only reference)
    //!< 中文：已计算的动作链图（只读引用）

public:

    // ! Construct neck action from the given action-chain graph
    // 中文：! 用指定的动作链图构造颈部动作
    Neck_TurnToReceiver( const ActionChainGraph & chain_graph );

    // ! execute: turn view toward the pass support player
    // 中文：! 执行：把视线转向传球接应者
    bool execute( rcsc::PlayerAgent * agent );

    // ! clone self (for rcsc action scheduling)
    // 中文：! 克隆自身（供 rcsc 动作调度使用）
    rcsc::NeckAction * clone() const
      {
          return new Neck_TurnToReceiver( M_chain_graph );
      }

private:

    // ! implementation: compute and turn toward the support player
    // 中文：! 具体实现：计算并转向接应者方向
    bool executeImpl( rcsc::PlayerAgent * agent );
};

#endif
