// -*-c++-*-

/*!
  \file neck_offensive_intercept_neck.cpp
  \brief 进攻型截球场景下的转头（视线）行为 源文件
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
 * 文件：neck_offensive_intercept_neck.cpp
 * 作用：实现“进攻型截球”场景下的转头/视线（neck）行为。
 * 所属子系统：neck_*（视线/转头行为），位于进攻截球的决策协调层。
 * 关键类/函数：Neck_OffensiveInterceptNeck（继承 rcsc::NeckAction）。
 *   - execute()：每周期根据截球表、球的安全性与可见性，选择视角与视线目标。
 *   - doTurnNeckToShootPoint()：若本周期存在射门机会，则把视线对准射门点。
 * 关键设计点：去中心化，所有信息来自本地 WorldModel（agent->world()）与
 *   本地 effector 的队列预测（queuedNext*）；并结合 ShootGenerator（允许使用的
 *   单例）生成射门候选。根据 self/opp 到达球的周期差，动态选择宽/常/同步视角
 *   以及“看球/看守门员/看队友/看射门点”等视线动作。
 */

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "neck_offensive_intercept_neck.h"

#include "shoot_generator.h"

#include <rcsc/common/logger.h>
#include <rcsc/common/server_param.h>
#include <rcsc/player/player_agent.h>
#include <rcsc/player/intercept_table.h>

#include <rcsc/action/neck_turn_to_ball.h>
#include <rcsc/action/neck_turn_to_ball_and_player.h>
#include <rcsc/action/neck_turn_to_ball_or_scan.h>
#include <rcsc/action/neck_turn_to_goalie_or_scan.h>
#include <rcsc/action/neck_turn_to_low_conf_teammate.h>
#include <rcsc/action/neck_turn_to_point.h>
#include <rcsc/action/view_wide.h>
#include <rcsc/action/view_normal.h>
#include <rcsc/action/view_synch.h>

#include "neck_default_intercept_neck.h"

using namespace rcsc;

/*-------------------------------------------------------------------*/
/*!
  \brief 进攻型截球场景下，每周期选择视角（view）与视线（neck）目标。
  \param agent 指向球员 Agent 自身的指针。
  \return 恒返回 true（总是执行了某种视线动作）。
 */
