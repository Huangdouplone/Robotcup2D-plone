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
 * 文件：bhv_prepare_set_play_kick.h
 * 作用：定位球开球前的“准备”行为——走到静止球旁并等待开球时机，是具体
 *       定位球 bhv（角球/任意球/球门球等）在开球前的共用前置步骤。
 * 所属子系统：行为层（定位球 bhv_set_play* 的准备阶段）。
 * 关键类/函数：Bhv_PrepareSetPlayKick（继承自 rcsc::SoccerBehavior）。
 *   成员：M_ball_place_angle——期望的踢球朝向角（自身最终踢球位置看向球的
 *         全局角度）；M_wait_cycle——开球前的等待周期数。
 *   私有：doGoToStaticBall() 走向静止球。
 * 关键设计点：先借助 Bhv_GoToStaticBall 以期望朝向接近球，再按 wait_cycle
 *            等待，确保开球瞬间处于正确站位；信息来自本地 wm。
 */

/////////////////////////////////////////////////////////////////////

#ifndef AGENT2D_BHV_PREPARE_SET_PLAY_KICK_H
#define AGENT2D_BHV_PREPARE_SET_PLAY_KICK_H

#include <rcsc/geom/angle_deg.h>
#include <rcsc/player/soccer_action.h>

class Bhv_PrepareSetPlayKick
    : public rcsc::SoccerBehavior {
private:
    const rcsc::AngleDeg M_ball_place_angle;
    // global angle from self's final kick position to ball
    // 中文：自身最终踢球位置看向球的全局角度
    const int M_wait_cycle;

public:
    Bhv_PrepareSetPlayKick( const rcsc::AngleDeg & ball_place_angle,
                            const int wait_cycle )
        : M_ball_place_angle( ball_place_angle )
        , M_wait_cycle( wait_cycle )
      { }

    bool execute( rcsc::PlayerAgent * agent );


private:
    bool doGoToStaticBall( rcsc::PlayerAgent * agent );

};

#endif
