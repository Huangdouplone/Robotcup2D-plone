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
 * 文件：bhv_goalie_chase_ball.h
 * 作用：门将追球行为，当球进入“门将应追击/接球”的情形时，决定门将如何
 *       逼近并到达接球点（catch point）。
 * 所属子系统：行为层（门将专用行为 bhv_goalie*）。
 * 关键类/函数：Bhv_GoalieChaseBall（继承自 rcsc::SoccerBehavior）。
 *   公开接口：execute( agent ) 主入口。
 *   静态判断：is_ball_chase_situation() 是否为追球情形；
 *            is_ball_shoot_moving() 球是否处于射门移动状态。
 *   私有：doGoToCatchPoint() 走到接球点。
 * 关键设计点：由上层（如 bhv_goalie_basic_move）在本地 wm 判定为追球/射门
 *            移动情形时调用，门将据此奔向预测接球点。
 */
// English: File: bhv_goalie_chase_ball.h. Purpose: the goalkeeper's ball-chasing behavior, which decides how the goalkeeper approaches and reaches the catch point when the ball enters a 'goalkeeper should chase / receive' situation. Subsystem: the behavior layer (goalkeeper-specific behavior bhv_goalie*). Key class/function: Bhv_GoalieChaseBall (inherits rcsc::SoccerBehavior). Public interface: execute( agent ) as the main entry. Static checks: is_ball_chase_situation() checks whether it is a chase situation; is_ball_shoot_moving() checks whether the ball is in a shooting-movement state. Private: doGoToCatchPoint() moves to the catch point. Key design points: invoked by an upper layer (e.g. bhv_goalie_basic_move) when the local wm determines a chase / shooting-movement situation, upon which the goalkeeper rushes to the predicted catch point.
/////////////////////////////////////////////////////////////////////

#ifndef AGENT2D_BHV_GOALIE_CHASE_BALL_H
#define AGENT2D_BHV_GOALIE_CHASE_BALL_H

#include <rcsc/player/soccer_action.h>
#include <rcsc/geom/vector_2d.h>

class Bhv_GoalieChaseBall
    : public rcsc::SoccerBehavior {
private:


public:

    bool execute( rcsc::PlayerAgent * agent );

    static
    bool is_ball_chase_situation( const rcsc::PlayerAgent * agent );
    static
    bool is_ball_shoot_moving( const rcsc::PlayerAgent * agent );

private:
    void doGoToCatchPoint( rcsc::PlayerAgent * agent,
                           const rcsc::Vector2D & target_point );

};

#endif
