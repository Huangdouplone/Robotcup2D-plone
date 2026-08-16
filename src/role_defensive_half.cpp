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
 * 文件：role_defensive_half.cpp
 * 作用：实现防守型中场/后腰（DefensiveHalf）角色的每周期决策逻辑。
 * 子系统：决策分层中的"角色层"（role_*.cpp/h），隶属于 Plone（基于 HELIOS agent2d）去中心化架构。
 * 关键函数：
 *   - execute() —— 入口：可踢球则 doKick，否则 doMove。
 *   - doKick() —— 持球出球：chain action → 护球 → 基础进攻踢 → 我方半场深处定向大脚解围 → 通用清球。
 *   - doMove() —— 无球中场屏障跑位：战术角色评估、抢断、拦截、统一防线前移、战术角色偏移、
 *                 Voronoi 间距优化、阵型覆盖、中场逼抢与支援跑位。
 * 关键设计点：
 *   - 完全去中心化：仅通过 agent->world()（本地 WorldModel）读取球/对手/队友，严禁全知全局单例。
 *   - 后腰作为"中场屏障"，与后卫共用防线公式但前移 5m；另含区域过载时向中路收缩的逻辑。
 */

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "role_defensive_half.h"

#include "bhv_chain_action.h"
#include "bhv_basic_offensive_kick.h"

#include "fm_params.h"
#include "tactical_context.h"
#include "tactical_helpers.h"
#include "fm_intercept.h"
#include "voronoi_positioning.h"
#include "formation_coverage.h"
#include "bhv_basic_tackle.h"
#include "strategy.h"
#include "stamina_manager.h"

#include "neck_offensive_intercept_neck.h"
#include "neck_default_intercept_neck.h"

#include <rcsc/player/player_agent.h>
#include <rcsc/player/debug_client.h>
#include <rcsc/player/intercept_table.h>
#include <rcsc/player/player_object.h>

#include <rcsc/common/logger.h>
#include <rcsc/common/server_param.h>

#include <rcsc/action/basic_actions.h>
#include <rcsc/action/body_go_to_point.h>
#include <rcsc/action/body_intercept.h>
#include <rcsc/action/body_hold_ball.h>
#include <rcsc/action/body_clear_ball.h>
#include <rcsc/action/body_kick_one_step.h>
#include <rcsc/action/neck_turn_to_ball.h>
#include <rcsc/action/neck_turn_to_ball_or_scan.h>
#include <rcsc/action/neck_turn_to_low_conf_teammate.h>

using namespace rcsc;

const std::string RoleDefensiveHalf::NAME( "DefensiveHalf" );

/*-------------------------------------------------------------------*/
/*!
  \brief 角色自动注册：把 RoleDefensiveHalf 注册到 SoccerRole 工厂（按 NAME 查找）
 */
namespace {
rcss::RegHolder role = SoccerRole::creators().autoReg( &RoleDefensiveHalf::create,
                                                       RoleDefensiveHalf::NAME );
}

namespace {

    //=============================================================================
    // 基线调优坐标阈值（审计修复 2026-08-05 ⑤：消除裸坐标，数值保持不变）
    // Baseline-tuned coordinate thresholds (audit fix ⑤: no bare coords, values preserved).
    // 均为 26.7.20 基线调优值；非标准球场需另行按 ServerParam 调整。
    const double DM_X_MIN            = -38.0;  // DM 站位最深 x
    const double DM_X_MAX            =  12.0;  // DM 站位最前压 x
    const double DM_SHALLOW_CAP_X    = -21.0;  // FIX-D1/P0-A 封顶：DM 不得浅于 -21
    const double DM_TARGET_Y_MAX_ABS =  15.0;  // DM 目标 y 的 |y| 上限（支援跑位 y 钳制同用）
    const double DM_CLEAR_DEEP_X     = -20.0;  // 定向解围触发：球深入本方半场
    const double DM_DEEP_BOX_X       = -42.0;  // 紧急封堵深区阈值（交 GK 处理）
    const double DM_DEEP_BOX_HALF_Y  =  12.0;  // 紧急封堵深区 |y| 阈值
    const double DM_DEEP_OUR_HALF_X  = -15.0;  // 本方半场深区线（拦截加分/站位加分）
    const double DM_INTERCEPT_MAX_HOME_DIST = 20.0;  // 拦截点须在 home 位置 20m 内
    const double DM_SUPPORT_X_MIN    = -35.0;  // 支援跑位最深 x
    const double DM_SUPPORT_X_MAX    =   5.0;  // 支援跑位最前 x
    const double DM_PRESS_MAX_BALL_X =  25.0;  // 中场逼抢触发：球须未过 x=25

}

