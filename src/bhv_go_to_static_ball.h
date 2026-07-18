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
 * 文件：bhv_go_to_static_ball.h
 * 作用：走向静止球的行为，用于球处于静止状态（如定位球、开球）时，决定
 *       从哪个角度/站位接近球，以便以期望的踢球朝向触球。
 * 所属子系统：行为层（behavior）的基础接近球动作。
 * 关键类/数据结构：Bhv_GoToStaticBall（继承自 rcsc::SoccerBehavior）。
 *   成员：M_ball_place_angle——最终踢球位置看向球的“全局角度”（即期望
 *         的触球朝向相对于球的角度），构造函数接收该角度。
 *   公开接口：execute( agent )。
 * 关键设计点：通过传入的期望踢球朝向角，规划到球的接近站位（place
 *            angle），从而保证触球瞬间身体/踢球方向符合上层战术要求；
 *            仅依赖本地 wm 提供的球与自身位姿信息。
 */

/////////////////////////////////////////////////////////////////////

#ifndef AGENT2D_BHV_GO_TO_STATIC_BALL_H
#define AGENT2D_BHV_GO_TO_STATIC_BALL_H

#include <rcsc/geom/angle_deg.h>
#include <rcsc/player/soccer_action.h>

class Bhv_GoToStaticBall
    : public rcsc::SoccerBehavior {
private:
    const rcsc::AngleDeg M_ball_place_angle;
    // global angle from self's final kick position to ball
    // 中文：自身最终踢球位置看向球的全局角度

public:
    Bhv_GoToStaticBall( const rcsc::AngleDeg & ball_place_angle )
        : M_ball_place_angle( ball_place_angle )
      { }

    bool execute( rcsc::PlayerAgent * agent );
};

#endif
