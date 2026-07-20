// -*-c++-*-

/*!
  \file neck_default_intercept_neck.cpp
  \brief 与截球动作配合使用的默认转头（视线）行为 源文件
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
 * 文件：neck_default_intercept_neck.cpp
 * 作用：实现截球（intercept）时的默认“转头/视线”行为。
 * 所属子系统：neck_*（视线/转头行为），位于决策协调的视线决策层。
 * 关键类/函数：Neck_DefaultInterceptNeck（继承 rcsc::NeckAction）。
 *   - execute()：每周期的视线主逻辑。
 *   - doTurnToReceiver()：若本周期动作链首动作为“传球”，则把视线对准接球队友。
 *   - clone()：克隆自身（含默认视线/视角动作）。
 * 关键设计点：去中心化，依赖本地 WorldModel（agent->world()）与决策层提供的
 *   动作链图（ActionChainGraph，经 ActionChainHolder::i() 获取）判断首动作类型；
 *   若无需看接球者，则回退到默认视角/视线动作（或转向球并扫描）。
 */

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "neck_default_intercept_neck.h"

#include "action_chain_graph.h"
#include "action_chain_holder.h"
#include "cooperative_action.h"

#include <rcsc/action/neck_turn_to_point.h>
#include <rcsc/action/neck_turn_to_ball_and_player.h>
#include <rcsc/action/neck_turn_to_ball_or_scan.h>
#include <rcsc/action/view_wide.h>
#include <rcsc/action/view_normal.h>
#include <rcsc/action/view_synch.h>

#include <rcsc/player/player_agent.h>
#include <rcsc/player/intercept_table.h>
#include <rcsc/common/logger.h>
#include <rcsc/common/server_param.h>

using namespace rcsc;

/*-------------------------------------------------------------------*/
/*!
  \brief 析构函数：释放默认视角动作与默认视线动作（若存在）。
*/
Neck_DefaultInterceptNeck::~Neck_DefaultInterceptNeck()
{
    if ( M_default_view_act )
    {
        delete M_default_view_act;
        M_default_view_act = static_cast< ViewAction * >( 0 );
    }

    if ( M_default_neck_act )
    {
        delete M_default_neck_act;
        M_default_neck_act = static_cast< NeckAction * >( 0 );
    }
}

/*-------------------------------------------------------------------*/
/*!
  \brief 每周期的视线主逻辑。
  \param agent 指向球员 Agent 自身的指针。
  \return 恒返回 true（总是执行了某种视线动作）。
 */
bool
Neck_DefaultInterceptNeck::execute( PlayerAgent * agent )
{
    // if first action in this cycle's chain is pass, prioritize viewing receiver
    // 中文：若本周期动作链首个动作为传球，则优先把视线对准接球队友
    if ( doTurnToReceiver( agent ) )
    {
        return true;
    }

    dlog.addText( Logger::TEAM,
                        __FILE__": Neck_DefaultInterceptNeck. default action" );
    agent->debugClient().addMessage( "InterceptNeck" );

    // Execute default view action (e.g. View_Wide / View_Normal)
    // 中文：执行默认视角动作（如 View_Wide / View_Normal）
    if ( M_default_view_act )
    {
        M_default_view_act->execute( agent );
        agent->debugClient().addMessage( "IN:DefaultView" );
    }

    // Execute default look action; if unspecified, fall back to 'turn to ball or scan field'
    // 中文：执行默认视线动作；若未指定，则回退为“转向球或扫描全场”
    if ( M_default_neck_act )
    {
        agent->debugClient().addMessage( "IN:DefaultNeck" );
        M_default_neck_act->execute( agent );
    }
    else
    {
        agent->debugClient().addMessage( "IN:BallOrScan" );
        Neck_TurnToBallOrScan( -1 ).execute( agent );
    }

    return true;
}

/*-------------------------------------------------------------------*/
/*!
  \brief 若本周期动作链首动作为“传球”，则把视线对准接球队友。
  \param agent 指向球员 Agent 自身的指针。
  \return 成功转向接球者返回 true；否则返回 false（交由默认视线逻辑处理）。

  设计点（去中心化）：接球队友通过本地 wm.ourPlayer() 获取，而非全局单例；
   动作链首动作来自决策层提供的 ActionChainGraph（经 ActionChainHolder::i() 获取）。
 */
