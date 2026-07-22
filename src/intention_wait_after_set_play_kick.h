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
 * 文件：intention_wait_after_set_play_kick.h
 * 作用：声明“定位球开球后原地等待”意图类 IntentionWaitAfterSetPlayKick。
 * 所属子系统：意图系统（intention_*）。
 * 关键类/函数：IntentionWaitAfterSetPlayKick（继承 rcsc::SoccerIntention），
 *   提供 finished() 与 execute() 两个接口。
 * 关键设计点：意图系统用于声明本周期“想做什么动作”，交由决策协调；
 *   本类在定位球开出后让球员保持面向球直到状态变化，详见对应 .cpp。
 */
// File: intention_wait_after_set_play_kick.h
// Purpose: Declares the intention class IntentionWaitAfterSetPlayKick, i.e.
//   "wait in place after a set-play kick".
// Subsystem: intention system (intention_*).
// Key class: IntentionWaitAfterSetPlayKick (derived from rcsc::SoccerIntention),
//   providing finished() and execute().
// Design notes: The intention system declares what the agent "wants to do" this
//   cycle and hands it to the decision coordinator; this class keeps the player
//   facing the ball after a set-play kick until the state changes. See the .cpp.

/////////////////////////////////////////////////////////////////////

#ifndef INTENTION_WAIT_AFTER_SET_PLAY_KICK_H
#define INTENTION_WAIT_AFTER_SET_PLAY_KICK_H

#include <rcsc/game_time.h>
#include <rcsc/geom/vector_2d.h>

#include <rcsc/player/soccer_intention.h>

/*!
  \class IntentionWaitAfterSetPlayKick
  \brief 定位球开球后原地等待的意图类，保持面向球直至状态变化。
 */
// English: Intention class used right after a set-play kick; keeps the player facing the ball until the game state changes.
class IntentionWaitAfterSetPlayKick
    : public rcsc::SoccerIntention {
private:

public:
    /*!
      \brief 默认构造函数。
     */
// English: Default constructor.
    IntentionWaitAfterSetPlayKick();

    /*!
      \brief 判断本意图是否已结束。
      \param agent 指向球员 Agent 自身的指针。
     */
// English: Checks whether this intention has finished.
//   \param agent pointer to the player's own PlayerAgent.
    bool finished( const rcsc::PlayerAgent * agent );

    /*!
      \brief 每周期执行的具体动作。
      \param agent 指向球员 Agent 自身的指针。
     */
// English: The concrete action executed each cycle.
//   \param agent pointer to the player's own PlayerAgent.
    bool execute( rcsc::PlayerAgent * agent );

};

#endif
