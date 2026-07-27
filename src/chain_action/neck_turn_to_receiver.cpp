// -*-c++-*-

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
 * 文件：neck_turn_to_receiver.cpp
 * 所属子系统：chain_action（动作链决策系统）中的颈部(neck)动作
 * 作用：实现 Neck_TurnToReceiver，即"把脖子转向接球者"。当本队准备传球时，
 *       持球者的颈部视角应转向传球路线上的接球队友，确保能观察到接球者的状态。
 * 关键类：Neck_TurnToReceiver（持有动作链图 ActionChainGraph 的引用）
 * 关键设计点：
 *   1) 若本次动作会把球踢出（queuedNextBallKickable），则尝试把视角转向接球者；
 *      若在进攻区或边路附近则改为扫描全场(scan field)；否则转向低可信度队友。
 *   2) 若本动作不会踢球，则把视角转回球(Neck_TurnToBall)。
 *   3) executeImpl 通过预测自己与接球者/目标点的位置，计算一个介于接球者与
 *      目标点之间的"注视点"，保证接球者落在视野宽度内。
 */

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "neck_turn_to_receiver.h"

#include "action_chain_holder.h"
#include "action_chain_graph.h"

#include <rcsc/action/basic_actions.h>
#include <rcsc/action/neck_scan_field.h>
#include <rcsc/action/neck_turn_to_ball_or_scan.h>
#include <rcsc/action/neck_turn_to_low_conf_teammate.h>

#include <rcsc/player/player_agent.h>

#include <rcsc/common/logger.h>
#include <rcsc/common/server_param.h>

using namespace rcsc;

/*-------------------------------------------------------------------*/
/*!
 * 构造函数：构造 Neck_TurnToReceiver。
 * 参数：chain_graph - 当前动作链图（用于获取第一步传球动作及接球者信息）。
 */
Neck_TurnToReceiver::Neck_TurnToReceiver( const ActionChainGraph & chain_graph )
    : M_chain_graph( chain_graph )
{
}


/*-------------------------------------------------------------------*/
/*!
 * 功能：根据当前是否即将踢球，决定颈部的转向策略。
 * 参数：agent - 球员智能体
 * 返回：始终返回 true（一定会执行某种颈部动作）。
 * 关键步骤：
 *   1) 若 queuedNextBallKickable（下一步会踢球）：调用 executeImpl 尝试转向
 *      接球者；若失败且处于进攻区/边路则扫描全场，否则转向低可信度队友。
 *   2) 若不会踢球：直接把视角转向球(Neck_TurnToBall)。
 */
bool
Neck_TurnToReceiver::execute( PlayerAgent * agent )
{
    if ( agent->effector().queuedNextBallKickable() )
    {
        if ( executeImpl( agent ) )
        {

        }
        // 中文：合规化——"进攻三区或拉边"用 ServerParam/比例替代裸数字（35.0≈theirPenaltyAreaLineX()-1.0，20.0≈pitchHalfWidth()*0.59）
        else if ( agent->world().self().pos().x > ServerParam::i().theirPenaltyAreaLineX() - 1.0
                  || agent->world().self().pos().absY() > ServerParam::i().pitchHalfWidth() * 0.59 )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": Neck_TurnToReceiver. next kickable."
                          " attack or side area. scan field" );
            Neck_ScanField().execute( agent );
        }
        else
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": Neck_TurnToReceiver. next kickable. look low conf teammate" );
            Neck_TurnToLowConfTeammate().execute( agent );
        }
    }
    else
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": Neck_TurnToReceiver. look ball" );
        Neck_TurnToBall().execute( agent );
    }

    return true;
}

/*-------------------------------------------------------------------*/
/*!
 * 功能：实现"把视角转向接球者"的具体逻辑。
 * 参数：agent - 球员智能体
 * 返回：true 表示成功计算并设置了注视点；若为本方自传(self pass)则返回 false。
 * 关键步骤：
 *   1) 从动作链图取得第一步传球动作，并通过本地 wm 找到接球者(receiver)。
 *   2) 若接球者就是自己（自传），直接返回 false。
 *   3) 结合"下一步自身位置"和"接球者位置+速度"，计算接球者相对自身的角度。
 *   4) 在接球者与传球目标点之间取一个注视点，使接球者落在视野宽度内，
 *      最终用 Neck_TurnToPoint 把脖子转向该点。
 */
bool
Neck_TurnToReceiver::executeImpl( PlayerAgent * agent )
{
    dlog.addText( Logger::TEAM,
                  __FILE__": Neck_TurnToReceiver (executeImpl)" );

    const WorldModel & wm = agent->world();

    // Guard: action chain not yet computed (early cycles before kick-off).
    // 中文：护栏：动作链尚未计算 (开球前早期周期)
    // getFirstAction() would dereference end() on an empty M_result → SIGSEGV.
    // 中文：空链时 getFirstAction() 会解引用 end() → SIGSEGV。
    if ( M_chain_graph.getAllChain().empty() )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": Neck_TurnToReceiver: action chain empty, skip" );
        Neck_TurnToBall().execute( agent );
        return false;
    }

    const CooperativeAction & pass = M_chain_graph.getFirstAction();
    const AbstractPlayerObject * receiver = wm.ourPlayer( pass.targetPlayerUnum() );

    // Receiver may be NULL if targetPlayerUnum is Unum_Unknown (default empty chain action)
    // 中文：若 targetPlayerUnum 未设置，receiver 可能为 NULL
    if ( ! receiver )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": Neck_TurnToReceiver: NULL receiver" );
        Neck_TurnToBall().execute( agent );
        return false;
    }

    // if ( receiver->posCount() == 0 )
    // {
    //     dlog.addText( Logger::TEAM,
    //                         __FILE__": Neck_TurnToReceiver. current seen." );
    //     return false;
    // }

    if ( receiver->unum() == wm.self().unum() )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": Neck_TurnToReceiver. self pass." );
        return false;
    }

    const Vector2D next_self_pos = agent->effector().queuedNextMyPos();
    //const AngleDeg next_self_body = agent->effector().queuedNextMyBody();
    const double next_view_width = agent->effector().queuedNextViewWidth().width() * 0.5;

    const Vector2D receiver_pos = receiver->pos() + receiver->vel();
    const AngleDeg receiver_angle = ( receiver_pos - next_self_pos ).th();

    Vector2D face_point = ( receiver_pos + pass.targetPoint() ) * 0.5;
    AngleDeg face_angle = ( face_point - next_self_pos ).th();

    double rate = 0.5;
    while ( ( face_angle - receiver_angle ).abs() > next_view_width - 10.0 )
    {
        rate += 0.1;
        face_point
            = receiver_pos * rate
            + pass.targetPoint() * ( 1.0 - rate );
        face_angle = ( face_point - next_self_pos ).th();

        if ( rate > 0.999 )
        {
            break;
        }
    }

    dlog.addText( Logger::TEAM,
                  __FILE__": facePoint=(%.1f %.1f) faceAngle=%.1f",
                  face_point.x, face_point.y,
                  face_angle.degree() );
    agent->debugClient().addMessage( "NeckToReceiver%.0f",
                                     face_angle.degree() );
    Neck_TurnToPoint( face_point ).execute( agent );

    return true;
}
