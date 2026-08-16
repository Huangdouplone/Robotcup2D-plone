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
#include "fm_intercept.h"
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

namespace {

    //=============================================================================
    // 基线调优坐标阈值（审计修复 2026-08-05 ⑤：消除裸坐标，数值保持不变）
    // Baseline-tuned coordinate thresholds (audit fix ⑤: no bare coords, values preserved).
    // 均为 26.7.20 基线调优值；非标准球场需另行按 ServerParam 调整。
    const double SB_OVERLAP_MAX_X  =  35.0;  // OVERLAP 套边最前压 x
    const double SB_OVERLAP_WING_Y =  28.0;  // OVERLAP 边路 y 的绝对值
    const double SB_FLANK_PRESS_X  = -15.0;  // 边路逼抢触发线：球须深于 x=-15
    const double SB_ACTIVE_AREA_RX =  10.0;  // 活跃区椭圆 x 半轴
    const double SB_ACTIVE_AREA_RY =  14.0;  // 活跃区椭圆 y 半轴（边路横向覆盖更宽）
    const double SB_DEEP_BOX_X     = -42.0;  // 紧急封堵深区阈值（交 GK 处理）
    const double SB_DEEP_BOX_HALF_Y = 12.0;  // 紧急封堵深区 |y| 阈值
    const double SB_INTERCEPT_DEF_THIRD_X   = -25.0;  // 拦截点处于防守三区的加分/减分界线
    const double SB_INTERCEPT_MAX_ADVANCE_X = -10.0;  // 拦截点不得超过 x=-10（SB 允许略前压）
    const double SB_INTERCEPT_MAX_HOME_DIST =  20.0;  // 拦截点须在 home 位置 20m 内
    const double SB_GK_HANDOFF_BOX_HALF_Y   =  16.5;  // 深区交 GK 的 |y| 界（窄于禁区半宽 20.16，基线调优值）
    const double SB_BALL_DEEP_THIRD_X       = -20.0;  // 球深入防守三区：守线加分界线
    const double SB_CONTRACTION_X           = -17.5;  // v12.5 D-d 防三区收缩触发线
    const double SB_FINISH_MAX_X            =  45.0;  // FINISH 前插 x 上限（不越过 45）
    const double SB_FINISH_Y                =  12.0;  // FINISH 前插目标 |y|（左右对称）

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
    // v5.1: skip tackle within 25m of our goal to avoid fouls
    // 中文：v5.1: 距我方球门 25m 内不铲球，避免犯规
    if ( wm.ball().pos().dist( ServerParam::i().ourTeamGoalPos() ) > 25.0
         && Bhv_BasicTackle( fm::tackleProb( fm::POS_SB ), 75.0 ).execute( agent ) )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) tackle" );
        agent->debugClient().addMessage( "SBTackle" );
        return;
    }

    //=============================================================
    // Step 2: Intercept -- only when self_min <= 3 and the intercept point
    // 中文：步骤 2：拦截 —— 仅当 self_min <= 3 且拦截点
    // Execute when within 12m of the home position
    // 中文：在 home 位置 12m 内时执行
    //=============================================================
    // fm::selfReachCycleFast() = null-safe wrapper (reuse of fm_intercept helper)
    // 中文：fm::selfReachCycleFast() = 空指针安全封装（复用 fm_intercept 辅助函数）
    const int self_min = fm::selfReachCycleFast( wm );
    const int mate_min = wm.interceptTable()->teammateReachCycle();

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

        // v14 micro-tune: Tightened from speed>1.5/self_min<=10 to speed>2.0/self_min<=8
        // 中文：v14 微调: 从 speed>1.5/self_min<=10 收紧到 speed>2.0/self_min<=8
        if ( ball_speed > 2.0
             && cos_angle > 0.3
             && dist_ball_goal < 35.0
             && ! wm.existKickableTeammate()
             && self_min <= 8 )
        {
            const Vector2D intercept_est = wm.ball().inertiaPoint( self_min );
            const bool deep_in_box = ( intercept_est.x < SB_DEEP_BOX_X
                                       && std::fabs( intercept_est.y ) < SB_DEEP_BOX_HALF_Y );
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

    // ================================================================
    // v14 WrightEagle-inspired: BEHAVIOR COMPETITION for SB
    // 中文：v14 借鉴 WrightEagle: SB 行为竞争模型
    // ================================================================
    {
        const Vector2D our_goal = ServerParam::i().ourTeamGoalPos();
        const Vector2D home_pos_sb = Strategy::i().getPosition( unum );
        const double ball_speed_bc = wm.ball().vel().r();

        double intercept_score = 0.0;
        if ( ! wm.existKickableTeammate() && self_min <= 5 )
        {
            // v15 Phase1.3: use fm::selfInterceptValue for accurate arrival pos + stamina
            // 中文：v15 Phase1.3: 使用 fm::selfInterceptValue 获取精确到达位置+体力
            const fm::InterceptValue iv = fm::selfInterceptValue( wm );
            const Vector2D intercept_est = iv.valid
                ? iv.arrival_pos
                : wm.ball().inertiaPoint( self_min );
            const double dist_from_home = intercept_est.dist( home_pos_sb );
            const double dist_from_goal = intercept_est.dist( our_goal );

            intercept_score = 75.0;  // slightly lower base than CB (SB less critical for central defense)
            intercept_score -= self_min * 8.0;
            intercept_score -= dist_from_home * 2.0;  // SB covers wider, less penalty
            intercept_score += ( intercept_est.x < SB_INTERCEPT_DEF_THIRD_X ) ? 20.0 : -25.0;
            intercept_score += ( dist_from_goal < 20.0 ) ? 15.0 : 0.0;
            intercept_score += ( ball_speed_bc > 1.5 ) ? 10.0 : 0.0;

            // v15: stamina cost penalty
            // 中文：v15: 体力代价惩罚
            if ( iv.valid )
            {
                intercept_score -= iv.stamina_cost * 12.0;  // SB slightly less penalized than CB
            }

            // VirtualSelf: return cost
            const double def_line_sb = tactical::getDefensiveLineX( wm, ball_pos.x );
            const double return_dist = std::fabs( intercept_est.x - def_line_sb );
            intercept_score -= static_cast<int>( return_dist / 1.0 ) * 3.0;

            // v15: scale by observation reliability
            // 中文：v15: 按观测可靠度缩放
            if ( iv.valid )
            {
                intercept_score *= iv.success_prob;
            }

            // Hard constraints
            if ( intercept_est.x > SB_INTERCEPT_MAX_ADVANCE_X ) intercept_score = 0.0;
            if ( dist_from_home > SB_INTERCEPT_MAX_HOME_DIST ) intercept_score = 0.0;
            // GK handles deep box
            // 深区交 GK：禁区线内侧 0.5m（标准场 = -36.5，ServerParam 派生，审计修复⑤）
            const double gk_handoff_box_x
                = -( ServerParam::i().pitchHalfLength()
                     - ServerParam::i().penaltyAreaLength() + 0.5 );
            if ( intercept_est.x < gk_handoff_box_x
                 && std::fabs( intercept_est.y ) < SB_GK_HANDOFF_BOX_HALF_Y )
                intercept_score = 0.0;
        }

        double position_score = 50.0;
        if ( wm.existKickableOpponent() && ball_pos.x < 0.0 )
            position_score += 20.0;
        if ( ball_pos.x < SB_BALL_DEEP_THIRD_X )
            position_score += 15.0;
        const double def_line_sb2 = tactical::getDefensiveLineX( wm, ball_pos.x );
        const double my_gap_sb = std::fabs( wm.self().pos().x - def_line_sb2 );
        position_score += std::max( 0.0, 10.0 - my_gap_sb );

        if ( intercept_score > position_score && intercept_score > 40.0 )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": (doMove) SB COMPETITION: intercept wins (%.1f > %.1f)",
                          intercept_score, position_score );
            agent->debugClient().addMessage( "SB_WinInt(%.0f>%.0f)", intercept_score, position_score );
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
    // SB should not advance more than penaltyAreaLength (~16.5m) ahead of the
    // defensive line. Fix: the old code used penaltyAreaLength/3 (~5.5m),
    // contradicting the stated intent and killing the flank overlap entirely.
    // 中文：SB 不应超过防线前方禁区长度（约 16.5m）。
    // 修复：旧代码误用 禁区长度/3（约 5.5m），与注释意图不符，边路助攻被封死。
    {
        const ServerParam & SP = ServerParam::i();
        const double sb_forward_cap = SP.penaltyAreaLength();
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
        // PRESSER enhancement: block flank passing lanes on the goal side
        // 中文：PRESSER 增强：在球门侧封堵边路传球线路
        Vector2D press_target = ball_pos;

        if ( wm.existKickableOpponent() )
        {
            const AbstractPlayerObject * opp = wm.interceptTable()->fastestOpponent();
            if ( opp && opp->pos().isValid() )
            {
                const Vector2D our_goal = ServerParam::i().ourTeamGoalPos();
                Vector2D opp_to_goal = our_goal - opp->pos();
                double dist = opp_to_goal.r();
                if ( dist < 0.1 ) dist = 0.1;
                // position on opponent goal side to block forward pass
                // 中文：站到对手球门侧以封堵向前传球
                press_target = opp->pos() + ( opp_to_goal / dist ) * 2.0;
            }
        }

        offset = press_target - home_pos;

        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) PRESSER offset=(%.1f %.1f)",
                      offset.x, offset.y );
        agent->debugClient().addMessage( "SBPress_TC" );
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

                // 审计修复⑤：ServerParam 派生（标准场 = ±51.0 / ±33.0，数值不变）
                const double mark_clamp_x = ServerParam::i().pitchHalfLength() - 1.5;
                const double mark_clamp_y = ServerParam::i().pitchHalfWidth()  - 1.0;
                if ( mark_pos.x < -mark_clamp_x ) mark_pos.x = -mark_clamp_x;
                if ( mark_pos.x >  mark_clamp_x ) mark_pos.x =  mark_clamp_x;
                if ( mark_pos.y < -mark_clamp_y ) mark_pos.y = -mark_clamp_y;
                if ( mark_pos.y >  mark_clamp_y ) mark_pos.y =  mark_clamp_y;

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
        double overlap_x = std::min( ball_x + 10.0, SB_OVERLAP_MAX_X );
        double overlap_y = ( is_left ? -SB_OVERLAP_WING_Y : SB_OVERLAP_WING_Y );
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
        // 审计修复 2026-08-05 ⑤（自检补漏）：45.0/±12.0 改为具名常量，数值不变；
        // ball_x + 15.0 为相对偏移，豁免转换。
        double finish_x = std::min( ball_x + 15.0, SB_FINISH_MAX_X );
        double finish_y = ( is_left ? -SB_FINISH_Y : SB_FINISH_Y );
        Vector2D finish_pos( finish_x, finish_y );
        offset = finish_pos - home_pos;

        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) FINISH offset=(%.1f %.1f)",
                      offset.x, offset.y );
        agent->debugClient().addMessage( "SBFinish" );
    }

    // === v12.5 D-d: DEFENSIVE THIRD CONTRACTION (SB) ===
    // 中文：=== v12.5 D-d: 防三区收缩 (SB) ===
    if ( ball_pos.x < SB_CONTRACTION_X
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
         && ball_x < SB_FLANK_PRESS_X )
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
    // Fix: only the SB on the ball's flank pushes up (or both when the ball is
    // dead central); the weak-side SB used to join too, leaving the far flank
    // completely open behind a high line.
    // 中文：修复：仅球侧 SB 前压（球居中时两侧均可）——
    // 原先两个 SB 同时压上，弱侧边路在高防线身后完全放空。
    else if ( wm.existKickableTeammate()
              && ball_x > -ServerParam::i().penaltyAreaLength()
              && ( ball_on_my_flank || std::fabs( ball_y ) < 5.0 ) )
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

    // v14 WrightEagle-inspired: ACTIVE AREA elliptical constraint for SB
    // 中文：v14 借鉴 WrightEagle: SB 活跃区域椭圆约束
    // SB ellipse: 10m x-radius, 14m y-radius (wider lateral for flank coverage)
    // 中文：SB 椭圆：x 半径 10m，y 半径 14m（边路防守需要更宽横向覆盖）
    // Fix: like CB, skip the clamp for ball-directed roles so chase/press/mark
    // destinations are not cut off at the ellipse boundary.
    // 中文：修复：与 CB 相同，指向球的角色不再被椭圆边界裁剪
    // Fix 2: the skip list also needs OVERLAP/FINISH and any moment of team
    // possession — the attack-support step above pushes the SB up to 16.5m+
    // past the line and it was being projected right back into the ellipse,
    // which cancelled out the flank-attack fix.
    // 中文：修复2：豁免名单还需包含 OVERLAP/FINISH 与全队控球时刻 ——
    // 上面的进攻支援步会把 SB 前推 16.5m+，随即又被投影回椭圆内，
    // 相当于把边路助攻修复整个抵消掉。
    if ( tactical_role != TACTICAL_BALL_CHASER
         && tactical_role != TACTICAL_PRESSER
         && tactical_role != TACTICAL_MARK
         && tactical_role != TACTICAL_OVERLAP
         && tactical_role != TACTICAL_FINISH
         && ! wm.existKickableTeammate() )
    {
        const double dx = target.x - home_pos.x;
        const double dy = target.y - home_pos.y;
        const double rx = SB_ACTIVE_AREA_RX;
        const double ry = SB_ACTIVE_AREA_RY;
        const double ellipse_val = ( dx * dx ) / ( rx * rx ) + ( dy * dy ) / ( ry * ry );
        if ( ellipse_val > 1.0 )
        {
            const double scale = 1.0 / std::sqrt( ellipse_val );
            target.x = home_pos.x + dx * scale;
            target.y = home_pos.y + dy * scale;
        }
    }

    // Final field-boundary clamp (1m margin; standard pitch: x=[-51.5,51.5] y=[-33.5,33.5])
    // 中文：最终场地边界钳制（1m 余量；标准场：x=[-51.5,51.5] y=[-33.5,33.5]）
    // 审计修复⑤：ServerParam 派生，非标准球场自动适配
    const double sb_clamp_x = ServerParam::i().pitchHalfLength() - 1.0;
    const double sb_clamp_y = ServerParam::i().pitchHalfWidth()  - 0.5;
    if ( target.x < -sb_clamp_x ) target.x = -sb_clamp_x;
    if ( target.x >  sb_clamp_x ) target.x =  sb_clamp_x;
    if ( target.y < -sb_clamp_y ) target.y = -sb_clamp_y;
    if ( target.y >  sb_clamp_y ) target.y =  sb_clamp_y;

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
