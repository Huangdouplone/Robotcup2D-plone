// -*-c++-*-

/*
 *Copyright:

 Copyright (C) Hiroki SHIMORA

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
 *本文件作用：定义"动作-状态对"ActionStatePair，即"执行某个协同动作后得到的预测场状态"，
 *           它是动作链（chain_action）搜索中的基本节点（边=动作，节点=预测状态）。
 *所属子系统：chain_action 动作链决策系统。
 *关键类/数据结构：ActionStatePair——以 boost::shared_ptr 持有指向 CooperativeAction
 *            （协同动作）与 PredictState（预测状态）的指针；提供多种构造重载与访问器。
 *关键设计点：
 *  - 采用共享指针持有动作与状态，便于在动作链中安全传递与共享。
 *  - 默认构造函数被刻意禁用（标记 // not used），必须通过"动作 + 状态"显式构造。
 *  - 与 PredictState、CooperativeAction 配合，构成动作链搜索的核心数据类型。
 */

/////////////////////////////////////////////////////////////////////

#ifndef RCSC_PLAYER_ACTION_STATE_PAIR_H
#define RCSC_PLAYER_ACTION_STATE_PAIR_H

#include "predict_state.h"

#include <boost/shared_ptr.hpp>

#include <vector>

class CooperativeAction;

/*!
  \class ActionStatePair
  \brief "协同动作 + 执行该动作后的预测状态"组成的配对
*/
class ActionStatePair {
public:
    boost::shared_ptr< const CooperativeAction > M_action;
    boost::shared_ptr< const PredictState > M_state;

    // Unused (default construction disabled; must be explicitly constructed via "action + state")
    // 中文：未使用（禁用默认构造，必须通过"动作+状态"显式构造）
    ActionStatePair();

public:

    /*!
      \brief 拷贝构造函数
      \param rhs 被拷贝的对象
     */
    ActionStatePair( const ActionStatePair & rhs )
        : M_action( rhs.M_action ),
          M_state( rhs.M_state )
      { }

    /*!
      \brief 赋值运算符
      \param rhs 右操作数（被赋的值）
      \return 本对象的引用
     */
    ActionStatePair & operator=( const ActionStatePair & rhs )
      {
          if ( this != &rhs )
          {
              this->M_action = rhs.M_action;
              this->M_state = rhs.M_state;
          }
          return *this;
      }

    ActionStatePair( const CooperativeAction * action,
                     const PredictState * state )
        : M_action( action ),
          M_state( state )
      { }

    ActionStatePair( const boost::shared_ptr< const CooperativeAction > & action,
                     const PredictState * state )
        : M_action( action ),
          M_state( state )
      { }

    ActionStatePair( const CooperativeAction * action,
                     const boost::shared_ptr< const PredictState > & state )
        : M_action( action ),
          M_state( state )
      { }

    ActionStatePair( const boost::shared_ptr< const CooperativeAction > & action,
                     const boost::shared_ptr< const PredictState > & state )
        : M_action( action ),
          M_state( state )
      { }

    const CooperativeAction & action() const
      {
          return *M_action;
      }

    const PredictState & state() const
      {
          return *M_state;
      }

    const boost::shared_ptr< const CooperativeAction > & actionPtr() const
      {
          return M_action;
      }

    const boost::shared_ptr< const PredictState > & statePtr() const
      {
          return M_state;
      }
};

#endif
