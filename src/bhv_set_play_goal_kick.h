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
 * 文件：bhv_set_play_goal_kick.h
 * 作用：我方获得球门球（goal kick）时的行为，负责门将开球门球、二次触球、
 *       传球与队友跑位。
 * 所属子系统：行为层（定位球 bhv_set_play*，我方球门球分支）。
 * 关键类/函数：Bhv_SetPlayGoalKick（继承自 rcsc::SoccerBehavior）。
 *   公开接口：execute( agent )。
 *   私有：doKick() 主罚；doSecondKick() 二次触球；doKickWait() 等待；
 *         doPass() 传球；doKickToFarSide() 踢向远端；doIntercept() 拦截；
 *         doMove() 跑位。
 * 关键设计点：我方球门球时门将开球，可一次开大脚或二次触球组织；决策基于
 *            本地 wm。
 */

/////////////////////////////////////////////////////////////////////

#ifndef BHV_SET_PLAY_GOAL_KICK_H
#define BHV_SET_PLAY_GOAL_KICK_H

#include <rcsc/game_time.h>
#include <rcsc/geom/vector_2d.h>
#include <rcsc/player/soccer_action.h>

// Our goal kick
// 中文：我方球门球

class Bhv_SetPlayGoalKick
    : public rcsc::SoccerBehavior {
public:

    Bhv_SetPlayGoalKick()
      { }

    bool execute( rcsc::PlayerAgent * agent );

private:

    void doKick( rcsc::PlayerAgent * agent );
    bool doSecondKick( rcsc::PlayerAgent * agent );
    bool doKickWait( rcsc::PlayerAgent * agent );
    bool doPass( rcsc::PlayerAgent * agent );
    bool doKickToFarSide( rcsc::PlayerAgent * agent );

    bool doIntercept( rcsc::PlayerAgent * agent );
    void doMove( rcsc::PlayerAgent * agent );
};

#endif
