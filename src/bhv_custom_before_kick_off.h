// -*-c++-*-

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

/*
 * 文件：bhv_custom_before_kick_off.h
 * 作用：开球前（before_kick_off 比赛状态）的自定义站位移动行为，把球员
 *       移动到上层给定的开球前站位点。
 * 所属子系统：行为层（behavior），用于比赛开球前的初始布阵。
 * 关键类/数据结构：Bhv_CustomBeforeKickOff（继承自 rcsc::SoccerBehavior）。
 *   成员：M_move_point——本行为要移动到的目标站位点（rcsc::Vector2D）。
 *   公开接口：execute( agent )；构造函数接收目标点 Vector2D。
 * 关键设计点：目标站位点由上层（Strategy/Formation 等）根据阵型与赛前
 *            约定计算后传入，本行为只负责执行“移动到该点”这一动作，
 *            所有信息来自本地 agent/wm。
 */

/////////////////////////////////////////////////////////////////////

#ifndef BHV_CUSTOM_BEFORE_KICK_OFF_H
#define BHV_CUSTOM_BEFORE_KICK_OFF_H

#include <rcsc/player/soccer_action.h>
#include <rcsc/geom/vector_2d.h>

/*!
  \class Bhv_CustomBeforeKickOff
  \brief custom action for before_kick_off
 */
class Bhv_CustomBeforeKickOff
    : public rcsc::SoccerBehavior {
private:
    //! target position for move command
    rcsc::Vector2D M_move_point;
public:
    /*!
      \brief construct with target position
      \param point target position for move command
     */
    explicit
    Bhv_CustomBeforeKickOff( const rcsc::Vector2D & point )
        : M_move_point( point )
      { }

    /*!
      \brief execute action
      \param agent pointer to the agent itself
      \return true if action is performed
     */
    bool execute( rcsc::PlayerAgent * agent );
};

#endif
