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
 * 文件：bhv_set_play_kick_off.h
 * 作用：我方获得开球（kick off，中圈开球）时的行为，负责开球主罚与跑位展开。
 * 所属子系统：行为层（定位球 bhv_set_play*，我方开球分支）。
 * 关键类/函数：Bhv_SetPlayKickOff（继承自 rcsc::SoccerBehavior）。
 *   公开接口：execute( agent )。
 *   私有：doKick() 主罚；doKickWait() 开球前等待；doMove() 跑位。
 * 关键设计点：比赛/下半场/进球后的开球场景，开球者开球、其余球员展开阵型；
 *            基于本地 wm 决策。
 */

/////////////////////////////////////////////////////////////////////

#ifndef BHV_SET_PLAY_KICK_OFF_H
#define BHV_SET_PLAY_KICK_OFF_H

#include <rcsc/game_time.h>
#include <rcsc/geom/vector_2d.h>
#include <rcsc/player/soccer_action.h>

// Our kick-off
// 中文：我方开球

class Bhv_SetPlayKickOff
    : public rcsc::SoccerBehavior {
public:

    Bhv_SetPlayKickOff()
      { }

    bool execute( rcsc::PlayerAgent * agent );

private:

    void doKick( rcsc::PlayerAgent * agent );
    bool doKickWait( rcsc::PlayerAgent * agent );

    void doMove( rcsc::PlayerAgent * agent );
};

#endif