bool
Neck_DefaultInterceptNeck::doTurnToReceiver( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();

    // if self needs >2 cycles to reach ball, no time to look, just return
    // 中文：若自己还需 2 个周期以上才能到球，来不及看了，直接返回
    if ( wm.interceptTable()->selfReachCycle() >= 2 )
    {
        dlog.addText( Logger::TEAM,
                            __FILE__": (doTurnToReceiver) self reach cycle >= 2 " );
        return false;
    }


    // Guard: action chain not yet computed (e.g. early cycles before kick-off).
    // 中文：护栏：动作链尚未计算 (如开球前早期周期)
    // getFirstAction() would dereference end() on an empty M_result → SIGSEGV.
    // 中文：空链时 getFirstAction() 会解引用 end() → SIGSEGV。
    if ( M_chain_graph.getAllChain().empty() )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (doTurnToReceiver) action chain empty, skip" );
        return false;
    }

    // Get the first action of the local action-chain graph
    // 中文：取本地动作链图的首个动作
    const CooperativeAction & first_action = M_chain_graph.getFirstAction();

    // Look at receiver only when first action is a pass
    // 中文：仅当首动作为“传球”时才需要看接球者
    if ( first_action.category() != CooperativeAction::Pass )
    {
        dlog.addText( Logger::TEAM,
                            __FILE__": (doTurnToReceiver) not a pass type action" );
        return false;
    }

    // Get receiving teammate object from local wm
    // 中文：从本地 wm 获取接球队友对象
    const AbstractPlayerObject * receiver = wm.ourPlayer( first_action.targetPlayerUnum() );

    if ( ! receiver )
    {
        dlog.addText( Logger::TEAM,
                            __FILE__": (doTurnToReceiver) NULL receiver" );
        return false;

    }

    // if receiver already seen (posCount<=0), no need to turn head
    // 中文：若接球者已被看到（posCount<=0），无需专门转头去看
    if ( receiver->posCount() <= 0 )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (doTurnToReceiver) receiver[%d] pos_count=%d already seen",
                      receiver->unum(),
                      receiver->posCount() );
        return false;
    }


    // Use synch view (View_Synch) for widest visible range
    // 中文：使用同步视角（View_Synch）以获得最宽的可见范围
    View_Synch().execute( agent );

    // Compute receiver's predicted position (pos + velocity) as sight target
    // 中文：计算接球者的预测位置（当前位置 + 速度），作为视线目标点
    Vector2D face_point = receiver->pos();
    face_point += receiver->vel();

    // if receiver far from ball & in front field (x<35), shift target slightly forward to see earlier
    // 中文：若接球者离球较远且处于前场（x<35），略微前移目标点以提前看清
    if ( receiver->distFromBall() > 5.0
         && receiver->pos().x < 35.0 )
    {
        face_point.x += 3.0;
    }

    // Compute next-cycle predicted position, body angle, and view half-width
    // 中文：计算下一周期自身的预测位置、身体朝向与视角半宽
    const Vector2D next_pos = agent->effector().queuedNextMyPos();
    const AngleDeg next_body = agent->effector().queuedNextMyBody();
    const double next_view_half_width = agent->effector().queuedNextViewWidth().width() * 0.5;

    // Angle of target point relative to body
    // 中文：目标点相对身体的角度
    AngleDeg rel_angle = ( face_point - next_pos ).th() - next_body;

    // if target beyond 'neck range + view half-width - margin', cannot see, give up
    // 中文：若目标点超出“脖子可转动范围 + 视角半宽 - 余量”，则无法看到，放弃
    if ( rel_angle.abs() > ServerParam::i().maxNeckAngle() + next_view_half_width - 5.0 )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (duTurnToReceiver) receiver[%d] cannot face to face_point=(%.2f %.2f)",
                      receiver->unum(),
                      face_point.x, face_point.y );
        return false;
    }

    dlog.addText( Logger::TEAM,
                  __FILE__": (doTurnToReceiver) receiver[%d] face_point=(%.2f %.2f)",
                  receiver->unum(),
                  face_point.x, face_point.y );

    agent->debugClient().setTarget( receiver->unum() );
    agent->debugClient().addMessage( "InterceptNeck:toReceiver%d",
                                     receiver->unum() );
    agent->debugClient().addLine( wm.self().pos(), face_point );
    agent->debugClient().addCircle( face_point, 3.0 );

    // Turn head toward receiver's predicted position
    // 中文：执行转头，看向接球者预测位置
    Neck_TurnToPoint( face_point ).execute( agent );

    return true;
}

/*-------------------------------------------------------------------*/
/*!
  \brief 克隆自身（深拷贝默认视角/视线动作）。
  \return 新建的 Neck_DefaultInterceptNeck 副本指针。
 */
NeckAction *
Neck_DefaultInterceptNeck::clone() const
{
    return new Neck_DefaultInterceptNeck( M_chain_graph,
                                          ( M_default_view_act
                                            ? M_default_view_act->clone()
                                            : static_cast< ViewAction * >( 0 ) ),
                                          ( M_default_neck_act
                                            ? M_default_neck_act->clone()
                                            : static_cast< NeckAction * >( 0 ) ) );
}
