// -*-c++-*-

/*!
  \file neck_turn_to_ball_or_scan.h
  \brief check the ball or scan field with neck evenly
*/
// 中文：用颈部均匀观察球或扫描球场。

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

#ifndef RCSC_ACTION_NECK_TURN_TO_BALL_OR_SCAN_H
#define RCSC_ACTION_NECK_TURN_TO_BALL_OR_SCAN_H

#include <rcsc/player/soccer_action.h>

namespace rcsc {

/*!
  \class Neck_TurnToBallOrScan
  \brief check the ball or scan field with neck evenly.
  if next ball position is NOT over view width ,scan field
  else face to ball
*/
// 中文：用颈部均匀观察球或扫描球场；若下一帧球的位置未超出视野宽度则扫描场地，否则转向球。
class Neck_TurnToBallOrScan
    : public NeckAction {
private:

    const int M_count_thr;

public:
    /*!
      \brief accessible from global.
      \param count_thr if ball::posCount() is less than or equal to
      this value, agent always perform field scan, otherwise try to
      look the ball. if this value is negative, agent always try to
      look the ball.
     */
    // 中文：可从全局访问。count_thr：若 ball::posCount() 小于等于该值，智能体始终扫描场地，否则尝试看球；若为负值则始终尝试看球。
    Neck_TurnToBallOrScan( const int count_thr = 0 )
        : M_count_thr( count_thr )
      { }

    /*!
      \brief execute action
      \param agent pointer to the agent itself
      \return true if action is performed
     */
    // 中文：执行动作；agent 为指向智能体自身的指针；若动作被执行则返回 true。
    bool execute( PlayerAgent * agent );

    /*!
      \brief create cloned object
      \return pointer to the cloned object
     */
    // 中文：创建克隆对象；返回指向克隆对象的指针。
    NeckAction * clone() const
      {
          return new Neck_TurnToBallOrScan;
      }
};

}

#endif
