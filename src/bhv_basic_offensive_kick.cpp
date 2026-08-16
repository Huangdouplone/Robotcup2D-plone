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
 * 文件：bhv_basic_offensive_kick.cpp
 * 作用：实现 Bhv_BasicOffensiveKick 进攻基础踢球行为——我方持球时决定
 *       如何出球（传球 / 带球突破 / 清球 / 护球）。
 * 所属子系统：行为层（behavior）。
 * 关键类/函数：Bhv_BasicOffensiveKick::execute() 主入口；静态辅助函数
 *             sendPassMessage() 负责在 Body_Pass 执行后向队友广播来球信息。
 * 关键设计点：① 所有信息来源于本地 WorldModel（wm），严禁全知全局单例；
 *            ② 优先信任 ActionChainHolder 中融合了后续动作（传→射等）的
 *            整条链评估，再回退到 Body_Pass::get_best_pass() 单步评估；
 *            ③ 通过 PassMessage 实现去中心化的队友间传球意图通知。
 */

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "bhv_basic_offensive_kick.h"

#include "action_chain_holder.h"
#include "action_chain_graph.h"
#include "action_state_pair.h"
#include "cooperative_action.h"

#include <rcsc/action/body_advance_ball.h>
#include <rcsc/action/body_clear_ball.h>
#include <rcsc/action/body_dribble.h>
#include <rcsc/action/body_hold_ball.h>
#include <rcsc/action/body_pass.h>
#include <rcsc/action/neck_scan_field.h>
#include <rcsc/action/neck_turn_to_low_conf_teammate.h>

#include <rcsc/player/player_agent.h>
#include <rcsc/player/debug_client.h>
#include <rcsc/player/say_message_builder.h>

#include <rcsc/common/logger.h>
#include <rcsc/common/server_param.h>
#include <rcsc/geom/sector_2d.h>

using namespace rcsc;

/*-------------------------------------------------------------------*/
/*!
  \brief 在 Body_Pass() 执行后，向接球队友发送 PassMessage。
  先调用 Body_Pass::get_best_pass() 确定接球队员号码（receiver_unum）与
  球速，再将该传球意图入队，使队友提前知晓来球。
*/
static
void
sendPassMessage( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();

    Vector2D pass_tgt;
    double pass_speed = 0.0;
    int receiver_unum = 0;

    if ( ! Body_Pass::get_best_pass( wm, &pass_tgt, &pass_speed, &receiver_unum )
         || receiver_unum <= 0 )
    {
        return;
    }

    // Compute ball speed: prefer next-cycle ball speed from action queue, else estimate from pass direction
    // 中文：计算球速：优先取动作队列中下一周期的球速，否则根据传球方向估算
    Vector2D ball_vel = agent->effector().queuedNextBallVel();
    if ( ball_vel.r() < 0.01 )
    {
        Vector2D kick_dir = pass_tgt - wm.ball().pos();
        if ( kick_dir.r() > 0.1 )
        {
            double speed = std::min( pass_speed, ServerParam::i().ballSpeedMax() );
            ball_vel = kick_dir.setLengthVector( speed );
        }
    }

    agent->addSayMessage( new PassMessage( receiver_unum,
                                           pass_tgt,
                                           agent->effector().queuedNextBallPos(),
                                           ball_vel ) );

    dlog.addText( Logger::TEAM,
                  __FILE__": (sendPassMessage) pass to unum=%d at (%.1f, %.1f) speed=%.2f",
                  receiver_unum, pass_tgt.x, pass_tgt.y, pass_speed );
}

/*-------------------------------------------------------------------*/
/*
 * 功能：Bhv_BasicOffensiveKick 的主入口，基于本地 wm 决定持球时的出球方式。
 * 参数 agent：指向球员自身智能体的指针。
 * 返回值：true 表示已执行（或已尝试）某个出球动作。
 * 关键步骤：
 *   1) 从本地 wm 获取最近对手的距离/位置；
 *   2) 优先采用 ActionChainHolder 整条链评估得到的最佳传球点（并校验传球
 *      点附近 4m 内无对手），否则回退到 Body_Pass::get_best_pass() 单步评估；
 *   3) 按对手距离依次尝试：朝身体方向带球突破、快速/慢速带球向前进攻；
 *   4) 后卫（2~5 号）被逼抢且在本方半场时果断清球，前场则尝试传球；
 *   5) 其余情况低速带球、护球，最后兜底将球向前推进。
 */
