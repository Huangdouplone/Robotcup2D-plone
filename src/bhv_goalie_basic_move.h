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
 * 文件：bhv_goalie_basic_move.h
 * 作用：门将基础移动行为，决定门将在无球（非追球/非接球）状态下的站位
 *       与移动方式，是门将防守体系的核心移动模块。
 * 所属子系统：行为层（门将专用行为 bhv_goalie*）。
 * 关键类/函数：Bhv_GoalieBasicMove（继承自 rcsc::SoccerBehavior）。
 *   主要私有方法：getTargetPoint() 计算移动目标点；getBasicDashPower()
 *   计算基础冲刺功率；doPrepareDeepCross() 应对传中准备；doStopAtMovePoint()
 *   到达目标点停球；doMoveForDangerousState() 危险状态处理；doCorrectX()
 *   校正 X 坐标；doCorrectBodyDir() 校正身体朝向；doGoToMovePoint() 走向目标点；
 *   doGoToPointLookBall() 边看球边移动到指定点。
 * 关键设计点：全部基于本地 wm 与阵型（Formation）计算移动目标，处理传中、
 *   危险球、位置与朝向校正等情形，体现门将的“占位防守”思想。
 */

// English: File: bhv_goalie_basic_move.h. Purpose: the goalkeeper's basic movement behavior, deciding the goalkeeper's positioning and movement when the ball is not under its control (not chasing / not receiving the ball); it is the core movement module of the goalkeeper's defensive system. Subsystem: the behavior layer (goalkeeper-specific behavior bhv_goalie*). Key class/function: Bhv_GoalieBasicMove (inherits rcsc::SoccerBehavior). Main private methods: getTargetPoint() computes the movement target point; getBasicDashPower() computes the basic dash power; doPrepareDeepCross() handles cross-ball preparation; doStopAtMovePoint() stops at the target point; doMoveForDangerousState() handles dangerous states; doCorrectX() corrects the X coordinate; doCorrectBodyDir() corrects the body orientation; doGoToMovePoint() moves toward the target point; doGoToPointLookBall() moves to a specified point while watching the ball. Key design points: all movement targets are computed based on the local wm and the formation (Formation), handling crosses, dangerous balls, and position/orientation corrections, reflecting the goalkeeper's 'occupy-and-defend' idea.
/////////////////////////////////////////////////////////////////////

#ifndef AGENT2D_BHV_GOALIE_BASIC_MOVE_H
#define AGENT2D_BHV_GOALIE_BASIC_MOVE_H

#include <rcsc/geom/vector_2d.h>
#include <rcsc/player/soccer_action.h>

#include <boost/shared_ptr.hpp>

namespace rcsc {
class Formation;
}

class Bhv_GoalieBasicMove
    : public rcsc::SoccerBehavior {
public:

    Bhv_GoalieBasicMove()
      { }

    bool execute( rcsc::PlayerAgent * agent );

private:

    rcsc::Vector2D getTargetPoint( rcsc::PlayerAgent * agent );
    double getBasicDashPower( rcsc::PlayerAgent * agent,
                              const rcsc::Vector2D & move_point );

    bool doPrepareDeepCross( rcsc::PlayerAgent * agent,
                             const rcsc::Vector2D & move_point );
    bool doStopAtMovePoint( rcsc::PlayerAgent * agent,
                            const rcsc::Vector2D & move_point );
    bool doMoveForDangerousState( rcsc::PlayerAgent * agent,
                                  const rcsc::Vector2D & move_point );
    bool doCorrectX( rcsc::PlayerAgent * agent,
                     const rcsc::Vector2D & move_point );
    bool doCorrectBodyDir( rcsc::PlayerAgent * agent,
                           const rcsc::Vector2D & move_point,
                           const bool consider_opp );
    bool doGoToMovePoint( rcsc::PlayerAgent * agent,
                          const rcsc::Vector2D & move_point );


    void doGoToPointLookBall( rcsc::PlayerAgent * agent,
                              const rcsc::Vector2D & target_point,
                              const rcsc::AngleDeg & body_angle,
                              const double & dist_thr,
                              const double & dash_power,
                              const double & back_power_rate = 0.7 );

};

#endif
