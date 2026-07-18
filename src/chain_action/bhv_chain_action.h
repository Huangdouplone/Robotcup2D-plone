// -*-c++-*-

/*
 *Copyright:

 Copyright (C) Hiroki SHIMORA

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
 *本文件作用：定义行为 Bhv_ChainAction，是动作链系统的"执行入口"——读取由
 *           ActionChainHolder 计算出的最优动作链，落实链中的第一个协同动作，并做必要
 *           的转身朝前 / 护球处理。
 *所属子系统：chain_action 动作链决策系统（行为层；位于 chain_action 接口之上、
 *           rcsc 底层 Body_* 动作原语之下）。
 *关键类：Bhv_ChainAction（继承自 rcsc::SoccerBehavior；持有对 ActionChainGraph 的
 *           引用 M_chain_graph；execute 执行主逻辑、doTurnToForward 转身朝前、
 *           getKeepBallVel 计算护球所需球速）。
 *关键设计点：行为由 agent 驱动，依据本地 WorldModel（wm，来自本机感知）执行；从图结果
 *           中取第一个动作（getFirstAction）落实，全程不依赖全局球/世界模型单例。
 */

/////////////////////////////////////////////////////////////////////

#ifndef BHV_CHAIN_ACTION_H
#define BHV_CHAIN_ACTION_H

#include <rcsc/player/soccer_action.h>
#include <rcsc/geom/vector_2d.h>

#include <vector>

namespace rcsc {
class WorldModel;
}

class ActionStatePair;
class ActionChainGraph;

class Bhv_ChainAction
    : public rcsc::SoccerBehavior {

private:
    const ActionChainGraph & M_chain_graph;
    //!< !< computed best action chain graph (read-only reference)
    //!< 中文：已计算的最优动作链图（只读引用）

public:
    // ! Construct behavior from the given action-chain graph
    // 中文：! 用指定的动作链图构造行为
    Bhv_ChainAction( const ActionChainGraph & chain_graph );
    // ! Construct behavior from the default graph in ActionChainHolder
    // 中文：! 用 ActionChainHolder 中的默认图构造行为
    Bhv_ChainAction();

    // ! Behavior main entry: execute the first cooperative action in the action chain
    // 中文：! 行为主入口：执行动作链中的第一个协同动作
    bool execute( rcsc::PlayerAgent * agent );

private:

    // ! Turn the body to face the attacking direction (forward)
    // 中文：! 转身使身体朝向进攻方向（前向）
    bool doTurnToForward( rcsc::PlayerAgent * agent );

    // ! compute ball speed required to hold the ball from local wm
    // 中文：! 依据本地 wm 计算"护球"所需的球速度
    rcsc::Vector2D getKeepBallVel( const rcsc::WorldModel & wm );

};

#endif