bool
Bhv_BasicOffensiveKick::execute( PlayerAgent * agent )
{
    dlog.addText( Logger::TEAM,
                  __FILE__": Bhv_BasicOffensiveKick" );

    const WorldModel & wm = agent->world();

    const PlayerPtrCont & opps = wm.opponentsFromSelf();
    const PlayerObject * nearest_opp
        = ( opps.empty()
            ? static_cast< PlayerObject * >( 0 )
            : opps.front() );
    const double nearest_opp_dist = ( nearest_opp
                                      ? nearest_opp->distFromSelf()
                                      : 1000.0 );
    const Vector2D nearest_opp_pos = ( nearest_opp
                                       ? nearest_opp->pos()
                                       : Vector2D( -1000.0, 0.0 ) );

    Vector2D pass_point;

    //
    // Integrate: first check if ActionChainHolder's best chain contains a pass,
    // 中文：整合：先检查 ActionChainHolder 最佳动作链中是否包含一次传球（Pass），
    // i.e. whether a pass exists in the best action-chain sequence. When evaluating passes this chain will
    // 中文：即最佳动作链序列里是否存在传球。该链评估传球时会
    // consider follow-up actions (e.g. pass->shoot), thus higher than Body_Pass's
    // 中文：考虑后续动作（如 传→射），因而比 Body_Pass 的
    // Single-step evaluation (get_best_pass) is more global.
    // 中文：单步评估（get_best_pass）更具全局性。
    //
    // if chain includes pass, trust its evaluation and directly
    // 中文：若链中包含传球，则信任其评估并直接
    // Execute Body_Pass(); if it fails or no pass in chain,
    // 中文：执行 Body_Pass()；若其失败或链中无传球，
    // Then fall back to the original get_best_pass() logic.
    // 中文：则回退到原有的 get_best_pass() 逻辑。
    //
    {
        bool chain_has_pass = false;
        const std::vector< ActionStatePair > & chain =
            ActionChainHolder::instance().graph().getAllChain();

        for ( size_t i = 0; i < chain.size(); ++i )
        {
            if ( chain[i].action().category() == CooperativeAction::Pass )
            {
                chain_has_pass = true;
                pass_point = chain[i].action().targetPoint();
                break;
            }
        }

        if ( chain_has_pass
             && pass_point.x > wm.self().pos().x - 1.0 )
        {
            // Verify chain's recommended pass target is safe.
            // Fix: was 4.0m — receivers are almost always marked inside 4m, so
            // this vetoed most forward passes and forced hold/dribble. 2.0m
            // only rejects genuinely lost causes; the chain itself already
            // evaluated interception risk.
            // 中文：校验整条链推荐的传球目标是否安全。
            // 修复：原 4m —— 接球者几乎总在 4m 内被盯防，该门槛否决了大多数
            // 前向传球、逼球队过度护球带球。2m 只拒真正没救的传球；
            // 链本身已评估过被截风险。
            bool safety = true;
            const PlayerPtrCont::const_iterator opps_end = opps.end();
            for ( PlayerPtrCont::const_iterator it = opps.begin();
                  it != opps_end;
                  ++it )
            {
                if ( (*it)->pos().dist( pass_point ) < 2.0 )
                {
                    safety = false;
                    break;
                }
            }

            if ( safety )
            {
                dlog.addText( Logger::TEAM,
                              __FILE__": (execute) chain-recommended pass to (%.1f, %.1f)",
                              pass_point.x, pass_point.y );
                agent->debugClient().addMessage( "OffKickChainPass" );
                agent->debugClient().setTarget( pass_point );
                Body_Pass().execute( agent );
                sendPassMessage( agent );
                agent->setNeckAction( new Neck_TurnToLowConfTeammate() );
                return true;
            }
        }
    }

    //
    // Fallback: use Body_Pass::get_best_pass() for single-step pass evaluation
    // 中文：兜底：使用 Body_Pass::get_best_pass() 进行单步传球评估
    //
    if ( Body_Pass::get_best_pass( wm, &pass_point, NULL, NULL ) )
    {
        if ( pass_point.x > wm.self().pos().x - 1.0 )
        {
            // Fix: same 4m problem as above; relaxed to 2.5m and added the
            // missing break (the loop kept scanning after safety was decided).
            // 中文：修复：同上面的 4m 问题，放宽到 2.5m，并补上缺失的 break
            bool safety = true;
            const PlayerPtrCont::const_iterator opps_end = opps.end();
            for ( PlayerPtrCont::const_iterator it = opps.begin();
                  it != opps_end;
                  ++it )
            {
                if ( (*it)->pos().dist( pass_point ) < 2.5 )
                {
                    safety = false;
                    break;
                }
            }

            if ( safety )
            {
                dlog.addText( Logger::TEAM,
                              __FILE__": (execute) do best pass" );
                agent->debugClient().addMessage( "OffKickPass(1)" );
                Body_Pass().execute( agent );
                sendPassMessage( agent );
                agent->setNeckAction( new Neck_TurnToLowConfTeammate() );
                return true;
            }
        }
    }

    if ( nearest_opp_dist < 7.0 )
    {
        if ( Body_Pass().execute( agent ) )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": (execute) do best pass" );
            agent->debugClient().addMessage( "OffKickPass(2)" );
            sendPassMessage( agent );
            agent->setNeckAction( new Neck_TurnToLowConfTeammate() );
            return true;
        }
    }

    // Dribble toward body direction to break through
    // 中文：朝身体方向带球突破
    if ( nearest_opp_dist < 5.0
         && nearest_opp_dist > ( ServerParam::i().tackleDist()
                                 + ServerParam::i().defaultPlayerSpeedMax() * 1.5 )
         && wm.self().body().abs() < 70.0 )
    {
        const Vector2D body_dir_drib_target
            = wm.self().pos()
            + Vector2D::polar2vector(5.0, wm.self().body());

        int max_dir_count = 0;
        wm.dirRangeCount( wm.self().body(), 20.0, &max_dir_count, NULL, NULL );

        if ( body_dir_drib_target.x < ServerParam::i().pitchHalfLength() - 1.0
             && body_dir_drib_target.absY() < ServerParam::i().pitchHalfWidth() - 1.0
             && max_dir_count < 3
             )
        {
            // Check opponent
            // 中文：检查对手
            // within 10m, sector +/-30 degrees
            // 中文：10m 范围内，扇区 ±30 度
            const Sector2D sector( wm.self().pos(),
                                   0.5, 10.0,
                                   wm.self().body() - 30.0,
                                   wm.self().body() + 30.0 );
            // Opponent check (including GK)
            // 中文：对手检查（含门将）
            if ( ! wm.existOpponentIn( sector, 10, true ) )
            {
                dlog.addText( Logger::TEAM,
                              __FILE__": (execute) dribble to my body dir" );
                agent->debugClient().addMessage( "OffKickDrib(1)" );
                Body_Dribble( body_dir_drib_target,
                              1.0,
                              ServerParam::i().maxDashPower(),
                              2
                              ).execute( agent );
                agent->setNeckAction( new Neck_TurnToLowConfTeammate() );
                return true;
            }
        }
    }

    Vector2D drib_target( 50.0, wm.self().pos().absY() );
    if ( drib_target.y < 20.0 ) drib_target.y = 20.0;
    if ( drib_target.y > 29.0 ) drib_target.y = 27.0;
    if ( wm.self().pos().y < 0.0 ) drib_target.y *= -1.0;
    const AngleDeg drib_angle = ( drib_target - wm.self().pos() ).th();

    // Opponent is behind me
    // 中文：对手在我身后
    if ( nearest_opp_pos.x < wm.self().pos().x + 1.0 )
    {
        // Check opponent
        // 中文：检查对手
        // 15m, +-30 degree
        const Sector2D sector( wm.self().pos(),
                               0.5, 15.0,
                               drib_angle - 30.0,
                               drib_angle + 30.0 );
        // Opponent check (including GK)
        // 中文：对手检查（含门将）
        if ( ! wm.existOpponentIn( sector, 10, true ) )
        {
            const int max_dash_step
                = wm.self().playerType()
                .cyclesToReachDistance( wm.self().pos().dist( drib_target ) );
            if ( wm.self().pos().x > 35.0 )
            {
                drib_target.y *= ( 10.0 / drib_target.absY() );
            }

            dlog.addText( Logger::TEAM,
                          __FILE__": (execute) fast dribble to (%.1f, %.1f) max_step=%d",
                          drib_target.x, drib_target.y,
                          max_dash_step );
            agent->debugClient().addMessage( "OffKickDrib(2)" );
            Body_Dribble( drib_target,
                          1.0,
                          ServerParam::i().maxDashPower(),
                          std::min( 5, max_dash_step )
                          ).execute( agent );
        }
        else
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": (execute) slow dribble to (%.1f, %.1f)",
                          drib_target.x, drib_target.y );
            agent->debugClient().addMessage( "OffKickDrib(3)" );
            Body_Dribble( drib_target,
                          1.0,
                          ServerParam::i().maxDashPower(),
                          2
                          ).execute( agent );

        }
        agent->setNeckAction( new Neck_TurnToLowConfTeammate() );
        return true;
    }

    // Opponent far from me
    // 中文：对手离我较远
    if ( nearest_opp_dist > 5.0 )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": opp far. dribble(%.1f, %.1f)",
                      drib_target.x, drib_target.y );
        agent->debugClient().addMessage( "OffKickDrib(4)" );
        Body_Dribble( drib_target,
                      1.0,
                      ServerParam::i().maxDashPower() * 0.4,
                      1
                      ).execute( agent );
        agent->setNeckAction( new Neck_TurnToLowConfTeammate() );
        return true;
    }

    // Opponent approaching
    // 中文：对手逼近

    // When defenders are surrounded, clear the ball decisively (don't hold and stall)
    // 中文：后卫被围时果断清球（不持球等死）
    // Execute only in own half—try passing in the attacking third
    // 中文：仅在本方半场执行——前场应尝试传球
    {
        const int self_unum = wm.self().unum();
        if ( self_unum >= 2 && self_unum <= 5
             && nearest_opp_dist < 3.5
             && wm.self().pos().x < 20.0 )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": (execute) defender under pressure, clear ball" );
            agent->debugClient().addMessage( "OffKickClear" );
            Body_ClearBall().execute( agent );
            agent->setNeckAction( new Neck_ScanField() );
            return true;
        }
    }

    // Can still pass directly
    // 中文：仍可直接传球
    if ( Body_Pass().execute( agent ) )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (execute) pass" );
        agent->debugClient().addMessage( "OffKickPass(3)" );
        sendPassMessage( agent );
        agent->setNeckAction( new Neck_TurnToLowConfTeammate() );
        return true;
    }

    // Opponent far from me
    // 中文：对手离我较远
    if ( nearest_opp_dist > 3.0 )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (execute) opp far. dribble(%f, %f)",
                      drib_target.x, drib_target.y );
        agent->debugClient().addMessage( "OffKickDrib(5)" );
        Body_Dribble( drib_target,
                      1.0,
                      ServerParam::i().maxDashPower() * 0.2,
                      1
                      ).execute( agent );
        agent->setNeckAction( new Neck_TurnToLowConfTeammate() );
        return true;
    }

    if ( nearest_opp_dist > 2.5 )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": hold" );
        agent->debugClient().addMessage( "OffKickHold" );
        Body_HoldBall().execute( agent );
        agent->setNeckAction( new Neck_TurnToLowConfTeammate() );
        return true;
    }

    {
        dlog.addText( Logger::TEAM,
                      __FILE__": clear" );
        agent->debugClient().addMessage( "OffKickAdvance" );
        Body_AdvanceBall().execute( agent );
        agent->setNeckAction( new Neck_ScanField() );
    }

    return true;

}