bool
Neck_OffensiveInterceptNeck::execute( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();

    // if opponent can kick ball, view ball & that opponent to track threat
    // 中文：若对手可踢球，则同时看球与该对手，掌握威胁
    if ( wm.existKickableOpponent() )
    {
        const PlayerObject * opp = wm.interceptTable()->fastestOpponent();
        if ( opp )
        {
            Neck_TurnToBallAndPlayer( opp ).execute( agent );
            dlog.addText( Logger::TEAM,
                          __FILE__": ball and player" );
            return true;
        }
    }

    // Get shortest cycles for our side and opponents to reach ball from local intercept table
    // 中文：取本地截球表中我方与对手到达球的最短周期
    const int self_min = wm.interceptTable()->selfReachCycle();
    //const int mate_min = wm.interceptTable()->teammateReachCycle();
    const int opp_min = wm.interceptTable()->opponentReachCycle();

    // Get queued view width for next cycle
    // 中文：取下一周期已排队的视角宽度
    const ViewWidth next_view_width = agent->effector().queuedNextViewWidth();

    // ball_safety: whether the ball is safe (won't be immediately taken by opponent); ball_in_visible: whether the ball is in view
    // 中文：ball_safety：球是否安全（不会被对手立即抢走）；ball_in_visible：球是否在视野内
    bool ball_safety = true;
    bool ball_in_visible = false;

    const Vector2D next_self_pos = agent->effector().queuedNextMyPos();
    const Vector2D next_ball_pos = agent->effector().queuedNextBallPos();

    // if this cycle predicts 'I am within ball visible distance', ball is visible
    // 中文：若本周期预判“我已在球的可见距离内”，则球可见
    if ( next_self_pos.dist( next_ball_pos ) < ServerParam::i().visibleDistance() - 0.5 )
    {
        ball_in_visible = true;

        // if opponent reaches ball within 1 cycle, ball unsafe & unreliable
        // 中文：若对手 1 周期内即可到球，则球不安全且不可靠
        if ( opp_min <= 1 )
        {
            ball_safety = false;
            ball_in_visible = false;
        }
        else
        {
            // Otherwise check whether the nearest opponent can win the ball at the 10-cycle predicted position
            // 中文：否则检查最近对手能否在 10 周期预判位置处抢到球
            const PlayerObject * nearest_opp = wm.getOpponentNearestTo( next_ball_pos,
                                                                        10,
                                                                        NULL );
            if ( nearest_opp
                 && next_ball_pos.dist( nearest_opp->pos() + nearest_opp->vel() )
                 < nearest_opp->playerTypePtr()->kickableArea() + 0.3 )
            {
                ball_safety = false;
                ball_in_visible = false;
            }
        }
    }

    // Compute next-cycle ball angle relative to body, and its diff from max neck turn
    // 中文：计算下一周期球相对身体的角度，及其与脖子最大转角之差
    AngleDeg ball_angle = agent->effector().queuedNextAngleFromBody( next_ball_pos );
    double angle_diff = ball_angle.abs() - ServerParam::i().maxNeckAngle();

    ViewAction * view = static_cast< ViewAction * >( 0 );

    // Predict ball velocity 5 cycles ahead (near 0 => ball stops, controllable).
    // 中文：预判 5 周期后球的速度（若接近 0，说明球将很快停下可被控）
    const double trap_ball_speed = wm.ball().vel().r() * std::pow( ServerParam::i().ballDecay(), 5 );

    // When self reaches ball in 4 cycles, opponent >= 3 cycles, and ball just seen/will stop -> use wide view to see whole field
    // 中文：当自己 4 周期到球、对手至少 3 周期，且球刚被看到/将停下 → 用宽视角看清全场
    if ( self_min == 4 && opp_min >= 3 )
    {
        if ( wm.ball().seenPosCount() == 0
             || trap_ball_speed < wm.self().playerType().kickableArea() )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": set wide. trap_ball_speed=%.3f",
                          trap_ball_speed );
            view = new View_Wide();
        }
    }

    // When self reaches ball in 3 cycles, opponent >= 2 cycles, and ball just seen/will stop -> use normal view
    // 中文：当自己 3 周期到球、对手至少 2 周期，且球刚被看到/将停下 → 用常视角
    if ( ! view
         && self_min == 3 && opp_min >= 2 )
    {
        if ( wm.ball().seenPosCount() <= 1
             || trap_ball_speed < wm.self().playerType().kickableArea() )
        {
            view = new View_Normal();
            dlog.addText( Logger::TEAM,
                          __FILE__": set normal. trap_ball_speed=%.3f",
                          trap_ball_speed );
        }
    }

    // Ball not in view and angle exceeds normal view half-width margin -> check ball with wide view
    // 中文：球不在视野内且角度超出常视角半宽余量 → 用宽视角检查球
    if ( ! view
         && ! ball_in_visible
         && self_min >= 4
         && angle_diff > ViewWidth::width( ViewWidth::NORMAL ) * 0.5 - 3.0 )
    {
        view = new View_Wide();
        dlog.addText( Logger::TEAM,
                      __FILE__": set wide for ball check" );
    }

    // Ball not in view and angle exceeds narrow view half-width margin -> check ball with normal view
    // 中文：球不在视野内且角度超出窄视角半宽余量 → 用常视角检查球
    if ( ! view
         && ! ball_in_visible
         && self_min >= 3
         && angle_diff > ViewWidth::width( ViewWidth::NARROW ) * 0.5 - 3.0 )
    {
        view = new View_Normal();
        dlog.addText( Logger::TEAM,
                      __FILE__": set normal for ball check" );
    }

    // Fallback: choose normal/narrow/synch view based on cycles to ball
    // 中文：兜底：根据到球周期数选择常/窄/同步视角
    if ( ! view )
    {
        if ( self_min > 15 )
        {
            view = new View_Normal();
            dlog.addText( Logger::TEAM,
                          __FILE__": set wide (2)" );
        }
        else if ( self_min > 10 )
        {
            view = new View_Normal();
            dlog.addText( Logger::TEAM,
                          __FILE__": set normal (2)" );
        }
        else if ( self_min <= 6 )
        {
            view = new View_Synch();
            dlog.addText( Logger::TEAM,
                          __FILE__": set synch" );
        }
    }

    // if shoot chance this cycle, aim view at shoot point & finish
    // 中文：若本周期存在射门机会，则把视线对准射门点并结束
    if ( doTurnNeckToShootPoint( agent ) )
    {
        return true;
    }

    // self reaches ball in 5 cycles & ball fast (loss risk) -> force view ball
    // 中文：自己 5 周期到球且球速较快（失控风险）→ 强制看球
    if ( self_min == 5
         && trap_ball_speed > wm.self().playerType().kickableArea() * 1.7 )
    {
        agent->debugClient().addMessage( "OffenseNeck:ForceBall" );
        dlog.addText( Logger::TEAM,
                      __FILE__": look ball" );
        Neck_DefaultInterceptNeck( view,
                                   new Neck_TurnToBall() ).execute( agent );
    }
    // Ball near opponent penalty area, and visible or safe -> watch GK or scan
    // 中文：球已进入前场禁区附近，且可见或安全 → 看守门员或扫描
    else if ( next_ball_pos.x > 34.0
              && next_ball_pos.absY() < 17.0
              && ( ball_in_visible
                   || ( wm.ball().posCount() <= 1
                        && ball_safety ) )
              )
    {
        int count_thr = 0;

        // if ball very near opponent goal sides, force watch GK (count_thr=-1 = unlimited scans)
        // 中文：若球极靠近对方球门两侧，则强制看守门员（count_thr=-1 表示不限制扫描次数）
        if ( ServerParam::i().theirTeamGoalPos().dist( next_ball_pos ) < 13.0
             && next_ball_pos.x > ServerParam::i().pitchHalfLength() - 7.0
             && next_ball_pos.absY() > ServerParam::i().goalHalfWidth() + 3.0 )
        {
            count_thr = -1;
        }

        agent->debugClient().addMessage( "OffenseNeck:Goalie" );
        dlog.addText( Logger::TEAM,
                      __FILE__": default neck: goalie or scan. count_thr=%d",
                      count_thr );

        Neck_DefaultInterceptNeck( view,
                                   new Neck_TurnToGoalieOrScan( count_thr ) ).execute( agent );

    }
    //else if ( ball_in_visible )
    // Ball visibility unknown but ball just seen (posCount<=1) -> look at low-confidence teammate to confirm position
    // 中文：球可见性未知但球刚被看到（posCount<=1）→ 看低置信度队友以确认其位置
    else if ( wm.ball().posCount() <= 1 )
    {
        agent->debugClient().addMessage( "OffenseNeck:Teammate" );
        dlog.addText( Logger::TEAM,
                      __FILE__": default neck: low conf teammate" );
        Neck_DefaultInterceptNeck( view,
                                   new Neck_TurnToLowConfTeammate() ).execute( agent );
    }
    // TODO:
    // else if ( self_min == 5 && can_look_ball_with_current_view )
    //    Neck_DefaultInterceptNeck( view, new Neck_TurnToBall() ).execute();
    //
    // Otherwise: look at ball or scan the field
    // 中文：其他情况：看球或扫描全场
    else
    {
        agent->debugClient().addMessage( "OffenseNeck:Ball" );
        dlog.addText( Logger::TEAM,
                      __FILE__": default neck: ball or scan" );
        int count_thr = 0;
        // if ball seen often recently & current wide/normal view, force scan (count_thr=-1)
        // 中文：若近期多次看到球且当前为宽/常视角，则强制扫描（count_thr=-1）
        if ( self_min <= 5
             && wm.ball().seenPosCount() >= 2
             && ( next_view_width == ViewWidth::WIDE
                  || next_view_width == ViewWidth::NORMAL
                  || wm.ball().seenVelCount() >= 2 ) )
        {
            count_thr = -1;
        }

        Neck_DefaultInterceptNeck( view,
                                   new Neck_TurnToBallOrScan( count_thr ) ).execute( agent );
    }

    return true;
}

