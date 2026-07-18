// -*-c++-*-

/*!
  \file neck_default_intercept_neck.h
  \brief 与截球动作配合使用的默认转头（视线）行为 头文件
*/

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

/*
 * 文件：neck_default_intercept_neck.h
 * 作用：声明截球时的默认“转头/视线”行为类 Neck_DefaultInterceptNeck。
 * 所属子系统：neck_*（视线/转头行为）。
 * 关键类/函数：Neck_DefaultInterceptNeck（继承 rcsc::NeckAction），提供
 *   多个构造函数、execute()、clone()、doTurnToReceiver()。详见对应 .cpp。
 * 关键设计点：持有一个动作链图引用（M_chain_graph）以判断首动作是否为传球，
 *   并可挂载默认视角/视线动作；所有信息来自本地 wm 与 ActionChainHolder::i()。
 */

/////////////////////////////////////////////////////////////////////

#ifndef NECK_DEFAULT_INTERCEPT_NECK_H
#define NECK_DEFAULT_INTERCEPT_NECK_H

#include <rcsc/player/soccer_action.h>
#include "action_chain_holder.h"

namespace rcsc {
class PlayerAgent;
class ViewAction;
}

class ActionChainGraph;

/*!
  \class Neck_DefaultInterceptNeck
  \brief 与截球动作配合使用的默认转头（视线）行为类
*/
class Neck_DefaultInterceptNeck
    : public rcsc::NeckAction {
private:
    // Action-chain graph from decision layer (used to check if first action is a pass)
    // 中文：决策层提供的动作链图（用于判断首个动作是否为传球）
    const ActionChainGraph & M_chain_graph;

    // Optional default view and look actions (fall back to default logic if empty)
    // 中文：可选的默认视角动作与默认视线动作（为空则使用回退逻辑）
    rcsc::ViewAction * M_default_view_act;
    rcsc::NeckAction * M_default_neck_act;


public:
    /*!
      \brief 构造函数：显式传入动作链图与默认视角/视线动作。
     */
    explicit
    Neck_DefaultInterceptNeck( const ActionChainGraph & chain_graph,
                               rcsc::ViewAction * view = static_cast< rcsc::ViewAction * >( 0 ),
                               rcsc::NeckAction * neck = static_cast< rcsc::NeckAction * >( 0 ) )
        : M_chain_graph( chain_graph ),
          M_default_view_act( view ),
          M_default_neck_act( neck )
      { }

    /*!
      \brief 构造函数：从全局 ActionChainHolder 获取动作链图。
     */
    explicit
    Neck_DefaultInterceptNeck( rcsc::ViewAction * view = static_cast< rcsc::ViewAction * >( 0 ),
                               rcsc::NeckAction * neck = static_cast< rcsc::NeckAction * >( 0 ) )
        : M_chain_graph( ActionChainHolder::i().graph() ),
          M_default_view_act( view ),
          M_default_neck_act( neck )
      { }

    /*!
      \brief 构造函数：仅指定默认视线动作（其余取默认）。
     */
    explicit
    Neck_DefaultInterceptNeck( rcsc::NeckAction * neck = static_cast< rcsc::NeckAction * >( 0 ) )
        : M_chain_graph( ActionChainHolder::i().graph() ),
          M_default_view_act( static_cast< rcsc::ViewAction * >( 0 ) ),
          M_default_neck_act( neck )
      { }

    /*!
      \brief 析构函数：释放默认视角/视线动作（若存在）。
     */
    ~Neck_DefaultInterceptNeck();

    /*!
      \brief 默认视线动作：与截球动作配合使用。
      \param agent 指向球员 Agent 自身的指针。
      \return 成功执行返回 true，否则返回 false。
     */
    bool execute( rcsc::PlayerAgent * agent );

    /*!
      \brief 创建本对象的副本。
      \return 本对象的拷贝指针。
    */
    rcsc::NeckAction * clone() const;

private:

    /*!
      \brief 本动作的核心实现：若首动作为传球则转向接球者。
      \param agent 指向球员 Agent 自身的指针。
      \return 成功执行返回 true，否则返回 false。
     */
    bool doTurnToReceiver( rcsc::PlayerAgent * agent );
};

#endif
