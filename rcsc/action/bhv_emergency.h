// -*-c++-*-

/*!
  \file bhv_emergency.h
  \brief behavior for emergency situation header file
*/
// 中文：紧急状况下的行为头文件。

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

#ifndef RCSC_ACTION_BHV_EMERGENCY_H
#define RCSC_ACTION_BHV_EMERGENCY_H

#include <rcsc/player/soccer_action.h>

namespace rcsc {

/*!
  \class Bhv_Emergency
  \brief behavior for emergency situations. just scan field.
 */
// 中文：紧急状况下的行为；仅扫描球场。
class Bhv_Emergency
    : public SoccerBehavior {
private:

public:
    /*!
      \brief accessible from global.
     */
     // 中文：可从全局访问的构造函数。
    Bhv_Emergency()
      { }

    /*!
      \brief execute action
      \param agent pointer to the agent itself
      \return true if action is performed
     */
     // 中文：执行动作；参数 agent 为指向智能体自身的指针；若动作成功执行则返回 true。
    bool execute( PlayerAgent* agent );
};

}

#endif
