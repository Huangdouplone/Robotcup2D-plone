// -*-c++-*-

/*!
  \file body_clear_ball2009.h
  \brief kick the ball to escape from dangerous situation
*/
// 中文：将球踢出以摆脱危险局面（头文件）

/*
 *Copyright:

 Copyright (C) Hiroki SHIMORA, Hidehisa AKIYAMA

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

/////////////////////////////////////////////////////////////////////

#ifndef BODY_CLEAR_BALL_2009_H
#define BODY_CLEAR_BALL_2009_H

#include <rcsc/player/soccer_action.h>

namespace rcsc {

/*!
  \class Body_ClearBall2009
  \brief kick the ball to escape from dangerous situation
*/
// 中文：将球踢出以摆脱危险局面
class Body_ClearBall2009
    : public BodyAction {

public:
    /*!
      \brief constructor
     */
     // 中文：构造函数
    Body_ClearBall2009();

    /*!
      \brief do clear ball
      \param agent agent pointer to the agent itself
      \return true with action, false if can't do clear
     */
     // 中文：执行解围踢球。参数 agent 为指向智能体自身的指针；成功执行动作返回 true，无法解围则返回 false。
    bool execute( PlayerAgent * agent );
};

}

#endif
