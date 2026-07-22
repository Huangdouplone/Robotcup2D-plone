// -*-c++-*-
// 中文：Emacs 模式行，声明本文件以 C++ 语法解析。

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
 * 文件：bhv_set_play_corner_kick.h
 * 作用：我方获得角球（corner kick）时的行为，负责角球主罚与队友跑位协调。
 * 所属子系统：行为层（定位球 bhv_set_play*，我方角球分支）。
 * 关键类/函数：Bhv_SetPlayCornerKick（继承自 rcsc::SoccerBehavior）。
 *   公开接口：execute( agent )。
 *   私有：doKick() 主罚角球；doKickWait() 开球前等待；doMove() 跑位。
 * 关键设计点：我方角球时，开球者执行踢球、其余球员按战术跑位；决策基于
 *            本地 wm 与 Strategy 提供的信息。
 */
// File: bhv_set_play_corner_kick.h
// Purpose: Behavior executed when our team wins a corner kick; it handles the
//   corner-kick taker and coordinates teammates' off-the-ball runs.
// Subsystem: behavior layer (set-play bhv_set_play*, our corner-kick branch).
// Key class: Bhv_SetPlayCornerKick (derived from rcsc::SoccerBehavior).
//   Public interface: execute( agent ).
//   Private: doKick() takes the corner kick; doKickWait() waits before kickoff;
//     doMove() handles positioning runs.
// Design notes: On our corner kick the kicker shoots while others make tactical
//   runs; decisions use the local world model and Strategy information.

/////////////////////////////////////////////////////////////////////

#ifndef BHV_SET_PLAY_CORNER_KICK_H
#define BHV_SET_PLAY_CORNER_KICK_H

#include <rcsc/geom/vector_2d.h>
#include <rcsc/player/soccer_action.h>

class Bhv_SetPlayCornerKick
    : public rcsc::SoccerBehavior {
public:
    Bhv_SetPlayCornerKick()
      { }

    bool execute( rcsc::PlayerAgent * agent );

private:
    void doKick( rcsc::PlayerAgent * agent );
    bool doKickWait( rcsc::PlayerAgent * agent );
    void doMove( rcsc::PlayerAgent * agent );
};

#endif
