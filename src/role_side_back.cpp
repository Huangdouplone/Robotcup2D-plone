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
 * 文件：role_side_back.cpp
 * 作用：实现边后卫（SideBack）角色的每周期决策逻辑。
 * 子系统：决策分层中的"角色层"（role_*.cpp/h），隶属于 Plone（基于 HELIOS agent2d）去中心化架构。
 * 关键函数：
 *   - execute() —— 入口：可踢球则 doKick，否则 doMove。
 *   - doKick() —— 持球出球：chain action → 护球 → 基础进攻踢。
 *   - doMove() —— 无球边路防守跑位：战术角色评估、抢断、拦截、统一防线、弱侧内收、
 *                 PRESSER/COVER/MARK/OVERLAP/BALL_CHASER 偏移、Voronoi 间距优化、阵型覆盖、
 *                 边路逼抢与进攻支援。
 * 关键设计点：
 *   - 完全去中心化：仅通过 agent->world()（本地 WorldModel）读取球/对手/队友，严禁全知全局单例。
 *   - 边后卫与中后卫共用防线公式，另含弱侧内收(tuck)与边路侧判定(ball_on_my_flank)。
 */

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "role_side_back.h"

#include "fm_params.h"
#include "tactical_context.h"
#include "tactical_helpers.h"
#include "voronoi_positioning.h"
#include "formation_coverage.h"
#include "bhv_chain_action.h"
#include "bhv_basic_offensive_kick.h"
#include "bhv_basic_tackle.h"
#include "strategy.h"
#include "neck_offensive_intercept_neck.h"
#include "neck_default_intercept_neck.h"

#include <rcsc/player/player_agent.h>
#include <rcsc/player/intercept_table.h>
#include <rcsc/player/player_object.h>
#include <rcsc/player/debug_client.h>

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

const std::string RoleSideBack::NAME( "SideBack" );

/*-------------------------------------------------------------------*/
/*!
  \brief 角色自动注册：把 RoleSideBack 注册到 SoccerRole 工厂（按 NAME 查找）
 */
namespace {
rcss::RegHolder role = SoccerRole::creators().autoReg( &RoleSideBack::create,
                                                       RoleSideBack::NAME );
}

/*-------------------------------------------------------------------*/
/*!
  \brief 每周期决策入口：可踢球则执行 doKick，否则执行 doMove
 */
bool
RoleSideBack::execute( PlayerAgent * agent )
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
  \brief 持球出球（边后卫）：优先 chain action，近身护球，否则基础进攻踢
 */
void
RoleSideBack::doKick( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();

    // 1. try chain action first
    // 中文：1. 优先尝试 chain action
    if ( Bhv_ChainAction().execute( agent ) )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (doKick) chain action" );
        agent->debugClient().addMessage( "SBChain" );
        return;
    }

    // 2. if nearest opponent very close (< 5m) then hold ball
    // 中文：2. 若最近对手极近（< 5m）则护球
    const PlayerPtrCont & opps = wm.opponentsFromSelf();
    const double nearest_opp_dist
        = ( opps.empty()
            ? 1000.0
            : opps.front()->distFromSelf() );

    if ( nearest_opp_dist < 5.0 )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (doKick) hold ball. nearest_opp=%.1f",
                      nearest_opp_dist );
        agent->debugClient().addMessage( "SBHold" );
        Body_HoldBall().execute( agent );
        agent->setNeckAction( new Neck_TurnToLowConfTeammate() );
        return;
    }

    // 3. default: basic offensive kick
    // 中文：3. 默认：基础进攻踢
    dlog.addText( Logger::TEAM,
                  __FILE__": (doKick) basic offensive kick" );
    agent->debugClient().addMessage( "SBOffKick" );
    Bhv_BasicOffensiveKick().execute( agent );
}

/*-------------------------------------------------------------------*/
/*!
  \brief 无球边路防守跑位（边后卫）：抢断/拦截、统一防线、PRESSER/COVER/MARK/OVERLAP/BALL_CHASER 偏移、逼抢与支援
 */
