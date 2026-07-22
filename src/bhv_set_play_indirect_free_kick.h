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
 * 文件：bhv_set_play_indirect_free_kick.h
 * 作用：我方获得间接任意球（indirect free kick）时的行为，因规则要求至少
 *       两次触球，需先由开球者触球再传给射手。
 * 所属子系统：行为层（定位球 bhv_set_play*，我方间接任意球分支）。
 * 关键类/函数：Bhv_SetPlayIndirectFreeKick（继承自 rcsc::SoccerBehavior）。
 *   公开接口：execute( agent )。
 *   私有：doKicker() 开球者首次触球；doKickWait() 等待；doKickToShooter()
 *         将球传给射手；doOffenseMove() 进攻跑位；doDefenseMove() 防守跑位。
 * 关键设计点：间接任意球必须“两步”完成（触球→传球），故流程与直接任意球
 *            不同；攻防跑位分离，全部基于本地 wm。
 */
// File: bhv_set_play_indirect_free_kick.h
// Purpose: Behavior when our team wins an indirect free kick; because the rules
//   require at least two touches, the kicker must touch the ball first and then
//   pass to the shooter.
// Subsystem: behavior layer (set-play bhv_set_play*, our indirect-free-kick branch).
// Key class: Bhv_SetPlayIndirectFreeKick (derived from rcsc::SoccerBehavior).
//   Public: execute( agent ).
//   Private: doKicker() first touch by kicker; doKickWait() waits; doKickToShooter()
//     passes to the shooter; doOffenseMove()/doDefenseMove() positioning.
// Design notes: An indirect free kick must be completed in two steps (touch then
//   pass), so the flow differs from a direct free kick; offense/defense runs are
//   separated and all rely on the local world model.

/////////////////////////////////////////////////////////////////////

#ifndef BHV_SET_PLAY_INDIRECT_FREE_KICK_H
#define BHV_SET_PLAY_INDIRECT_FREE_KICK_H

#include <rcsc/geom/vector_2d.h>
#include <rcsc/player/soccer_action.h>

class Bhv_SetPlayIndirectFreeKick
    : public rcsc::SoccerBehavior {
public:

    Bhv_SetPlayIndirectFreeKick()
      { }

    bool execute( rcsc::PlayerAgent * agent );

private:

    void doKicker( rcsc::PlayerAgent * agent );
    bool doKickWait( rcsc::PlayerAgent * agent );
    bool doKickToShooter( rcsc::PlayerAgent * agent );

    void doOffenseMove( rcsc::PlayerAgent * agent );
    void doDefenseMove( rcsc::PlayerAgent * agent );
};

#endif
