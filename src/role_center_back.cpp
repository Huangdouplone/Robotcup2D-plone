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
 * 文件：role_center_back.cpp
 * 作用：实现中后卫（CenterBack）角色的每周期决策逻辑。
 * 子系统：决策分层中的"角色层"（role_*.cpp/h），隶属于 Plone（基于 HELIOS agent2d）去中心化架构。
 * 关键函数：
 *   - execute() —— 入口：可踢球则 doKick，否则 doMove。
 *   - doKick() —— 持球出球：chain action → 护球 → 基础进攻踢。
 *   - doMove() —— 无球防守跑位：战术角色评估、抢断、拦截、统一防线定位、
 *                 各战术角色（BALL_CHASER/PRESSER/COVER/MARK）偏移、
 *                 Voronoi 间距优化、阵型覆盖、边路逼抢与最终跑位。
 * 关键设计点：
 *   - 完全去中心化：仅通过 agent->world()（本地 WorldModel）读取球/对手/队友，
 *     严禁 Ball::i()/WorldModel::i() 等全知全局单例。
 *   - 所有定位均为"相对阵型位置的偏移(offset)"模型，并用角色最大偏移量钳制。
 */

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "role_center_back.h"

#include "bhv_chain_action.h"
#include "bhv_basic_offensive_kick.h"

#include "fm_params.h"
#include "tactical_context.h"
#include "tactical_helpers.h"
#include "voronoi_positioning.h"
#include "formation_coverage.h"
#include "bhv_basic_tackle.h"
#include "strategy.h"

#include "neck_offensive_intercept_neck.h"
#include "neck_default_intercept_neck.h"

#include <rcsc/player/player_agent.h>
#include <rcsc/player/debug_client.h>
#include <rcsc/player/intercept_table.h>

#include <rcsc/common/logger.h>
#include <rcsc/common/server_param.h>

#include <algorithm>

#include <rcsc/action/basic_actions.h>
#include <rcsc/action/body_go_to_point.h>
#include <rcsc/action/body_intercept.h>
#include <rcsc/action/body_hold_ball.h>
#include <rcsc/action/neck_turn_to_ball.h>
#include <rcsc/action/neck_turn_to_ball_or_scan.h>
#include <rcsc/action/neck_turn_to_low_conf_teammate.h>

using namespace rcsc;

const std::string RoleCenterBack::NAME( "CenterBack" );

/*-------------------------------------------------------------------*/
/*!
  \brief 角色自动注册：把 RoleCenterBack 注册到 SoccerRole 工厂（按 NAME 查找）
 */
namespace {
rcss::RegHolder role = SoccerRole::creators().autoReg( &RoleCenterBack::create,
                                                       RoleCenterBack::NAME );
}

/*-------------------------------------------------------------------*/
/*!
  \brief 每周期决策入口：可踢球则执行 doKick，否则执行 doMove
 */
bool
RoleCenterBack::execute( PlayerAgent * agent )
{
    bool kickable = agent->world().self().isKickable();
    if ( agent->world().existKickableTeammate()
         && ! agent->world().teammatesFromBall().empty()
         && agent->world().teammatesFromBall().front()->distFromBall()
         < agent->world().ball().distFromSelf() )
    {
        kickable = false;
    }

    if ( kickable )
    {
        doKick( agent );
    }
    else
    {
        doMove( agent );
    }

    return true;
}

/*-------------------------------------------------------------------*/
/*!
  \brief 持球出球（中后卫）：优先 chain action，其次护球，否则基础进攻踢
 */
void
RoleCenterBack::doKick( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();

    // 1) try chain action first (chain action planning; unified shoot/pass/dribble)
    // 中文：1) 优先尝试 chain action（链式动作规划，统一处理射门/传球/盘带）
    if ( Bhv_ChainAction().execute( agent ) )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (doKick) chain action" );
        agent->debugClient().addMessage( "CB_ChainAction" );
        return;
    }

    // 2) if nearest opponent very close (< 5m), hold ball (Body_HoldBall) to avoid being tackled
    // 中文：2) 若最近对手极近（< 5m），则护球（Body_HoldBall）避免被断
    if ( ! wm.opponentsFromBall().empty()
         && wm.opponentsFromBall().front()->distFromBall() < 5.0 )
    {
        if ( Body_HoldBall( true ).execute( agent ) )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": (doKick) hold ball (opp dist=%.1f)",
                          wm.opponentsFromBall().front()->distFromBall() );
            agent->debugClient().addMessage( "CB_HoldBall" );
            agent->setNeckAction( new Neck_TurnToBallOrScan() );
            return;
        }
    }

    // 3) default: basic offensive kick (clearance / passing out)
    // 中文：3) 默认：基础进攻踢（清球解围 / 传球出球）
    dlog.addText( Logger::TEAM,
                  __FILE__": (doKick) basic offensive kick" );
    agent->debugClient().addMessage( "CB_BasicOffKick" );
    Bhv_BasicOffensiveKick().execute( agent );
}

