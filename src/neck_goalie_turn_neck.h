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
 * 文件：neck_goalie_turn_neck.h
 * 作用：声明守门员专用的“转头/视线”行为类 Neck_GoalieTurnNeck。
 * 所属子系统：neck_*（视线/转头行为）。
 * 关键类/函数：Neck_GoalieTurnNeck（继承 rcsc::NeckAction），提供
 *   execute() 与 clone()。详见对应 .cpp。
 * 关键设计点：所有信息来自本地 WorldModel（agent->world()）。
 */
// File: neck_goalie_turn_neck.h
// Purpose: Declares the goalkeeper-specific "turn neck / view" behavior class
//   Neck_GoalieTurnNeck.
// Subsystem: neck_* (view / turn-neck behaviors).
// Key class: Neck_GoalieTurnNeck (derived from rcsc::NeckAction), providing
//   execute() and clone(). See the .cpp.
// Design notes: All information comes from the local WorldModel (agent->world()).

/////////////////////////////////////////////////////////////////////

#ifndef TOKYOTECH_NECk_GOALIE_TURN_NECK_H
#define TOKYOTECH_NECk_GOALIE_TURN_NECK_H

#include <rcsc/player/soccer_action.h>


/*!
  \class Neck_GoalieTurnNeck
  \brief 守门员专用的转头（视线）行为类。
 */
// English: Goalkeeper-specific turn-neck (view) behavior class.
class Neck_GoalieTurnNeck
    : public rcsc::NeckAction {
private:


public:

    /*!
      \brief 守门员每周期的视线决策。
      \param agent 指向球员 Agent 自身的指针。
     */
// English: The goalkeeper's view decision each cycle.
//   \param agent pointer to the player's own PlayerAgent.
    bool execute( rcsc::PlayerAgent * agent );

    /*!
      \brief 创建本对象的副本。
      \return 新建的 Neck_GoalieTurnNeck 副本指针。
     */
// English: Creates a copy of this object.
//   \return pointer to a newly created Neck_GoalieTurnNeck copy.
    NeckAction * clone() const
      {
          return new Neck_GoalieTurnNeck;
      }
};

#endif
