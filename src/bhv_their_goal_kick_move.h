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
 * 文件：bhv_their_goal_kick_move.h
 * 作用：对方开球门球（their goal kick）时我方球员的移动行为，决定是保持
 *       常规站位还是上前逼抢。
 * 所属子系统：行为层（定位球 bhv_set_play* 的对方球门球分支）。
 * 关键类/函数：Bhv_TheirGoalKickMove（继承自 rcsc::SoccerBehavior）。
 *   公开接口：execute( agent )。
 *   私有：doNormal() 常规站位移动；doChaseBall() 追球（逼抢）。
 * 关键设计点：当对方开球门球时，依本地 wm 判断是常规布阵还是上前施压，
 *            体现去中心化的本地决策。
 */
// File: bhv_their_goal_kick_move.h
// Purpose: Movement behavior for our players when the opponent takes a goal kick,
//   deciding whether to hold normal formation or press the ball.
// Subsystem: behavior layer (set-play bhv_set_play*, opponent goal-kick branch).
// Key class: Bhv_TheirGoalKickMove (derived from rcsc::SoccerBehavior).
//   Public: execute( agent ).
//   Private: doNormal() holds normal positioning; doChaseBall() chases/presses.
// Design notes: When the opponent takes a goal kick, the local world model decides
//   between normal formation and pressing; reflects decentralized local decision.

/////////////////////////////////////////////////////////////////////

#ifndef BHV_THEIR_GOAL_KICK_MOVE_H
#define BHV_THEIR_GOAL_KICK_MOVE_H

#include <rcsc/geom/vector_2d.h>
#include <rcsc/player/soccer_action.h>

class Bhv_TheirGoalKickMove
    : public rcsc::SoccerBehavior {
public:

    Bhv_TheirGoalKickMove()
      { }

    bool execute( rcsc::PlayerAgent * agent );

private:
    void doNormal( rcsc::PlayerAgent * agent );
    bool doChaseBall( rcsc::PlayerAgent * agent );
};

#endif