void
RoleSideBack::doMove( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();
    const int unum = wm.self().unum();

    // Decide whether this side back plays left or right
    // 中文：判断该边后卫踢左路还是右路
    const bool is_left = ( unum == 4 );

    // === tactical role evaluation ===
    // 中文：=== 战术角色评估 ===
    const TacticalRole tactical_role = TacticalContext::instance().evaluate(
        wm, unum );
    agent->debugClient().addMessage( "SB_%s",
        TacticalContext::roleName( tactical_role ) );

    // Use the formation's home position
    // 中文：取自阵型的 home 位置
    const Vector2D home_pos = Strategy::i().getPosition( unum );
    const double home_y = home_pos.y;

    const Vector2D ball_pos = wm.ball().pos();
    const double ball_x = ball_pos.x;
    const double ball_y = ball_pos.y;

    double dash_power = Strategy::get_normal_dash_power( wm, tactical_role );

    //=============================================================
    // Step 1: Tackle, SB tackle probability exported from FM (0.69)
    // 中文：步骤 1：抢断，FM 导出的边后卫抢断概率（0.69）
    //=============================================================
    // v13 R1: removed v5.1 ">25m" guard; distance-based probability
    // 中文：v13 R1：移除 v5.1 ">25m" 守卫；距离递进概率
    {
        const double goal_dist = wm.ball().pos().dist( ServerParam::i().ourTeamGoalPos() );
        const double tackle_p = ( goal_dist < 16.5 ) ? 0.90 : fm::tackleProb( fm::POS_SB );
        if ( Bhv_BasicTackle( tackle_p, 75.0 ).execute( agent ) )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": (doMove) tackle" );
            agent->debugClient().addMessage( "SBTackle" );
            return;
        }
    }

    //=============================================================
    // Step 2: Intercept -- only when self_min <= 3 and the intercept point
    // 中文：步骤 2：拦截 —— 仅当 self_min <= 3 且拦截点
    // Execute when within 12m of the home position
    // 中文：在 home 位置 12m 内时执行
    //=============================================================
    const int self_min = wm.interceptTable()->selfReachCycle();
    const int mate_min = wm.interceptTable()->teammateReachCycle();

    // === v12.5 D-e: PREEMPTIVE SHOT BLOCK (SB) ===
    // 中文：=== v12.5 D-e: 预判封堵 (SB) ===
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
                                  __FILE__": (doMove) SHOT_BLOCK_PREEMPT opp#%d",
                                  opp->unum() );
                    agent->debugClient().addMessage( "SB_BlockShot" );
                    Body_GoToPoint( block_pos, 0.5,
                                    ServerParam::i().maxDashPower() ).execute( agent );
                    agent->setNeckAction( new Neck_OffensiveInterceptNeck() );
                    return;
                }
            }
        }
    }

    // === EMERGENCY SHOT INTERCEPT (v5.1+) ===
    // 中文：=== 紧急射门拦截 (v5.1+) ===
    {
        const Vector2D ball_vel = wm.ball().vel();
        const Vector2D our_goal = ServerParam::i().ourTeamGoalPos();
        const Vector2D ball_to_goal = our_goal - ball_pos;
        const double dist_ball_goal = ball_to_goal.r();
        const double ball_speed = ball_vel.r();
        const double cos_angle = ( ball_speed > 0.1 && dist_ball_goal > 0.1 )
            ? ball_vel.innerProduct( ball_to_goal ) / ( ball_speed * dist_ball_goal )
            : 0.0;

        if ( ball_speed > 1.5
             && cos_angle > 0.3
             && dist_ball_goal < 35.0
             && ! wm.existKickableTeammate()
             && self_min <= 15 )
             // v12.5 D-f: was 10. Relaxed to 15.
             // 中文：v12.5 D-f: 原 10。放宽到 15。
        {
            const Vector2D intercept_est = wm.ball().inertiaPoint( self_min );
            const bool deep_in_box = ( intercept_est.x < -42.0
                                       && std::fabs( intercept_est.y ) < 12.0 );
            if ( ! deep_in_box )
            {
                dlog.addText( Logger::TEAM,
                              __FILE__": (doMove) SHOT_BLOCK: self_min=%d spd=%.1f",
                              self_min, ball_speed );
                agent->debugClient().addMessage( "SB_ShotBlock" );
                Body_Intercept().execute( agent );
                agent->setNeckAction( new Neck_OffensiveInterceptNeck() );
                return;
            }
        }
    }

    // === BALL_CHASER: aggressive intercept ===
    // 中文：=== BALL_CHASER：激进拦截 ===
    if ( tactical_role == TACTICAL_BALL_CHASER
         && ! wm.existKickableTeammate()
         && self_min <= 5
         && self_min <= wm.interceptTable()->teammateReachCycle() )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) BALL_CHASER intercept self_min=%d",
                      self_min );
        agent->debugClient().addMessage( "SB_ChaseInt" );
        Body_Intercept().execute( agent );
        agent->setNeckAction( new Neck_OffensiveInterceptNeck() );
        return;
    }

    if ( ! wm.existKickableTeammate()
         && self_min <= 6
         // Relaxed from 3 to 6 cycles
         // 中文：从3放宽到6周期
         && self_min <= mate_min + 1 )
    {
        // Estimate intercept point: ball pos + ball speed * self_min
        // 中文：估算拦截点：球位置 + 球速 * self_min
        const Vector2D intercept_pos
            = wm.ball().inertiaPoint( self_min );

        // Allow interception whenever the intercept point is in our half; no distance limit from home
        // 中文：只要拦截点在我方半场就允许拦截，不限制距离home位置
        const bool threat_to_goal = ( intercept_pos.x < 0.0 );
        const bool near_goal = ( intercept_pos.dist( ServerParam::i().ourTeamGoalPos() ) < 40.0 );

        if ( threat_to_goal || near_goal || self_min <= 1 )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": (doMove) intercept threat ball self_min=%d int_pt=(%.1f,%.1f)",
                          self_min, intercept_pos.x, intercept_pos.y );
            agent->debugClient().addMessage( "SBIntercept" );
            Body_Intercept().execute( agent );
            agent->setNeckAction( new Neck_OffensiveInterceptNeck() );
            return;
        }
    }

    //=============================================================
    // Step 3: Unify defensive line positioning -- use tactical_helpers to align CB/SB/DM
    // 中文：步骤 3：统一防线定位 — 使用 tactical_helpers 确保 CB/SB/DM 对齐
    //=============================================================

    // --- X: same defensive-line formula as CB ---
    // 中文：--- X: 与 CB 使用同一防线公式 ---
    const double def_line_x = tactical::getDefensiveLineX( wm, ball_x );
    const double def_shift_y = tactical::getDefensiveShiftY( wm );

    // --- Y: formation Y + lateral shift + weak-side tuck-in ---
    // 中文：--- Y: 阵型 Y + 横向平移 + 弱侧内收 ---
    const double tuck_offset = tactical::getWeakSideTuckOffset(
        wm, unum, home_y );

    double target_y = home_y + def_shift_y + tuck_offset;

    // Clamp Y to home_y ± 18m
    // 中文：将 Y 钳制在 home_y ± 18m
    const double y_min = home_y - 18.0;
    const double y_max = home_y + 18.0;
    if ( target_y < y_min ) target_y = y_min;
    if ( target_y > y_max ) target_y = y_max;

    Vector2D base_target( def_line_x, target_y );

    // v14 FIX-L2: SB defensive sink — when ball in our half, SB drops 2m behind def line
    // 中文：v14 FIX-L2: SB 防守沉收 — 球在我方半场时，SB 沉到防线后方 2m
    // This ensures SB stays behind CB (CB at def_line+3/-3, SB at def_line-2)
    // 中文：确保 SB 在 CB 身后（CB 在防线±3，SB 在防线-2），封肋部直塞
    if ( ball_x < 0.0 )
    {
        base_target.x = def_line_x - 2.0;
    }

    // --- SB recovery coordination: cap forward position when defending ---
    // 中文：─── SB 回收协防：防守时限制前压位置 ───
    // SB should not advance more than goalAreaLength × 1.5 ahead of defensive line
    // 中文：SB 不应超过防线前方 goalAreaLength × 1.5
    // (goalAreaLength = penaltyAreaLength / 3 ≈ 5.5m, so cap = penaltyAreaLength ≈ 16.5m forward)
    // 中文：(球门区长度 = 禁区长度 / 3 ≈ 5.5m，所以上限 = 禁区长度 ≈ 16.5m)
    {
        const ServerParam & SP = ServerParam::i();
        const double sb_forward_cap = SP.penaltyAreaLength() / 3.0;
        const double max_sb_x = def_line_x + sb_forward_cap;

        if ( base_target.x > max_sb_x )
        {
            base_target.x = max_sb_x;
        }

        // When defending (opponent has ball in our half), position SB wider
        // 中文：防守时（对手在我方半场持球），SB 站位偏外
        // Y at penaltyAreaHalfWidth × 0.6 to block rib-zone through passes
        // 中文：Y 在禁区半宽 × 0.6 处，封肋部直塞通道
        if ( wm.existKickableOpponent() && ball_x < 0.0 )
        {
            const double wide_y = SP.penaltyAreaHalfWidth() * 0.6;
            // Maintain side: left SB stays negative, right SB stays positive
            // 中文：保持侧面: 左 SB 保持负值, 右 SB 保持正值
            if ( is_left && base_target.y > -wide_y )
            {
                base_target.y = -wide_y;
            }
            else if ( ! is_left && base_target.y < wide_y )
            {
                base_target.y = wide_y;
            }
        }
    }

    // Decide whether ball is on the same side as this SB (for pressing/overlap logic)
    // 中文：判断球是否在该 SB 的同侧 (用于后续逼抢/套边逻辑)
    const bool ball_on_my_flank
        = ( is_left ? ( ball_y < 0.0 ) : ( ball_y > 0.0 ) );

    // --- Convert to offset relative to formation position (offset) ---
    // 中文：─── 转换为相对阵型位置的偏移(offset) ───
    Vector2D offset = base_target - home_pos;

    double max_offset_x = TacticalContext::getRoleMaxOffsetX( tactical_role );
    double max_offset_y = TacticalContext::getRoleMaxOffsetY( tactical_role );

    /*--------------------------------------------------------*/
    // 3.4) tactical role offset (bounded)
    // 中文：3.4) 战术角色偏移（有界）
    if ( tactical_role == TACTICAL_PRESSER
         && ball_on_my_flank
         && wm.ball().distFromSelf() < 15.0 )
    {
        // v13 FIX-6: PRESSER dynamic chase — run AT the ball, not to a static point
        // 中文：v13 FIX-6: PRESSER 动态追球 — 直接跑向球，不再站预判点
        offset = ball_pos - home_pos;

        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) PRESSER chase offset=(%.1f %.1f)",
                      offset.x, offset.y );
        agent->debugClient().addMessage( "SB_Press_Chase" );
    }
    else if ( tactical_role == TACTICAL_COVER )
    {
        offset.y *= 0.5;
        offset.x *= 0.7;

        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) COVER offset=(%.1f %.1f)",
                      offset.x, offset.y );
        agent->debugClient().addMessage( "SBCover" );
    }
    else if ( tactical_role == TACTICAL_MARK )
    {
        // MARK enhancement: dynamic man-marking distance
        // 中文：MARK 增强：动态盯人距离
        const int mark_unum = TacticalContext::instance().getMarkTarget( unum );
        const AbstractPlayerObject * mark_opp = wm.theirPlayer( mark_unum );

        if ( mark_opp && mark_opp->posCount() <= 5 )
        {
            const Vector2D goal = ServerParam::i().ourTeamGoalPos();
            const Vector2D opp_pos = mark_opp->pos();

            const double ball_to_opp = ball_pos.dist( opp_pos );
            double mark_dist;
            if      ( ball_to_opp < 5.0 )  mark_dist = 0.6;
            else if ( ball_to_opp < 12.0 ) mark_dist = 1.5;
            else                           mark_dist = 2.5;

            const Vector2D to_goal = goal - opp_pos;
            const double to_goal_len = to_goal.r();

            if ( to_goal_len > 1.0 )
            {
                Vector2D mark_pos = opp_pos + ( to_goal / to_goal_len ) * mark_dist;

                // Perception bias toward ball side
                // 中文：朝球侧感知偏向
                Vector2D opp_to_ball = ball_pos - opp_pos;
                double ob_dist = opp_to_ball.r();
                if ( ob_dist > 0.1 )
                {
                    mark_pos.x += ( opp_to_ball.x / ob_dist ) * mark_dist * 0.2;
                    mark_pos.y += ( opp_to_ball.y / ob_dist ) * mark_dist * 0.2;
                }

                if ( mark_pos.x < -51.0 ) mark_pos.x = -51.0;
                if ( mark_pos.x >  51.0 ) mark_pos.x =  51.0;
                if ( mark_pos.y < -33.0 ) mark_pos.y = -33.0;
                if ( mark_pos.y >  33.0 ) mark_pos.y =  33.0;

                offset = mark_pos - home_pos;
            }

            dlog.addText( Logger::TEAM,
                          __FILE__": (doMove) MARK opp#%d offset=(%.1f %.1f)",
                          mark_unum, offset.x, offset.y );
            agent->debugClient().addMessage( "SBMark#%d", mark_unum );
        }
    }
    else if ( tactical_role == TACTICAL_OVERLAP )
    {
        double overlap_x = std::min( ball_x + 10.0, 35.0 );
        double overlap_y = ( is_left ? -28.0 : 28.0 );
        Vector2D overlap_pos( overlap_x, overlap_y );
        offset = overlap_pos - home_pos;

        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) OVERLAP offset=(%.1f %.1f)",
                      offset.x, offset.y );
        agent->debugClient().addMessage( "SBOverlap" );
    }
    else if ( tactical_role == TACTICAL_BALL_CHASER )
    {
        if ( wm.existKickableOpponent() )
        {
            const Vector2D our_goal = ServerParam::i().ourTeamGoalPos();
            Vector2D ball_to_goal = our_goal - ball_pos;
            double bg_dist = ball_to_goal.r();
            if ( bg_dist < 0.1 ) bg_dist = 0.1;
            Vector2D chase_pos = ball_pos + ( ball_to_goal / bg_dist ) * 2.5;
            offset = chase_pos - home_pos;
        }
        else
        {
            offset = ball_pos - home_pos;
        }
        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) BALL_CHASER offset=(%.1f,%.1f)",
                      offset.x, offset.y );
        agent->debugClient().addMessage( "SB_Chase" );
    }
    else if ( tactical_role == TACTICAL_FINISH )
    {
        // SB FINISH: make runs into the box to attempt shots
        // 中文：SB FINISH：插入禁区附近尝试射门
        double finish_x = std::min( ball_x + 15.0, 45.0 );
        double finish_y = ( is_left ? -12.0 : 12.0 );
        Vector2D finish_pos( finish_x, finish_y );
        offset = finish_pos - home_pos;

        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) FINISH offset=(%.1f %.1f)",
                      offset.x, offset.y );
        agent->debugClient().addMessage( "SBFinish" );
    }

    // === v12.5 D-d: DEFENSIVE THIRD CONTRACTION (SB) ===
    // 中文：=== v12.5 D-d: 防三区收缩 (SB) ===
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
    }

    // --- Clamp offset within this role's allowed range ---
    // 中文：─── 将偏移钳制在本角色允许范围内 ───
    if ( offset.x >  max_offset_x ) offset.x =  max_offset_x;
    if ( offset.x < -max_offset_x ) offset.x = -max_offset_x;
    if ( offset.y >  max_offset_y ) offset.y =  max_offset_y;
    if ( offset.y < -max_offset_y ) offset.y = -max_offset_y;

    // Voronoi spacing optimization extended to SUPPORT / COVER (keep spacing, avoid clustering)
    // 中文：─── Voronoi 间距优化扩展到 SUPPORT / COVER (保持队形间距, 不扎堆) ───
    if ( tactical_role == TACTICAL_HOLD_POSITION
         || tactical_role == TACTICAL_SUPPORT
         || tactical_role == TACTICAL_COVER )
    {
        Vector2D voronoi_pos = VoronoiPositioning::computeOptimalPosition(
            wm, unum, home_pos + offset );
        offset = voronoi_pos - home_pos;
    }

    // --- Formation elasticity decay ---
    // 中文：─── 阵型弹性衰减 ───
    // But no decay for BALL_CHASER/PRESSER/OVERLAP/FINISH—off-ball move offset must stay
    // 中文：但对 BALL_CHASER / PRESSER / OVERLAP / FINISH 不衰减——进攻跑位偏移必须保持
    int role_duration = TacticalContext::instance().getRoleDuration( unum );
    if ( tactical_role != TACTICAL_BALL_CHASER
         && tactical_role != TACTICAL_PRESSER
         && tactical_role != TACTICAL_OVERLAP
         && tactical_role != TACTICAL_FINISH )
    {
        double spring_decay = 1.0;
        if ( role_duration > 15 )       spring_decay = 0.75;
        else if ( role_duration > 5 )   spring_decay = 0.88;
        else                            spring_decay = 0.95;
        offset *= spring_decay;
    }

    // coordinated cover offset (decentralized gap filling)
    // 中文：─── 协同补位偏移（去中心化补空）───
    Vector2D coord_offset = TacticalContext::computeGapFillOffset( wm, unum, tactical_role );

    // --- Final target point ---
    // 中文：─── 最终目标点 ───
    // --- Smart formation coverage (HOLD/SUPPORT/COVER) ---
    // 中文：─── 智能阵型覆盖（HOLD/SUPPORT/COVER）───
    Vector2D target;
    if ( tactical_role == TACTICAL_HOLD_POSITION
         || tactical_role == TACTICAL_SUPPORT
         || tactical_role == TACTICAL_COVER )
    {
        target = FormationCoverage::decidePosition( wm, wm.self().unum() );
    }
    else
    {
        target = home_pos + offset + coord_offset;
    }

    //=============================================================
    // Step 4: Wing pressing -- approach when opponent can kick on our side
    // 中文：步骤 4：边路逼抢 —— 对手在本侧可踢球时逼近
    //=============================================================
    if ( wm.existKickableOpponent()
         && ball_on_my_flank
         && wm.ball().distFromSelf() < 12.0
         && ball_x < -15.0 )
    {
        Vector2D press_offset = ball_pos - home_pos;
        double px = TacticalContext::getRoleMaxOffsetX( TACTICAL_PRESSER );
        double py = TacticalContext::getRoleMaxOffsetY( TACTICAL_PRESSER );
        if ( press_offset.x >  px ) press_offset.x =  px;
        if ( press_offset.x < -px ) press_offset.x = -px;
        if ( press_offset.y >  py ) press_offset.y =  py;
        if ( press_offset.y < -py ) press_offset.y = -py;
        target = home_pos + press_offset + coord_offset;

        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) flank press. target=(%.1f %.1f)",
                      target.x, target.y );
        agent->debugClient().addMessage( "SBPress" );
    }
    //=============================================================
    // Step 5: Offensive support -- forward run to support when teammate has ball
    // 中文：步骤 5：进攻支援 —— 队友持球时前插接应
    //=============================================================
    // Threshold: ball past our penalty area line (earlier trigger than old -10.0)
    // 中文：门槛: 球过我方禁区线（比旧的 -10.0 更早触发）
    else if ( wm.existKickableTeammate()
              && ball_x > -ServerParam::i().penaltyAreaLength() )
    {
        // Push forward to penaltyAreaLength ahead of ball, providing width
        // 中文：前插到球前方 penaltyAreaLength × 0.5 处提供宽度
        // 中文：合规化——前插上限用对方禁区线内 1m 替代裸数字 35.0（theirPenaltyAreaLineX()-1.0=35，等价）
        double support_x = std::min( ball_x + ServerParam::i().penaltyAreaLength() * 0.5,
                                     ServerParam::i().theirPenaltyAreaLineX() - 1.0 );
        Vector2D support_target( support_x, target.y );
        target = support_target;

        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) attack support. target=(%.1f %.1f)",
                      target.x, target.y );
        agent->debugClient().addMessage( "SBSupport" );
    }
    else
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) normal move. target=(%.1f %.1f)",
                      target.x, target.y );
        agent->debugClient().addMessage( "SBMove" );
    }

    //=============================================================
    // Step 6: Execute off-the-ball movement
    // 中文：步骤 6：执行跑位
    //=============================================================

    agent->debugClient().setTarget( target );
    agent->debugClient().addCircle( target, 1.5 );

    // v14 FIX-K: HARD CAP — SB never goes past x=-10 regardless of role/offset
    // 中文：v14 FIX-K: 硬帽 — SB 绝不超过 x=-10，无论角色/偏移如何
    if ( target.x > -10.0 ) target.x = -10.0;

    // Final field-boundary clamp (field range: x=[-52.5,52.5] y=[-34,34])
    // 中文：最终场地边界钳制（球场范围：x=[-52.5,52.5] y=[-34,34]）
    if ( target.x < -51.5 ) target.x = -51.5;
    if ( target.x >  51.5 ) target.x =  51.5;
    if ( target.y < -33.5 ) target.y = -33.5;
    if ( target.y >  33.5 ) target.y =  33.5;

    if ( ! Body_GoToPoint( target, 1.5, dash_power ).execute( agent ) )
    {
        Body_TurnToBall().execute( agent );
    }

    // Neck: track ball if opponent can kick & near; else scan field.
    // 中文：颈部动作：对手可踢球且靠近时盯球，否则扫场观察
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
