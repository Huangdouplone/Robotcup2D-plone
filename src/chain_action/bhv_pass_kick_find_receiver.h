// -*-c++-*-

/*!
  \file bhv_pass_kick_find_receiver.h
  \brief search the pass receiver player and perform pass kick if possible
*/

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
 *本文件作用：定义 Bhv_PassKickFindReceiver 行为，在动作链决策给出传球动作后，搜索并确认
 *           合适的接球者，并在条件允许时执行传球踢球（同时做接球者确认/护球/喊话等子行为）。
 *所属子系统：chain_action 动作链决策系统 → 角色(role)层调用的具体行为。
 *关键类：Bhv_PassKickFindReceiver——继承自 rcsc::SoccerBehavior；持有对
 *           ActionChainGraph（只读）的引用 M_chain_graph，execute(agent) 执行该行为。
 *关键设计点：
 *  - 行为完全依赖本机 WorldModel（wm，来自本地感知）与本地动作链图，严禁 Ball::i()/
 *    WorldModel::i() 等全局单例。
 *  - 通过 doPassKick/doCheckReceiver/doKeepBall/doTurnBodyNeckToReceiver/doSayPass 等子
 *    步骤完成"找接球者 + 执行传球"；kickStep 计算所需踢球步数，getKeepBallVel 计算护球时
 *    的带球速度。
 */

/////////////////////////////////////////////////////////////////////

#ifndef BHV_PASS_KICK_FIND_RECEIVER_H
#define BHV_PASS_KICK_FIND_RECEIVER_H

#include <rcsc/player/soccer_action.h>
#include <rcsc/geom/vector_2d.h>

namespace rcsc {
class WorldModel;
}

class ActionChainGraph;
class CooperativeAction;

/*!
  \class Bhv_PassKickFindReceiver
  \brief 搜索接球者并在可能时执行传球踢球的行为
*/
class Bhv_PassKickFindReceiver
    : public rcsc::SoccerBehavior {

private:
    const ActionChainGraph & M_chain_graph; //!< 动作链图（只读引用，来自本地动作链结果）

public:

    //! 以动作链图构造行为（持有其只读引用）
    Bhv_PassKickFindReceiver( const ActionChainGraph & chain_graph );

    //! 执行该行为：寻找接球者并尽可能完成传球（返回是否执行了某动作）
    bool execute( rcsc::PlayerAgent * agent );

private:

    //! 计算执行该传球所需的踢球步数
    int kickStep( const rcsc::WorldModel & wm,
                  const CooperativeAction & pass );

    //! 实际执行传球踢球动作
    bool doPassKick( rcsc::PlayerAgent * agent,
                     const CooperativeAction & pass );

    //! 检查/确认接球者是否处于可接球状态
    bool doCheckReceiver( rcsc::PlayerAgent * agent,
                          const CooperativeAction & pass );

    //! 若暂不能传球则护球（保持控球等待时机）
    bool doKeepBall( rcsc::PlayerAgent * agent,
                     const CooperativeAction & pass );

    //! 计算护球时的带球速度向量
    rcsc::Vector2D getKeepBallVel( const rcsc::WorldModel & wm );

    //! 转身/转头朝向接球者以便观察与后续传球
    bool doTurnBodyNeckToReceiver( rcsc::PlayerAgent * agent,
                                   const CooperativeAction & pass );

    //! 通过听觉向队友播报传球意图（告知接球者）
    void doSayPass( rcsc::PlayerAgent * agent,
                    const CooperativeAction & pass );

};

#endif
