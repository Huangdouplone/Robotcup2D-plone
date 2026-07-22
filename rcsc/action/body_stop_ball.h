// -*-c++-*-

/*!
  \file body_stop_ball.h
  \brief kick the ball to keep a current positional relation.
*/
// 中文：踢球以保持当前的位置关系（头文件）

/*
 *Copyright:

 Copyright (C) Hidehisa AKIYAMA

 This code is free software; you can redistribute it and/or
 modify it under the terms of the GNU Lesser General Public
 License as published by the Free Software Foundation; either
 version 3 of the License, or (at your option) any later version.

 This library is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 Lesser General Public License for more details.

 You should have received a copy of the GNU Lesser General Public
 License along with this library; if not, write to the Free Software
 Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA

 *EndCopyright:
 */

/////////////////////////////////////////////////////////////////////

#ifndef RCSC_ACTION_BODY_STOP_BALL_H
#define RCSC_ACTION_BODY_STOP_BALL_H

#include <rcsc/player/soccer_action.h>

namespace rcsc {

class AngleDeg;

/*!
  \class Body_StopBall
  \brief stop the ball, as possible as.
*/
// 中文：尽可能地将球停住
class Body_StopBall
    : public BodyAction {
private:

public:
    /*!
      \brief accessible from global.
    */
    // 中文：可从全局访问（默认构造函数）
    Body_StopBall()
      { }

    /*!
      \brief execute action
      \param agent pointer to the agent itself
      \return true if action is performed
    */
    // 中文：执行行为。参数 agent 为指向智能体自身的指针；若行为被执行则返回 true。
    bool execute( PlayerAgent * agent );

private:

    void calcAccel( PlayerAgent * agent,
                    double * accel_radius,
                    AngleDeg * accel_angle );
};

}

#endif