/*-------------------------------------------------------------------*/
/*!
  \brief 中后卫无球防守跑位（自定义防线定位）
 */
void
RoleCenterBack::doMove( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();
    const int self_unum = wm.self().unum();

    // === tactical role evaluation ===
    // 中文：=== 战术角色评估 ===
    const TacticalRole tactical_role = TacticalContext::instance().evaluate(
        wm, self_unum );
    agent->debugClient().addMessage( "CB_%s",
        TacticalContext::roleName( tactical_role ) );

    /*--------------------------------------------------------*/
    // 1) tackle: distance-based probability (v13 R1: removed v5.1 ">25m" guard)
    // 中文：1) 抢断：距离递进概率（v13 R1：移除 v5.1 ">25m" 守卫）
    // In penalty area (dist<16.5): require prob>=0.90 to avoid conceding penalties
    // 中文：禁区内(dist<16.5)：要求成功率>=0.90 防送点球
    {
        const double goal_dist = wm.ball().pos().dist( ServerParam::i().ourTeamGoalPos() );
        const double tackle_p = ( goal_dist < 16.5 ) ? 0.90 : fm::tackleProb( fm::POS_CB );
        if ( Bhv_BasicTackle( tackle_p, 70.0 ).execute( agent ) )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": (doMove) tackle" );
            return;
        }
    }

    /*--------------------------------------------------------*/
    // 2) intercept -- only if self can reach within <= 2 cycles,
    // 中文：2) 拦截 —— 仅当自己能在 <= 2 周期到达、
    // and the interception point is within 8m of the home position,
    // 中文：且拦截点在 home 位置 8m 内、
    // and the interception point is behind the ball (or near it), execute
    // 中文：且拦截点在球后方（或接近球）时执行
    const int self_min = wm.interceptTable()->selfReachCycle();
    const Vector2D home_pos = Strategy::i().getPosition( self_unum );
    const Vector2D ball_pos = wm.ball().pos();

    // === v12.5 D-e: PREEMPTIVE SHOT BLOCK ===
    // 中文：=== v12.5 D-e: 预判封堵 ===
    // When opponent holds ball facing our goal within 28m, rush to block shooting lane
    // 中文：对手持球面向球门、距门 <28m 时，冲向射门线路封堵
    if ( wm.existKickableOpponent()
         && ball_pos.x < -20.0
         && ball_pos.dist( ServerParam::i().ourTeamGoalPos() ) < 28.0 )
    {
        const AbstractPlayerObject * opp = wm.interceptTable()->fastestOpponent();
        if ( opp && opp->pos().isValid() )
        {
            const Vector2D our_goal = ServerParam::i().ourTeamGoalPos();
            const Vector2D opp_to_goal = our_goal - opp->pos();
            const double opp_goal_dist = opp_to_goal.r();
            const double opp_body = opp->body().degree();
            const double goal_dir = opp_to_goal.th().degree();
            const double angle_diff = std::fabs( AngleDeg::normalize_angle( opp_body - goal_dir ) );

            if ( angle_diff < 60.0 && opp_goal_dist < 28.0 && opp_goal_dist > 1.0 )
            {
                const Vector2D block_pos = opp->pos()
                    + ( opp_to_goal / opp_goal_dist ) * 2.0;
                if ( wm.self().pos().dist( block_pos ) < 12.0 )
                {
                    dlog.addText( Logger::TEAM,
                                  __FILE__": (doMove) SHOT_BLOCK_PREEMPT opp#%d dist=%.1f",
                                  opp->unum(), opp_goal_dist );
                    agent->debugClient().addMessage( "CB_BlockShot" );
                    Body_GoToPoint( block_pos, 0.5,
                                    ServerParam::i().maxDashPower() ).execute( agent );
                    agent->setNeckAction( new Neck_TurnToBall() );
                    return;
                }
            }
        }
    }

    // === EMERGENCY SHOT INTERCEPT (v5.1+) ===
    // 中文：=== 紧急射门拦截 (v5.1+) ===
    // When ball is in fast flight toward our goal, ALL defenders must attempt intercept
    // regardless of tactical role. This is the highest priority defensive action.
    // 中文：当球快速飞向我方球门时，所有后卫必须尝试拦截，无论战术角色。最高优先级防守动作。
    {
        const Vector2D ball_vel = wm.ball().vel();
        const Vector2D our_goal = ServerParam::i().ourTeamGoalPos();
        const Vector2D ball_to_goal = our_goal - ball_pos;
        const double dist_ball_goal = ball_to_goal.r();
        const double ball_speed = ball_vel.r();
        const double cos_angle = ( ball_speed > 0.1 && dist_ball_goal > 0.1 )
            ? ball_vel.innerProduct( ball_to_goal ) / ( ball_speed * dist_ball_goal )
            : 0.0;

        // Shot detected: fast ball heading toward goal within 35m
        // 中文：检测到射门: 快速球飞向球门且距门 35m 内
        if ( ball_speed > 1.5
             && cos_angle > 0.3
             && dist_ball_goal < 35.0
             && ! wm.existKickableTeammate()
             && self_min <= 15 )
             // v12.5 D-f: was 10. Relaxed to 15 for more intercept attempts.
             // 中文：v12.5 D-f: 原 10。放宽到 15 增加拦截尝试。
        {
            const Vector2D intercept_est = wm.ball().inertiaPoint( self_min );
            // Don't intercept deep in our penalty area (let GK handle)
            // 中文：不在禁区深处拦截（交给门将处理）
            const bool deep_in_box = ( intercept_est.x < -42.0
                                       && std::fabs( intercept_est.y ) < 12.0 );
            if ( ! deep_in_box )
            {
                dlog.addText( Logger::TEAM,
                              __FILE__": (doMove) SHOT_BLOCK: self_min=%d int=(%.1f,%.1f) spd=%.1f",
                              self_min, intercept_est.x, intercept_est.y, ball_speed );
                agent->debugClient().addMessage( "CB_ShotBlock" );
                Body_Intercept().execute( agent );
                agent->setNeckAction( new Neck_TurnToBall() );
                return;
            }
        }
    }

    // === BALL_CHASER: intercept with position limit (v14 FIX-A2) ===
    // 中文：=== BALL_CHASER: 带位置限制的拦截 (v14 FIX-A2) ===
    // v14: Added intercept_est.x < -15.0 to prevent CB chasing past midfield
    // 中文：v14: 新增 intercept_est.x < -15.0 防止 CB 追过中场
    if ( tactical_role == TACTICAL_BALL_CHASER
         && ! wm.existKickableTeammate()
         && self_min <= 5
         && self_min <= wm.interceptTable()->teammateReachCycle() )
    {
        const Vector2D intercept_est = wm.ball().inertiaPoint( self_min );
        const Vector2D our_goal = ServerParam::i().ourTeamGoalPos();
        // Our penalty area: x < -36.5, |y| < 16.5
        // 中文：我方大禁区: x < -36.5, |y| < 16.5
        const bool in_our_box = ( intercept_est.x < -36.5
                                  && std::fabs( intercept_est.y ) < 16.5 );
        const bool goalie_closer = ( wm.self().pos().dist( intercept_est )
                                     > wm.self().pos().dist( our_goal ) * 0.3 + 5.0
                                     && intercept_est.x < -30.0 );
        // v14 FIX-A2: position limit — don't chase past x=-15
        // 中文：v14 FIX-A2: 位置限制 — 不追过 x=-15
        const bool past_midfield = ( intercept_est.x > -15.0 );

        if ( ( in_our_box && goalie_closer ) || past_midfield )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": (doMove) BALL_CHASER skip: %s",
                          past_midfield ? "past midfield" : "goalie handles" );
            // Do not return; continue with the offset positioning logic below
            // 中文：不 return，继续走下面的 offset 定位逻辑
        }
        else
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": (doMove) BALL_CHASER intercept self_min=%d",
                          self_min );
            agent->debugClient().addMessage( "CB_ChaseInt" );
            Body_Intercept().execute( agent );
            agent->setNeckAction( new Neck_OffensiveInterceptNeck() );
            return;
        }
    }

    // v14 FIX-A1: Tightened intercept — only in defensive third, within 15m of home
    // 中文：v14 FIX-A1: 收紧拦截 — 仅防守三区、距 home 15m 内
    if ( ! wm.existKickableTeammate()
         && self_min <= 3
         && self_min <= wm.interceptTable()->teammateReachCycle() + 1 )
    {
        const Vector2D intercept_est = wm.ball().inertiaPoint( self_min );

        // v14: Only intercept in defensive third (x < -25), not entire half
        // 中文：v14: 仅在防守三区（x < -25）拦截，不再覆盖整个半场
        const bool in_def_third = ( intercept_est.x < -25.0 );
        // v14: Tightened from 35m to 25m
        // 中文：v14: 从 35m 收紧到 25m
        const bool near_goal = ( intercept_est.dist( ServerParam::i().ourTeamGoalPos() ) < 25.0 );
        // v14: Must be within 15m of home position (prevent CB running from -35 to -5)
        // 中文：v14: 拦截点必须在 home 位置 15m 内（防止 CB 从 -35 冲到 -5）
        const bool near_home = ( intercept_est.dist( home_pos ) < 15.0 );

        if ( ( in_def_third || near_goal ) && near_home )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": (doMove) intercept threat ball self_min=%d int_pt=(%.1f,%.1f)",
                          self_min, intercept_est.x, intercept_est.y );
            agent->debugClient().addMessage( "CB_Intercept" );

            Body_Intercept().execute( agent );
            agent->setNeckAction( new Neck_OffensiveInterceptNeck() );
            return;
        }
    }

    /*--------------------------------------------------------*/
    // 3) unified defensive line positioning -- use tactical_helpers to align CB/SB/DM
    // 中文：3) 统一防线定位 — 使用 tactical_helpers 确保 CB/SB/DM 对齐
    //
    // All defenders share the same defensive-line X (getDefensiveLineX),
    // 中文：所有后卫使用同一防线 X (getDefensiveLineX),
    // Same lateral shift (getDefensiveShiftY),
    // 中文：同一横向平移 (getDefensiveShiftY),
    // Keep stopper/sweeper differentiation.
    // 中文：保持 stopper/sweeper 差异化。
    //
    const double def_line_x = tactical::getDefensiveLineX( wm, ball_pos.x );
    const double def_shift_y = tactical::getDefensiveShiftY( wm );

    // stopper/sweeper offset: CB2 slightly ahead, CB3 slightly behind
    // 中文：stopper/sweeper offset: CB2 略前, CB3 略后
    double base_target_x = def_line_x;
    if ( self_unum == 2 )
    {
        base_target_x = def_line_x + 3.0;
        // stopper: 3m in front of defensive line
        // 中文：stopper: 防线前方 3m
    }
    else // unum == 3
    {
        base_target_x = def_line_x - 3.0;
        // sweeper: 3m behind defensive line
        // 中文：sweeper: 防线后方 3m
    }

    // Ensure not exceeding offside trap limit
    // 中文：确保不超过越位陷阱上限
    if ( base_target_x > 12.0 ) base_target_x = 12.0;

    // Y: formation Y + lateral shift
    // 中文：Y: 阵型 Y + 横向平移
    const double home_y = home_pos.y;
    double base_target_y = home_y + def_shift_y;

    // clamp Y to home_y +/- 12m (prevent excessive drift)
    // 中文：clamp Y to home_y +/- 12m (防止过度偏移)
    if ( base_target_y > home_y + 12.0 ) base_target_y = home_y + 12.0;
    if ( base_target_y < home_y - 12.0 ) base_target_y = home_y - 12.0;

    Vector2D base_target( base_target_x, base_target_y );

    // --- Convert to offset relative to formation position (offset) ---
    // 中文：─── 转换为相对阵型位置的偏移(offset) ───
    Vector2D offset = base_target - home_pos;

    double max_offset_x = TacticalContext::getRoleMaxOffsetX( tactical_role );
    double max_offset_y = TacticalContext::getRoleMaxOffsetY( tactical_role );

    /*--------------------------------------------------------*/
    // 3.4) tactical role offset (bounded, not absolute override) -- add directional offset on top of formation
    // 中文：3.4) 战术角色偏移（有界，非绝对覆盖）—— 在阵型基础上叠加方向性偏移
    if ( tactical_role == TACTICAL_BALL_CHASER )
    {
        // BALL_CHASER enhancement: smart approach angle
        // 中文：BALL_CHASER 增强：智能接近角度
        // if opponent has ball -> approach from goal side to block shot line
        // 中文：若对手持球 → 从球门侧接近以封堵射门线路
        // if loose ball -> run straight to ball
        // 中文：若是无主球 → 直接奔向球
        if ( wm.existKickableOpponent() )
        {
            const Vector2D our_goal = ServerParam::i().ourTeamGoalPos();
            Vector2D ball_to_goal = our_goal - ball_pos;
            double bg_dist = ball_to_goal.r();
            if ( bg_dist < 0.1 ) bg_dist = 0.1;
            // Position 2.5m in the direction the ball moves toward our goal (block the shooting lane)
            // 中文：在球朝我方球门方向 2.5m 处站位（封堵射门线路）
            Vector2D chase_pos = ball_pos + ( ball_to_goal / bg_dist ) * 2.5;
            offset = chase_pos - home_pos;
        }
        else
        {
            // Loose ball - run straight to it
            // 中文：无主球 —— 直接奔向
            offset = ball_pos - home_pos;
        }
        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) BALL_CHASER offset=(%.1f,%.1f)",
                      offset.x, offset.y );
        agent->debugClient().addMessage( "CB_Chase" );
    }
    else if ( tactical_role == TACTICAL_PRESSER )
    {
        // v13 FIX-6: PRESSER dynamic chase — run AT the ball carrier, not to a static blocking point
        // 中文：v13 FIX-6: PRESSER 动态追球 — 直接跑向持球者，不再站预判点
        // Old: stand 2m on goal side of opponent (static, opponent dribbles past)
        // 中文：旧：站在对手球门侧 2m（静态，对手带球绕过）
        // New: offset = ball_pos - home_pos (chase current ball position)
        // 中文：新：offset = ball_pos - home_pos（追球当前位置）
        offset = ball_pos - home_pos;

        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) PRESSER chase offset=(%.1f,%.1f)",
                      offset.x, offset.y );
        agent->debugClient().addMessage( "CB_Press_Chase" );
    }
    else if ( tactical_role == TACTICAL_COVER )
    {
        // Shift toward the defensive line's axis - reduce lateral offset
        // 中文：向防线中轴收缩 — reduce lateral offset
        offset.y *= 0.5;
        // X: pull back slightly toward the formation
        // 中文：X 略向阵型回撤
        offset.x *= 0.7;

        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) COVER offset=(%.1f,%.1f)",
                      offset.x, offset.y );
        agent->debugClient().addMessage( "CB_Cover" );
    }
    else if ( tactical_role == TACTICAL_MARK )
    {
        // MARK enhancement: dynamic man-marking distance + ball-oriented positioning bias
        // 中文：MARK 增强：动态盯人距离 + 朝向球的站位偏向
        const int mark_unum = TacticalContext::instance().getMarkTarget( self_unum );
        const AbstractPlayerObject * mark_opp = wm.theirPlayer( mark_unum );

        if ( mark_opp && mark_opp->posCount() <= 5 )
        {
            const Vector2D goal = ServerParam::i().ourTeamGoalPos();
            const Vector2D opp_pos = mark_opp->pos();

            // Dynamic man-marking distance: closer ball -> tighter marking
            // 中文：动态盯人距离：球越近 → 盯得越紧
            const double ball_to_opp = ball_pos.dist( opp_pos );
            double mark_dist;
            if      ( ball_to_opp < 5.0 )  mark_dist = 0.6;
            // ball nearby: very tight
            // 中文：球近：非常紧凑
            else if ( ball_to_opp < 12.0 ) mark_dist = 1.5;
            // medium
            // 中文：中等
            else                           mark_dist = 2.5;
            // ball far: loose, cover space
            // 中文：球远：松散，覆盖空间

            const Vector2D to_goal = goal - opp_pos;
            const double to_goal_len = to_goal.r();

            if ( to_goal_len > 1.0 )
            {
                // Man-mark position: on opponent goal side, stand by dynamic distance
                // 中文：盯人位置：在对手球门侧、按动态距离站位
                Vector2D mark_pos = opp_pos + ( to_goal / to_goal_len ) * mark_dist;

                // Body facing bias: slightly toward ball side
                // 中文：身体朝向偏向：略微朝球一侧偏移
                Vector2D opp_to_ball = ball_pos - opp_pos;
                double ob_dist = opp_to_ball.r();
                if ( ob_dist > 0.1 )
                {
                    // Mixed: 80% goal-side + 20% ball-side perception
                    // 中文：混合：80% 球门侧 + 20% 朝球侧感知
                    mark_pos.x += ( opp_to_ball.x / ob_dist ) * mark_dist * 0.2;
                    mark_pos.y += ( opp_to_ball.y / ob_dist ) * mark_dist * 0.2;
                }

                if ( mark_pos.x < -51.0 ) mark_pos.x = -51.0;
                if ( mark_pos.x >  51.0 ) mark_pos.x =  51.0;
                if ( mark_pos.y < -33.0 ) mark_pos.y = -33.0;
                if ( mark_pos.y >  33.0 ) mark_pos.y =  33.0;

                offset = mark_pos - home_pos;
            }
        }

        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) MARK opp#%d offset=(%.1f,%.1f)",
                      mark_unum, offset.x, offset.y );
        agent->debugClient().addMessage( "CB_Mark#%d", mark_unum );
    }

    // SB support cover: when same-side SB overlaps, CB shifts laterally to cover flank
    // 中文：─── SB 助攻补位: 同侧 SB 在 OVERLAP 时, CB 向该侧横移补 flank ───
    {
        // Decide own side: home_y < 0 -> left (SB4), home_y >= 0 -> right (SB5)
        // 中文：判断自己所在侧: home_y < 0 → 左侧 (SB4), home_y >= 0 → 右侧 (SB5)
        const int same_side_sb = ( home_y < 0.0 ) ? 4 : 5;
        const TacticalRole sb_role = Strategy::i().getTacticalRole( same_side_sb, wm );
        if ( sb_role == TACTICAL_OVERLAP )
        {
            // Move 5-8m laterally to the same side to cover the gap
            // 中文：向同侧横移 5-8m 补位
            double cover_y = ( home_y < 0.0 ) ? -8.0 : 8.0;
            offset.y += cover_y;
            // X: drop slightly back to avoid being beaten by through passes
            // 中文：X 略后撤, 防止被直塞打穿
            offset.x -= 2.0;

            dlog.addText( Logger::TEAM,
                          __FILE__": (doMove) SB%d OVERLAP cover offset=(%.1f,%.1f)",
                          same_side_sb, offset.x, offset.y );
            agent->debugClient().addMessage( "CB_CovSB%d", same_side_sb );
        }
    }

    // === v12.5 D-d: DEFENSIVE THIRD CONTRACTION ===
    // 中文：=== v12.5 D-d: 防三区收缩 ===
    // When ball is in our def third, all non-chasing defenders contract toward ball
    // 中文：球在我方三区时，所有非追抢防守者向球收缩
    if ( ball_pos.x < -17.5
         && tactical_role != TACTICAL_BALL_CHASER
         && tactical_role != TACTICAL_PRESSER )
    {
        Vector2D to_ball = ball_pos - ( home_pos + offset );
        double to_ball_dist = to_ball.r();
        if ( to_ball_dist > 4.0 )
        {
            offset += to_ball * 0.35;
        }
        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) DEF_THIRD_CLOSE ball_x=%.1f",
                      ball_pos.x );
    }

    // --- Clamp offset within this role's max allowed range ---
    // 中文：─── 将偏移钳制在本角色允许的最大范围内 ───
    if ( offset.x >  max_offset_x ) offset.x =  max_offset_x;
    if ( offset.x < -max_offset_x ) offset.x = -max_offset_x;
    if ( offset.y >  max_offset_y ) offset.y =  max_offset_y;
    if ( offset.y < -max_offset_y ) offset.y = -max_offset_y;

    // Voronoi space optimization (for HOLD / SUPPORT / COVER roles)
    // 中文：─── Voronoi 空间优化（适用于 HOLD / SUPPORT / COVER 角色）───
    // Extend to support and cover roles: keep self-determined positioning within own spatial cell,
    // 中文：扩展到支援与补位角色: 让自决定站位始终落在自己的空间单元内,
    // Keep spacing from teammates -> formation stays coordinated, no clustering.
    // 中文：与队友保持间距 → 阵型有配合、不扎堆。
    if ( tactical_role == TACTICAL_HOLD_POSITION
         || tactical_role == TACTICAL_SUPPORT
         || tactical_role == TACTICAL_COVER )
    {
        Vector2D voronoi_pos = VoronoiPositioning::computeOptimalPosition(
            wm, self_unum, home_pos + offset );
        offset = voronoi_pos - home_pos;
    }

    // --- Formation elasticity decay: offset gradually rebounds over time ---
    // 中文：─── 阵型弹性衰减：偏移随时间逐步回弹 ───
    // But no decay for BALL_CHASER/PRESSER—chase offset must stay
    // 中文：但对 BALL_CHASER / PRESSER 不衰减——追球偏移必须保持
    int role_duration = TacticalContext::instance().getRoleDuration( self_unum );
    if ( tactical_role != TACTICAL_BALL_CHASER
         && tactical_role != TACTICAL_PRESSER )
    {
        double spring_decay = 1.0;
        if ( role_duration > 15 )       spring_decay = 0.75;
        else if ( role_duration > 5 )   spring_decay = 0.88;
        else                            spring_decay = 0.95;
        offset *= spring_decay;
    }

    // --- Cooperative gap-fill offset (decentralized gap-filling) ---
    // 中文：─── 协同补位偏移（去中心化补空，gap-filling）───
    Vector2D coord_offset = TacticalContext::computeGapFillOffset( wm, self_unum, tactical_role );

    // --- Smart formation coverage (HOLD/SUPPORT/COVER) ---
    // 中文：─── 智能阵型覆盖（HOLD/SUPPORT/COVER）───
    // Make FormationCoverage: formation uncovered → decisive self-reposition + single-claimer coordinated gap fill
    // 中文：让 FormationCoverage 的"阵型未覆盖→果断自整型 + 唯一认领者协调补位
    // + Voronoi spacing" actually runs on the live role (previously attached to dead code Bhv_BasicMove).
    // 中文：+ Voronoi 间距"真正在活 role 上运行（此前挂在死代码 Bhv_BasicMove）。
    Vector2D target_point;
    if ( tactical_role == TACTICAL_HOLD_POSITION
         || tactical_role == TACTICAL_SUPPORT
         || tactical_role == TACTICAL_COVER )
    {
        target_point = FormationCoverage::decidePosition( wm, wm.self().unum() );
    }
    else
    {
        target_point = home_pos + offset + coord_offset;
    }

    // CB retreat protection: when ball is near our penalty area, CB must not push past it
    // 中文：CB 回撤保护: 当球在我方禁区附近时，CB 不能越过禁区线前压
    {
        const Vector2D our_goal = ServerParam::i().ourTeamGoalPos();
        const double ball_dist_to_goal = ball_pos.dist( our_goal );
        if ( ball_dist_to_goal < 2.0 * ServerParam::i().penaltyAreaLength() )
        {
            // Ball near our goal: cap target_x at penalty area line
            // 中文：球在球门附近: 将 target_x 限制在大禁区线
            const double max_x = ServerParam::i().ourPenaltyAreaLineX() - 1.0;
            if ( target_point.x > max_x )
            {
                target_point.x = max_x;
                dlog.addText( Logger::TEAM,
                              __FILE__": (doMove) CB retreat: cap x=%.1f",
                              target_point.x );
            }
        }
    }

    // Dynamic CB spacing: adjust lateral distance based on opponent width
    // 中文：动态 CB 间距: 根据对手进攻宽度调整横向距离
    // Target spacing: goalWidth × 1.5 (~10.7m), narrower than current 12.2m
    // 中文：目标间距: goalWidth × 1.5 (~10.7m)，比当前 12.2m 更紧凑
    {
        const double target_spacing = ServerParam::i().goalWidth() * 1.5;
        const int other_cb = ( self_unum == 2 ) ? 3 : 2;

        for ( auto & mate : wm.teammates() )
        {
            if ( mate.unum() == other_cb && mate.posCount() <= 3 )
            {
                double actual_dy = std::fabs( target_point.y - mate.pos().y );
                if ( actual_dy > target_spacing + 3.0 )
                {
                    // Too wide — pull toward center
                    // 中文：间距过大 — 向中路收缩
                    double pull = ( actual_dy - target_spacing ) * 0.3;
                    if ( target_point.y > mate.pos().y )
                        target_point.y -= pull;
                    else
                        target_point.y += pull;

                    dlog.addText( Logger::TEAM,
                                  __FILE__": (doMove) CB spacing: dy=%.1f target=%.1f",
                                  actual_dy, target_spacing );
                }
                break;
            }
        }
    }

    /*--------------------------------------------------------*/
    // 4) press: only when ball in our half and a kickable opponent exists
    // 中文：4) 逼抢：仅当球在我方半场、存在可踢球的对手
    // and execute when distance to ball < 8m and this center back is the nearest defender
    // 中文：且距球 < 8m、且本中后卫是最近防守者时执行
    if ( ball_pos.x < 0.0
         && wm.existKickableOpponent()
         && wm.ball().distFromSelf() < 8.0 )
    {
        // Check if this center back is the closest defender (unum 2-5)
        // 中文：检查本中后卫是否是最接近的防守者（unum 2-5）
        bool is_closest_defender = true;
        const double self_ball_dist = wm.self().pos().dist( ball_pos );

        for ( auto it = wm.teammates().begin();
              it != wm.teammates().end();
              ++it )
        {
            const int mate_unum = it->unum();
            if ( mate_unum >= 2 && mate_unum <= 5
                 && mate_unum != self_unum )
            {
                if ( it->pos().dist( ball_pos ) < self_ball_dist )
                {
                    is_closest_defender = false;
                    break;
                }
            }
        }

        if ( is_closest_defender )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": (doMove) pressing kickable opp" );
            agent->debugClient().addMessage( "CB_Press" );

            // Dash toward ball -- target point expressed as formation-relative offset
            // 中文：朝球冲刺 —— 以相对阵型的偏移量表示目标点
            Vector2D press_offset = ball_pos - home_pos;
            // Clamp offset to role cap (use PRESSER cap when pressing)
            // 中文：将偏移钳制到角色上限（逼抢时用 PRESSER 上限）
            double px = TacticalContext::getRoleMaxOffsetX( TACTICAL_PRESSER );
            double py = TacticalContext::getRoleMaxOffsetY( TACTICAL_PRESSER );
            if ( press_offset.x >  px ) press_offset.x =  px;
            if ( press_offset.x < -px ) press_offset.x = -px;
            if ( press_offset.y >  py ) press_offset.y =  py;
            if ( press_offset.y < -py ) press_offset.y = -py;
            target_point = home_pos + press_offset + coord_offset;
        }
    }

    /*--------------------------------------------------------*/
    // 5) normal: run to target point (StaminaManager v3.0 stamina management)
    // 中文：5) 常规：跑到目标点（StaminaManager v3.0 体力管理）
    double dash_power = Strategy::get_normal_dash_power( wm, tactical_role );

    double dist_thr = wm.ball().distFromSelf() * 0.1;
    if ( dist_thr < 1.0 ) dist_thr = 1.0;

    dlog.addText( Logger::TEAM,
                  __FILE__": (doMove) GoTo target=(%.1f, %.1f) dash=%.0f",
                  target_point.x, target_point.y,
                  dash_power );

    agent->debugClient().addMessage( "CB_Move" );
    agent->debugClient().setTarget( target_point );
    agent->debugClient().addCircle( target_point, dist_thr );

    // v14 FIX-C: HARD CAP — CB never goes past x=-15 regardless of role/offset
    // 中文：v14 FIX-C: 硬帽 — CB 绝不超过 x=-15，无论角色/偏移如何
    // This blocks PRESSER offset (max 35m), pressing block, and any other forward pull
    // 中文：封堵 PRESSER 偏移（最大35m）、逼抢块、及所有其他前向拉力
    if ( target_point.x > -15.0 ) target_point.x = -15.0;

    // Final field-boundary clamp (field range: x=[-52.5,52.5] y=[-34,34])
    // 中文：最终场地边界钳制（球场范围：x=[-52.5,52.5] y=[-34,34]）
    if ( target_point.x < -51.5 ) target_point.x = -51.5;
    if ( target_point.x >  51.5 ) target_point.x =  51.5;
    if ( target_point.y < -33.5 ) target_point.y = -33.5;
    if ( target_point.y >  33.5 ) target_point.y =  33.5;

    if ( ! Body_GoToPoint( target_point, dist_thr, dash_power
                           ).execute( agent ) )
    {
        // if can't reach target, at least turn to face ball
        // 中文：若无法到达目标点，至少转身面向球
        Body_TurnToBall().execute( agent );
    }

    // Neck: track ball if opponent holds ball & near; else scan field.
    // 中文：颈部动作：对手持球且靠近时盯球，否则扫场观察
    if ( wm.existKickableOpponent()
         && wm.ball().distFromSelf() < 18.0 )
    {
        agent->setNeckAction( new Neck_TurnToBall() );
    }
    else
    {
        agent->setNeckAction( new Neck_TurnToBallOrScan() );
    }
}