/*-------------------------------------------------------------------*/
/*!
  \brief 每周期决策入口：可踢球则执行 doKick，否则执行 doMove
 */
bool
RoleDefensiveHalf::execute( PlayerAgent * agent )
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
  \brief 持球出球（后腰）：chain action → 护球 → 基础进攻踢 → 定向解围
 */
void
RoleDefensiveHalf::doKick( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();

    /*------------------------------------------------------------------*/
    // 1) Bhv_ChainAction: prioritize finding safe pass lanes (highest priority)
    // 中文：1) Bhv_ChainAction：优先寻找安全传球线路（最高优先级）
    if ( Bhv_ChainAction().execute( agent ) )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (doKick) chain action" );
        agent->debugClient().addMessage( "DM_ChainAction" );
        return;
    }

    /*------------------------------------------------------------------*/
    // 2) if nearest opponent < 5m, use Body_HoldBall to hold ball
    // 中文：2) 若最近对手 < 5m，用 Body_HoldBall 护球
    if ( ! wm.opponentsFromBall().empty() )
    {
        const double nearest_opp_dist
            = wm.opponentsFromBall().front()->distFromBall();

        if ( nearest_opp_dist < 5.0 )
        {
            if ( Body_HoldBall( true ).execute( agent ) )
            {
                dlog.addText( Logger::TEAM,
                              __FILE__": (doKick) hold ball (opp dist=%.1f)",
                              nearest_opp_dist );
                agent->debugClient().addMessage( "DM_HoldBall" );
                agent->setNeckAction( new Neck_TurnToBallOrScan() );
                return;
            }
        }
    }

    /*------------------------------------------------------------------*/
    // 3) Bhv_BasicOffensiveKick: default offensive kick behavior
    // 中文：3) Bhv_BasicOffensiveKick：默认进攻踢行为
    if ( Bhv_BasicOffensiveKick().execute( agent ) )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (doKick) basic offensive kick" );
        agent->debugClient().addMessage( "DM_BasicOffKick" );
        return;
    }

    /*------------------------------------------------------------------*/
    // 4) directed clearance: if ball deep in our half (x < -20),
    // 中文：4) 定向解围：若球在我方半场深处（x < -20），
    // Kick toward nearest sideline at 70% max ball speed
    // 中文：以 70% 最大球速踢向最近的边线
    const Vector2D ball_pos = wm.ball().pos();

    if ( ball_pos.x < DM_CLEAR_DEEP_X )
    {
        // Choose nearer sideline (y = +pitchHalfWidth or -pitchHalfWidth, standard ±34)
        // 中文：选择更近的边线（审计修复⑤：pitchHalfWidth() 派生，标准场 = ±34）
        const double sideline_y
            = ( ball_pos.y >= 0.0 ? ServerParam::i().pitchHalfWidth()
                                  : -ServerParam::i().pitchHalfWidth() );
        const Vector2D clear_target( ball_pos.x + 10.0, sideline_y );

        const double clear_speed
            = ServerParam::i().ballSpeedMax() * 0.7;

        dlog.addText( Logger::TEAM,
                      __FILE__": (doKick) directional clear to (%.1f, %.1f) speed=%.1f",
                      clear_target.x, clear_target.y, clear_speed );
        agent->debugClient().addMessage( "DM_DirClear" );

        Body_KickOneStep( clear_target, clear_speed, true ).execute( agent );
        agent->setNeckAction( new Neck_TurnToBall() );
        return;
    }

    /*------------------------------------------------------------------*/
    // 5) Body_ClearBall fallback: generic clearance
    // 中文：5) Body_ClearBall 兜底：通用清球
    dlog.addText( Logger::TEAM,
                  __FILE__": (doKick) clear ball fallback" );
    agent->debugClient().addMessage( "DM_ClearBall" );

    Body_ClearBall().execute( agent );
    agent->setNeckAction( new Neck_TurnToBall() );
}

