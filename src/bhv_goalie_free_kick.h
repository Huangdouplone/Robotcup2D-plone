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
 * 文件：bhv_goalie_free_kick.h
 * 作用：门将主罚任意球行为（我方获得由门将主罚的任意球时），决定踢球点、
 *       执行踢球或等待更优时机。
 * 所属子系统：行为层（门将专用行为 bhv_goalie*，定位球分支）。
 * 关键类/函数：Bhv_GoalieFreeKick（继承自 rcsc::SoccerBehavior）。
 *   公开接口：execute( agent )。
 *   私有：getKickPoint() 计算踢球点；doKick() 执行踢球；doWait() 等待时机。
 * 关键设计点：门将作为开球者时，先选好踢球点，再视场上情况直接开球或短暂
 *            等待；所有决策基于本地 wm。
 */
// English: File: bhv_goalie_free_kick.h. Purpose: the goalkeeper's free-kick behavior (when our team is awarded a free kick taken by the goalkeeper), deciding the kick point, executing the kick, or waiting for a better opportunity. Subsystem: the behavior layer (goalkeeper-specific behavior bhv_goalie*, the set-piece branch). Key class/function: Bhv_GoalieFreeKick (inherits rcsc::SoccerBehavior). Public interface: execute( agent ). Private: getKickPoint() computes the kick point; doKick() executes the kick; doWait() waits for the opportunity. Key design points: when the goalkeeper acts as the kicker, it first selects a good kick point, then either kicks off directly or waits briefly depending on the field situation; all decisions are based on the local wm.
/////////////////////////////////////////////////////////////////////

#ifndef AGENT2D_BHV_GOALIE_FREE_KICK_H
#define AGENT2D_BHV_GOALIE_FREE_KICK_H

#include <rcsc/geom/vector_2d.h>
#include <rcsc/player/soccer_action.h>

class Bhv_GoalieFreeKick
    : public rcsc::SoccerBehavior {
private:

public:
    Bhv_GoalieFreeKick()
      { }

    bool execute( rcsc::PlayerAgent * agent );

private:
    rcsc::Vector2D getKickPoint( const rcsc::PlayerAgent * agent );
    void doKick( rcsc::PlayerAgent * agent );

    void doWait( rcsc::PlayerAgent * agent );
};

#endif
