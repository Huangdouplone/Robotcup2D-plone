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
 * 文件：bhv_set_play.h
 * 作用：死球（定位球）总入口与分支行为，依据当前 playmode（比赛模式）把
 *       控制权分发到各个具体的定位球 bhv，并提供通用的工具函数。
 * 所属子系统：行为层（定位球总控 bhv_set_play*，位于 Strategy/Formation →
 *            role → 具体 bhv 决策链）。
 * 关键类/函数：Bhv_SetPlay（继承自 rcsc::SoccerBehavior）。
 *   公开接口：execute( agent )。
 *   静态工具：get_avoid_circle_point() 求避让圆上的点（避免越位/聚集）；
 *            get_set_play_dash_power() 求定位球冲刺功率；
 *            is_kicker() 判定当前 agent 是否为开球者；
 *            is_delaying_tactics_situation() 是否处于拖延战术情形。
 *   私有：doBasicTheirSetPlayMove() 对方定位球时的基础移动。
 * 关键设计点：本类是各类定位球行为的“路由/基类”，统一处理通用逻辑，子类
 *            专注各自 playmode 的踢球与跑位；全部基于本地 wm 决策。
 */
// English: File: bhv_set_play.h. Purpose: the total entry and branch behavior for dead-ball (set-piece) situations, dispatching control to each concrete set-piece bhv according to the current playmode (game mode), and providing common utility functions. Subsystem: the behavior layer (set-piece master control bhv_set_play*, located in the Strategy/Formation -> role -> concrete bhv decision chain). Key class/function: Bhv_SetPlay (inherits rcsc::SoccerBehavior). Public interface: execute( agent ). Static utilities: get_avoid_circle_point() computes a point on the avoidance circle (to avoid offside / clustering); get_set_play_dash_power() computes the set-piece dash power; is_kicker() determines whether the current agent is the kicker; is_delaying_tactics_situation() determines whether it is in a delay-tactics situation. Private: doBasicTheirSetPlayMove() is the basic movement when the opponent has a set piece. Key design points: this class is the 'router / base class' for various set-piece behaviors, uniformly handling common logic, while subclasses focus on kicking and moving for their respective playmode; all decisions are based on the local wm.
/////////////////////////////////////////////////////////////////////

#ifndef BHV_SET_PLAY_H
#define BHV_SET_PLAY_H

#include <rcsc/geom/vector_2d.h>
#include <rcsc/player/soccer_action.h>

namespace rcsc {
class WorldModel;
}

class Bhv_SetPlay
    : public rcsc::SoccerBehavior {
public:
    Bhv_SetPlay()
      { }

    bool execute( rcsc::PlayerAgent * agent );

    static
    rcsc::Vector2D get_avoid_circle_point( const rcsc::WorldModel & world,
                                           const rcsc::Vector2D & target_point );

    static
    double get_set_play_dash_power( const rcsc::PlayerAgent * agent );

    static
    bool is_kicker( const rcsc::PlayerAgent * agent );

    static
    bool is_delaying_tactics_situation( const rcsc::PlayerAgent * agent );

private:
    void doBasicTheirSetPlayMove( rcsc::PlayerAgent * agent );

};

#endif