/*-------------------------------------------------------------------*/
/*!
  \brief 无球中场屏障跑位（后腰）：抢断/拦截、统一防线前移、战术角色偏移、Voronoi 与阵型覆盖
 */
void
RoleDefensiveHalf::doMove( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();
    const int self_unum = wm.self().unum();
    const Vector2D ball_pos = wm.ball().pos();
    const Vector2D home_pos = Strategy::i().getPosition( self_unum );

    // === tactical role evaluation ===
    // 中文：=== 战术角色评估 ===
    const TacticalRole tactical_role = TacticalContext::instance().evaluate(
        wm, self_unum );
    agent->debugClient().addMessage( "DM_%s",
        TacticalContext::roleName( tactical_role ) );

    /*------------------------------------------------------------------*/
    // 0.5) DM 体能保护: stamina < 0.4 × max → 减少逼抢, 优先站位防守
    // 中文：DM 体能保护: 体力低于 40% → 不追球/不逼抢，保持阵型位置
    const bool dm_low_stamina = StaminaManager::isDMLowStamina( wm );
    if ( dm_low_stamina
         && tactical_role != TACTICAL_BALL_CHASER
         && tactical_role != TACTICAL_COVER
         && tactical_role != TACTICAL_HOLD_POSITION )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) DM low stamina → position defense" );
        agent->debugClient().addMessage( "DM_LowStam" );
    }

    /*------------------------------------------------------------------*/
    // 1) tackle: FM-exported defensive midfielder tackle probability (0.79), body-angle threshold 85
    // 中文：1) 抢断：FM 导出的后腰抢断概率（0.79），身体朝向阈值 85
    // v5.1: skip tackle within 25m of our goal to avoid fouls
    // 中文：v5.1: 距我方球门 25m 内不铲球，避免犯规
    if ( wm.ball().pos().dist( ServerParam::i().ourTeamGoalPos() ) > 25.0
         && Bhv_BasicTackle( fm::tackleProb( fm::POS_DM ), 75.0 ).execute( agent ) )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) tackle (prob=%.2f)",
                      fm::tackleProb( fm::POS_DM ) );
        agent->debugClient().addMessage( "DM_Tackle" );
        return;
    }

    /*------------------------------------------------------------------*/
    // 2) intercept: most aggressive interceptor among defensive midfielders --
    // 中文：2) 拦截：后腰中拦截最积极的 ——
    // Requires self_min <= 4 and interception within 15m of home.
    // 中文：需 self_min <= 4 且拦截点在 home 位置 15m 内
    // fm::selfReachCycleFast() = null-safe wrapper (reuse of fm_intercept helper)
    // 中文：fm::selfReachCycleFast() = 空指针安全封装（复用 fm_intercept 辅助函数）
    const int self_min = fm::selfReachCycleFast( wm );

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
            const bool deep_in_box = ( intercept_est.x < DM_DEEP_BOX_X
                                       && std::fabs( intercept_est.y ) < DM_DEEP_BOX_HALF_Y );
            if ( ! deep_in_box )
            {
                dlog.addText( Logger::TEAM,
                              __FILE__": (doMove) SHOT_BLOCK: self_min=%d spd=%.1f",
                              self_min, ball_speed );
                agent->debugClient().addMessage( "DM_ShotBlock" );
                Body_Intercept().execute( agent );
                agent->setNeckAction( new Neck_OffensiveInterceptNeck() );
                return;
            }
        }
    }

    // ================================================================
    // v14 WrightEagle-inspired: BEHAVIOR COMPETITION for DM
    // 中文：v14 借鉴 WrightEagle: DM 行为竞争模型
    // DM is the midfield shield — higher intercept willingness than CB/SB
    // 中文：DM 是中场屏障 — 比 CB/SB 更愿意拦截
    // ================================================================
    if ( ! dm_low_stamina )
    {
        const Vector2D our_goal = ServerParam::i().ourTeamGoalPos();
        const double ball_speed_dm = wm.ball().vel().r();

        double intercept_score = 0.0;
        if ( ! wm.existKickableTeammate() && self_min <= 6 )
        {
            // v15 Phase1.3: use fm::selfInterceptValue for accurate arrival pos + stamina
            // 中文：v15 Phase1.3: 使用 fm::selfInterceptValue 获取精确到达位置+体力
            const fm::InterceptValue iv = fm::selfInterceptValue( wm );
            const Vector2D intercept_est = iv.valid
                ? iv.arrival_pos
                : wm.ball().inertiaPoint( self_min );
            const double dist_from_home = intercept_est.dist( home_pos );
            const double dist_from_goal = intercept_est.dist( our_goal );

            intercept_score = 85.0;  // DM is first-line interceptor, higher base
            intercept_score -= self_min * 7.0;
            intercept_score -= dist_from_home * 2.0;
            intercept_score += ( intercept_est.x < DM_DEEP_OUR_HALF_X ) ? 15.0 : -20.0;  // our half bonus
            intercept_score += ( dist_from_goal < 25.0 ) ? 15.0 : 0.0;
            intercept_score += ( ball_speed_dm > 1.5 ) ? 10.0 : 0.0;

            // v15: stamina cost penalty
            // 中文：v15: 体力代价惩罚
            if ( iv.valid )
            {
                intercept_score -= iv.stamina_cost * 10.0;  // DM less penalized (midfield engine)
            }

            // VirtualSelf: return cost
            const double def_line_dm = tactical::getDefensiveLineX( wm, ball_pos.x );
            const double dm_target_x = def_line_dm + 4.0;  // DM stands 4m ahead of line
            const double return_dist = std::fabs( intercept_est.x - dm_target_x );
            intercept_score -= static_cast<int>( return_dist / 1.0 ) * 2.5;

            // v15: scale by observation reliability
            // 中文：v15: 按观测可靠度缩放
            if ( iv.valid )
            {
                intercept_score *= iv.success_prob;
            }

            // Hard constraints
            if ( intercept_est.x > 0.0 ) intercept_score = 0.0;  // never intercept in opp half
            if ( dist_from_home > DM_INTERCEPT_MAX_HOME_DIST ) intercept_score = 0.0;
        }

        double position_score = 55.0;  // DM shielding is very valuable
        if ( wm.existKickableOpponent() && ball_pos.x < 0.0 )
            position_score += 20.0;
        if ( ball_pos.x < DM_DEEP_OUR_HALF_X )
            position_score += 10.0;
        const double def_line_dm2 = tactical::getDefensiveLineX( wm, ball_pos.x );
        const double dm_gap = std::fabs( wm.self().pos().x - ( def_line_dm2 + 4.0 ) );
        position_score += std::max( 0.0, 10.0 - dm_gap );

        if ( intercept_score > position_score && intercept_score > 45.0 )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": (doMove) DM COMPETITION: intercept wins (%.1f > %.1f)",
                          intercept_score, position_score );
            agent->debugClient().addMessage( "DM_WinInt(%.0f>%.0f)", intercept_score, position_score );
            Body_Intercept().execute( agent );
            agent->setNeckAction( new Neck_OffensiveInterceptNeck() );
            return;
        }
    }

    /*------------------------------------------------------------------*/
    // 3) unified defensive line positioning -- DM as midfield shield
    // 中文：3) 统一防线定位 — DM 作为中场屏障
    //
    // DM uses same defensive-line formula as CB/SB, but shifts 5m forward to form midfield shield.
    // 中文：DM 使用与 CB/SB 同一防线公式, 但前移 5m 形成中场屏障。
    // Y: formation Y + lateral shift; collapse toward center when zone overloaded.
    // 中文：Y: 阵型 Y + 横向平移, 区域过载时向中路收缩。
    //
    const double def_line_x = tactical::getDefensiveLineX( wm, ball_pos.x );
    const double def_shift_y = tactical::getDefensiveShiftY( wm );

    // DM positioning: check if ball is threatening our defense
    // 中文：DM 站位: 检查球是否威胁我方防线
    const Vector2D our_goal = ServerParam::i().ourTeamGoalPos();
    const double ball_dist_to_goal = ball_pos.dist( our_goal );
    const double pen_len = ServerParam::i().penaltyAreaLength();

    double dm_x;
    if ( ball_dist_to_goal < 2.0 * pen_len && ball_pos.x < 0.0 )
    {
        // DM retreat: position between ball and defensive line
        // 中文：DM 回撤: 站位于球与防线之间
        // v14 FIX-D1: DM anchors more to defensive line, less to ball
        // 中文：v14 FIX-D1: DM 更锚定防线，减少跟球权重
        // DM = ball_x * 0.15 + def_line_x * 0.85 + 2m forward
        // 中文：DM = 球位 × 0.15 + 防线 × 0.85 + 前推 2m
        // P0-A (07-23): 前推 2.0→1.0，DM 回撤时更贴防线，填补 CB 前方屏障、协防真空。
        dm_x = ball_pos.x * 0.15 + def_line_x * 0.85 + 1.0;
        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) DM retreat: ball_dist=%.1f dm_x=%.1f",
                      ball_dist_to_goal, dm_x );
    }
    else
    {
        // v14 micro-tune: DM 4m ahead of defensive line (was 7m, too far from CB)
        // 中文：v14 微调: DM 在防线前方 4m（原 7m，离 CB 太远）
        dm_x = def_line_x + 4.0;
    }

    // Clamp X range
    // 中文：钳制 X 范围
    if ( dm_x < DM_X_MIN ) dm_x = DM_X_MIN;
    if ( dm_x > DM_X_MAX ) dm_x = DM_X_MAX;

    // DM must always stay at least 2m behind the ball
    // 中文：后腰必须始终在球后方至少 2m
    if ( dm_x > ball_pos.x - 2.0 )
    {
        dm_x = ball_pos.x - 2.0;
    }

    // v14 FIX-D1 cap: DM never shallower than -18 (must be AFTER all dm_x assignments)
    // 中文：v14 FIX-D1 上限: DM 不超过 -18（必须在所有 dm_x 赋值之后）
    // P0-A (07-23): 封顶 -18→-21，DM 静息更深（实测均值 -15.1 过浅），填补 CB-GK 真空的中场层。
    // Fix: the -21 cap used to apply in EVERY situation, so while attacking
    // (ball deep in the opponent half) the DM stayed 20m+ behind the front
    // line and second balls went unclaimed. Now the deep cap only guards the
    // defensive phase; in possession the DM may advance to just past halfway
    // to connect the lines (still capped by DM_X_MAX and the ball rule).
    // 中文：修复：-21 封顶原先无条件生效，进攻时（球在对方半场深处）DM 仍
    // 落后锋线 20m+，二次球无人保护。现在深位封顶只在防守阶段生效；
    // 控球时 DM 可推进到刚过中线串联（仍受 DM_X_MAX 与球规则约束）。
    if ( ball_pos.x < 0.0 )
    {
        if ( dm_x > DM_SHALLOW_CAP_X ) dm_x = DM_SHALLOW_CAP_X;
    }
    else
    {
        if ( dm_x > 2.0 ) dm_x = 2.0;
        // attacking anchor: just past halfway to shield counters
        // 中文：进攻锚点: 刚过中线，兼顾保护反击
    }

    // Y: formation Y + lateral shift
    // 中文：Y: 阵型 Y + 横向平移
    const double home_y = home_pos.y;
    double target_y = home_y + def_shift_y;

    // Zone overload detection: too many opponents within 15m of DM -> contract to center
    // 中文：区域过载检测: DM 周围 15m 内对手过多 → 向中路收缩
    if ( tactical::isDefensiveOverload( wm, Vector2D( dm_x, target_y ), 15.0 ) )
    {
        // Shift 40% toward the center
        // 中文：向中路收缩 40%
        target_y *= 0.6;
        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) DM overload → contract to center y=%.1f",
                      target_y );
    }

    // Clamp Y to [-15, 15]
    // 中文：将 Y 钳制在 [-15, 15]
    if ( target_y < -DM_TARGET_Y_MAX_ABS ) target_y = -DM_TARGET_Y_MAX_ABS;
    if ( target_y >  DM_TARGET_Y_MAX_ABS ) target_y =  DM_TARGET_Y_MAX_ABS;

    Vector2D base_target( dm_x, target_y );

    // --- Convert to offset relative to formation position (offset) ---
    // 中文：─── 转换为相对阵型位置的偏移(offset) ───
    Vector2D offset = base_target - home_pos;

    double max_offset_x = TacticalContext::getRoleMaxOffsetX( tactical_role );
    double max_offset_y = TacticalContext::getRoleMaxOffsetY( tactical_role );

    /*------------------------------------------------------------------*/
    // 3.5) tactical role offset (bounded)
    // 中文：3.5) 战术角色偏移（有界）
    //
    if ( tactical_role == TACTICAL_BALL_CHASER )
    {
        // Defensive midfielder (DM) BALL_CHASER enhancement: smart approach angle
        // 中文：后腰 BALL_CHASER 增强：智能接近角度
        // DM is the first line of defense - block the central passing lane
        // 中文：后腰是第一道防线 —— 封堵中路传球线路
        if ( wm.existKickableOpponent() )
        {
            const Vector2D goal_dir = ServerParam::i().ourTeamGoalPos() - ball_pos;
            double bg_dist = goal_dir.r();
            if ( bg_dist < 0.1 ) bg_dist = 0.1;
            // Position 4m on the goal side (DM stays deeper than the center back)
            // 中文：在球门侧 4m 处站位（后腰比中后卫更靠后）
            Vector2D chase_pos = ball_pos + ( goal_dir / bg_dist ) * 4.0;
            // Also bias toward center on the Y axis
            // 中文：同时偏向中路 Y 轴
            chase_pos.y *= 0.7;
            offset = chase_pos - home_pos;
        }
        else
        {
            offset = ball_pos - home_pos;
        }

        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) BALL_CHASER offset=(%.1f, %.1f)",
                      offset.x, offset.y );
        agent->debugClient().addMessage( "DM_Chase" );
    }
    else if ( tactical_role == TACTICAL_PRESSER )
    {
        // PRESSER: move toward ball to press and block central lanes
        // 中文：PRESSER：朝球移动逼抢，封堵中路线路
        Vector2D press_target = ball_pos;
        if ( wm.existKickableOpponent() )
        {
            const Vector2D goal_dir = ServerParam::i().ourTeamGoalPos() - ball_pos;
            double bg_dist = goal_dir.r();
            if ( bg_dist < 0.1 ) bg_dist = 0.1;
            press_target = ball_pos + ( goal_dir / bg_dist ) * 3.0;
            press_target.y *= 0.7;
            // bias toward center
            // 中文：偏向中心
        }
        offset = press_target - home_pos;
        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) PRESSER offset=(%.1f, %.1f)",
                      offset.x, offset.y );
        agent->debugClient().addMessage( "DM_Press" );
    }
    else if ( tactical_role == TACTICAL_COVER )
    {
        // Shift toward the formation - reduce X and Y offset
        // 中文：向阵型收缩 —— 减小 X 与 Y 偏移
        offset.x = dm_x * 0.7 + home_pos.x * 0.3 - home_pos.x;
        offset.y *= 0.5;

        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) COVER offset=(%.1f, %.1f)",
                      offset.x, offset.y );
        agent->debugClient().addMessage( "DM_Cover" );
    }

    // --- Clamp offset within this role's max allowed range ---
    // 中文：─── 将偏移钳制在本角色允许的最大范围内 ───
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
            wm, self_unum, home_pos + offset );
        offset = voronoi_pos - home_pos;
    }

    // --- Formation elasticity decay ---
    // 中文：─── 阵型弹性衰减 ───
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

    // coordinated cover offset (decentralized gap filling)
    // 中文：─── 协同补位偏移（去中心化补空）───
    Vector2D coord_offset = TacticalContext::computeGapFillOffset( wm, self_unum, tactical_role );

    // --- Final target point ---
    // 中文：─── 最终目标点 ───
    // --- Smart formation coverage (HOLD/SUPPORT/COVER) ---
    // 中文：─── 智能阵型覆盖（HOLD/SUPPORT/COVER）───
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

    /*------------------------------------------------------------------*/
    // 4) midfield press: only press in our half, within penalty area length distance
    // 中文：4) 中场逼抢: 仅在我方半场、禁区长度距离内逼抢 (DM 不能深入对方半场)
    if ( ! dm_low_stamina
         && ball_pos.x > -ServerParam::i().pitchHalfLength() * 0.6
         && ball_pos.x < DM_PRESS_MAX_BALL_X
         // v5.1: was 5.0, allow DM press in shooting zone
         // 中文：v5.1：原为 5.0，允许防守中场在射门区压迫
         // Only press when ball is in our half or near halfway
         // 中文：仅当球在我方半场或中圈附近时逼抢
         && wm.existKickableOpponent()
         && wm.ball().distFromSelf() < pen_len )
         // Press distance limited to penalty area length (was 15m)
         // 中文：逼抢距离限制在禁区长度内 (原 15m)
    {
        Vector2D press_offset = ball_pos - home_pos;
        // Clamp press target to our half (DM must not cross halfway)
        // 中文：将逼抢目标钳制在我方半场 (DM 不能越过中线)
        double max_press_x = 0.0 - home_pos.x;
        if ( press_offset.x > max_press_x ) press_offset.x = max_press_x;
        double px = TacticalContext::getRoleMaxOffsetX( TACTICAL_PRESSER );
        double py = TacticalContext::getRoleMaxOffsetY( TACTICAL_PRESSER );
        if ( press_offset.x >  px ) press_offset.x =  px;
        if ( press_offset.x < -px ) press_offset.x = -px;
        if ( press_offset.y >  py ) press_offset.y =  py;
        if ( press_offset.y < -py ) press_offset.y = -py;
        target_point = home_pos + press_offset + coord_offset;

        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) pressing opponent in their half" );
        agent->debugClient().addMessage( "DM_Press" );
    }

    /*------------------------------------------------------------------*/
    // 5) support movement: when teammate has ball, stand ~5m behind them
    // 中文：5) 支援跑位：队友持球时，站到其身后约 5m
    else if ( wm.existKickableTeammate()
         && ! wm.teammatesFromBall().empty() )
    {
        const PlayerObject * ball_holder = wm.teammatesFromBall().front();

        if ( ball_holder
             && ball_holder->distFromBall() < 3.0 )
        {
            Vector2D support_pos( ball_holder->pos().x - 5.0,
                                  ball_holder->pos().y * 0.6 );

            if ( support_pos.x < DM_SUPPORT_X_MIN ) support_pos.x = DM_SUPPORT_X_MIN;
            if ( support_pos.x > DM_SUPPORT_X_MAX ) support_pos.x = DM_SUPPORT_X_MAX;
            if ( support_pos.y < -DM_TARGET_Y_MAX_ABS ) support_pos.y = -DM_TARGET_Y_MAX_ABS;
            if ( support_pos.y >  DM_TARGET_Y_MAX_ABS ) support_pos.y =  DM_TARGET_Y_MAX_ABS;

            dlog.addText( Logger::TEAM,
                          __FILE__": (doMove) support play behind holder (%.1f, %.1f)",
                          support_pos.x, support_pos.y );
            agent->debugClient().addMessage( "DM_Support" );

            target_point = support_pos;
        }
    }

    /*------------------------------------------------------------------*/
    // 6) normal: Body_GoToPoint to target point
    // 中文：6) 常规：Body_GoToPoint 跑到目标点
    double dash_power = Strategy::get_normal_dash_power( wm, tactical_role );

    double dist_thr = 1.5;

    dlog.addText( Logger::TEAM,
                  __FILE__": (doMove) GoTo target=(%.1f, %.1f) dash=%.0f thr=%.1f",
                  target_point.x, target_point.y,
                  dash_power, dist_thr );

    agent->debugClient().addMessage( "DM_Move" );
    agent->debugClient().setTarget( target_point );
    agent->debugClient().addCircle( target_point, dist_thr );

    // Final field-boundary clamp (1m margin; standard pitch: x=[-51.5,51.5] y=[-33.5,33.5])
    // 中文：最终场地边界钳制（1m 余量；标准场：x=[-51.5,51.5] y=[-33.5,33.5]）
    // 审计修复⑤：ServerParam 派生，非标准球场自动适配
    const double dm_clamp_x = ServerParam::i().pitchHalfLength() - 1.0;
    const double dm_clamp_y = ServerParam::i().pitchHalfWidth()  - 0.5;
    if ( target_point.x < -dm_clamp_x ) target_point.x = -dm_clamp_x;
    if ( target_point.x >  dm_clamp_x ) target_point.x =  dm_clamp_x;
    if ( target_point.y < -dm_clamp_y ) target_point.y = -dm_clamp_y;
    if ( target_point.y >  dm_clamp_y ) target_point.y =  dm_clamp_y;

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
         && wm.ball().distFromSelf() < 20.0 )
    {
        agent->setNeckAction( new Neck_TurnToBall() );
    }
    else
    {
        agent->setNeckAction( new Neck_TurnToBallOrScan() );
    }
}
