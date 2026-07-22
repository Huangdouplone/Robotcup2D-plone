// -*-c++-*-

/*!
  \file arm_off.h
  \brief turn off the pointing arm
*/
// 中文：关闭指向手臂（pointing arm）。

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

#ifndef RCSC_ACTION_ARM_OFF_H
#define RCSC_ACTION_ARM_OFF_H

#include <rcsc/player/soccer_action.h>

namespace rcsc {

/*!
  \class Arm_Off
  \brief turn off the pointing arm
*/
// 中文：关闭指向手臂（pointing arm）。
class Arm_Off
    : public ArmAction {
public:
    /*!
      \brief constructor
     */
     // 中文：构造函数。
    Arm_Off()
      { }

    /*!
      \brief execute action
      \param agent pointer to the agent itself
      \return true if action is performed
    */
    // 中文：执行动作；参数 agent 为指向智能体自身的指针；若动作成功执行则返回 true。
    bool execute( PlayerAgent * agent );

    /*!
      \brief create cloned object
      \return pointer to the cloned object
     */
     // 中文：创建克隆对象；返回克隆对象的指针。
    ArmAction * clone() const
      {
          return new Arm_Off();
      }
};

}

#endif