/*-------------------------------------------------------------------*/
/*!
  \brief 若存在射门机会，则把视线对准最优射门点。
  \param agent 指向球员 Agent 自身的指针。
  \return 成功转向射门点返回 true；否则返回 false（交由默认视线逻辑）。
 */
bool
Neck_OffensiveInterceptNeck::doTurnNeckToShootPoint( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();
    const int self_min = wm.interceptTable()->selfReachCycle();

    if ( self_min > 1 )
    {
        return false;
    }

    const ShootGenerator::Container & cont = ShootGenerator::instance().courses( wm );

    if ( cont.empty() )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": empty shoot candidate" );
        return false;
    }

    ShootGenerator::Container::const_iterator best_shoot
        = std::min_element( cont.begin(),
                            cont.end(),
                            ShootGenerator::ScoreCmp() );

    if ( best_shoot == cont.end() )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": no best shoot?" );
        return false;
    }

    const double angle_buf = 10.0;
    // empirical constant (magic number): view tolerance angle
    // 中文：经验常数（魔法数字）：视线容错角度

    if ( ! agent->effector().queuedNextCanSeeWithTurnNeck( best_shoot->target_point_,
                                                           angle_buf ) )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": cannot look the shoot point(%.2f %.2f)",
                      best_shoot->target_point_.x,
                      best_shoot->target_point_.y );
        return false;
    }

    if ( wm.seeTime() == wm.time() )
    {
        double current_width = wm.self().viewWidth().width();
        AngleDeg target_angle = ( best_shoot->target_point_ - wm.self().pos() ).th();
        double angle_diff = ( target_angle - wm.self().face() ).abs();

        if ( angle_diff < current_width*0.5 - angle_buf )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": already seen. width=%.1f, diff=%.1f. shoot point(%.2f %.2f)",
                          current_width,
                          angle_diff,
                          best_shoot->target_point_.x,
                          best_shoot->target_point_.y );
            return false;
        }
    }

    dlog.addText( Logger::TEAM,
                  __FILE__": turn_neck to the shoot point(%.2f %.2f)",
                  best_shoot->target_point_.x,
                  best_shoot->target_point_.y );
    agent->debugClient().addMessage( "OffenseNeck:Shoot" );

    Neck_TurnToPoint( best_shoot->target_point_ ).execute( agent );

    return true;
}
