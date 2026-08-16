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
#include "fm_intercept.h"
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

namespace {

    //=============================================================================
    // 基线调优坐标阈值（审计修复 2026-08-05 ⑤：消除裸坐标，数值保持不变）
    // Baseline-tuned coordinate thresholds (audit fix ⑤: no bare coords, values preserved).
    // 均为 26.7.20 基线调优值；非标准球场需另行按 ServerParam 调整。
    const double CB_INTERCEPT_DEF_THIRD_X   = -25.0;  // 拦截点处于防守三区的加分/减分界线
    const double CB_INTERCEPT_MAX_ADVANCE_X = -15.0;  // 拦截点不得超过 x=-15（防 CB 前压离位）
    const double CB_INTERCEPT_MAX_HOME_DIST =  18.0;  // 拦截点须在 home 位置 18m 内
    const double CB_GK_HANDOFF_BOX_HALF_Y   =  16.5;  // 深区交 GK 的 |y| 界（窄于禁区半宽 20.16，基线调优值）
    const double CB_ACTIVE_AREA_RX          =  10.0;  // 活跃区椭圆 x 半轴
    const double CB_ACTIVE_AREA_RY          =   8.0;  // 活跃区椭圆 y 半轴
    const double CB_DEEP_BOX_X              = -42.0;  // 紧急封堵深区阈值（交 GK 处理）
    const double CB_DEEP_BOX_HALF_Y         =  12.0;  // 紧急封堵深区 |y| 阈值
    const double CB_BALL_DEEP_THIRD_X       = -20.0;  // 球深入防守三区：守线加分界线
    const double CB_BASE_TARGET_X_MAX       =  12.0;  // 越位陷阱上限：基础目标 x 封顶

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
    // 1) tackle: use FM-database-exported center-back tackle probability (tackleProb(POS_CB))
    // 中文：1) 抢断：使用 FM 数据库导出的中后卫抢断概率（tackleProb(POS_CB)）
    // v5.1: skip tackle within 25m of our goal to avoid penalty-area fouls
    // 中文：v5.1: 距我方球门 25m 内不铲球，避免禁区犯规
    if ( wm.ball().pos().dist( ServerParam::i().ourTeamGoalPos() ) > 25.0
         && Bhv_BasicTackle( fm::tackleProb( fm::POS_CB ), 70.0 ).execute( agent ) )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) tackle" );
        return;
    }

    /*--------------------------------------------------------*/
    // 2) intercept -- only if self can reach within <= 2 cycles,
    // 中文：2) 拦截 —— 仅当自己能在 <= 2 周期到达、
    // and the interception point is within 8m of the home position,
    // 中文：且拦截点在 home 位置 8m 内、
    // and the interception point is behind the ball (or near it), execute
    // 中文：且拦截点在球后方（或接近球）时执行
    // fm::selfReachCycleFast() = null-safe wrapper (reuse of fm_intercept helper)
    // 中文：fm::selfReachCycleFast() = 空指针安全封装（复用 fm_intercept 辅助函数）
    const int self_min = fm::selfReachCycleFast( wm );
    const Vector2D home_pos = Strategy::i().getPosition( self_unum );
    const Vector2D ball_pos = wm.ball().pos();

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
             && self_min <= 10 )
        {
            const Vector2D intercept_est = wm.ball().inertiaPoint( self_min );
            // Don't intercept deep in our penalty area (let GK handle)
            // 中文：不在禁区深处拦截（交给门将处理）
            const bool deep_in_box = ( intercept_est.x < CB_DEEP_BOX_X
                                       && std::fabs( intercept_est.y ) < CB_DEEP_BOX_HALF_Y );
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

    // ================================================================
    // v14 WrightEagle-inspired: BEHAVIOR COMPETITION MODEL
    // 中文：v14 借鉴 WrightEagle: 行为竞争模型
    // Instead of if-return priority (intercept always wins over position),
    // compute utility scores for competing behaviors and select the best.
    // 中文：不再用 if-return 优先级链（拦截总优先于站位），
    // 而是为竞争行为计算效用分数，选最优者执行。
    // ================================================================
    {
        const Vector2D our_goal = ServerParam::i().ourTeamGoalPos();
        const double ball_speed = wm.ball().vel().r();

        // --- Intercept Utility ---
        // 中文：--- 拦截效用 ---
        double intercept_score = 0.0;
        if ( ! wm.existKickableTeammate() && self_min <= 5 )
        {
            // v15 Phase1.3: use fm::selfInterceptValue for accurate arrival pos + stamina
            // 中文：v15 Phase1.3: 使用 fm::selfInterceptValue 获取精确到达位置+体力
            const fm::InterceptValue iv = fm::selfInterceptValue( wm );
            const Vector2D intercept_est = iv.valid
                ? iv.arrival_pos
                : wm.ball().inertiaPoint( self_min );
            const double dist_from_home = intercept_est.dist( home_pos );
            const double dist_from_goal = intercept_est.dist( our_goal );

            intercept_score = 80.0;
            intercept_score -= self_min * 8.0;            // faster reach = better
            intercept_score -= dist_from_home * 2.5;      // far from home = costly
            intercept_score += ( intercept_est.x < CB_INTERCEPT_DEF_THIRD_X ) ? 20.0 : -30.0;  // def third
            intercept_score += ( dist_from_goal < 20.0 ) ? 15.0 : 0.0;      // goal threat
            intercept_score += ( ball_speed > 1.5 ) ? 10.0 : 0.0;           // fast ball

            // v15: stamina cost penalty — expensive intercepts are less attractive
            // 中文：v15: 体力代价惩罚 — 高消耗拦截吸引力降低
            if ( iv.valid )
            {
                intercept_score -= iv.stamina_cost * 15.0;
            }

            // v14 VirtualSelf: return cost — cycles needed to get back to def line after intercept
            // 中文：v14 VirtualSelf: 回位代价 — 拦截后回到防线需要的周期数
            // Predicts future self-position and penalizes leaving the line for too long
            // 中文：预测未来自身位置，惩罚离位过久
            const double def_line_x_local = tactical::getDefensiveLineX( wm, ball_pos.x );
            const double return_dist = std::fabs( intercept_est.x - def_line_x_local );
            const int return_cycles = static_cast<int>( return_dist / 1.0 );  // ~1.0 m/cycle avg
            intercept_score -= return_cycles * 3.0;  // each cycle away costs 3 points

            // v15: scale by observation reliability (success_prob)
            // 中文：v15: 按观测可靠度缩放（成功概率）
            if ( iv.valid )
            {
                intercept_score *= iv.success_prob;
            }

            // Hard constraints: zero score if violated
            // 中文：硬约束：违反则分数归零
            if ( intercept_est.x > CB_INTERCEPT_MAX_ADVANCE_X ) intercept_score = 0.0;   // never past -15
            if ( dist_from_home > CB_INTERCEPT_MAX_HOME_DIST ) intercept_score = 0.0;    // never >18m from home
            // GK handles deep box
            // 深区交 GK：禁区线内侧 0.5m（标准场 = -36.5，ServerParam 派生，审计修复⑤）
            const double gk_handoff_box_x
                = -( ServerParam::i().pitchHalfLength()
                     - ServerParam::i().penaltyAreaLength() + 0.5 );
            if ( intercept_est.x < gk_handoff_box_x
                 && std::fabs( intercept_est.y ) < CB_GK_HANDOFF_BOX_HALF_Y )
                intercept_score = 0.0;
        }

        // --- Position Utility (holding defensive line) ---
        // 中文：--- 站位效用（守住防线）---
        double position_score = 50.0;  // base: holding position is always decent
        if ( wm.existKickableOpponent() && ball_pos.x < 0.0 )
            position_score += 20.0;   // opponent in our half → defense valuable
        if ( ball_pos.x < CB_BALL_DEEP_THIRD_X )
            position_score += 15.0;   // ball deep in our third → must hold line
        // Reward line integrity: CB at defensive line keeps CB-GK gap small
        const double def_line_x = tactical::getDefensiveLineX( wm, ball_pos.x );
        const double my_gap = std::fabs( wm.self().pos().x - def_line_x );
        position_score += std::max( 0.0, 10.0 - my_gap );  // closer to line = better

        // --- Decision: intercept only if clearly better ---
        // 中文：--- 决策：仅当拦截明显优于站位时执行 ---
        if ( intercept_score > position_score && intercept_score > 40.0 )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": (doMove) COMPETITION: intercept wins (%.1f > %.1f)",
                          intercept_score, position_score );
            agent->debugClient().addMessage( "CB_WinInt(%.0f>%.0f)", intercept_score, position_score );
            Body_Intercept().execute( agent );
            agent->setNeckAction( new Neck_OffensiveInterceptNeck() );
            return;
        }
        // Otherwise: fall through to defensive line positioning
        // 中文：否则：继续走防线站位逻辑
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
    if ( base_target_x > CB_BASE_TARGET_X_MAX ) base_target_x = CB_BASE_TARGET_X_MAX;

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
        // PRESSER enhancement: block forward passing lanes
        // 中文：PRESSER 增强：封堵向前传球线路
        // stand between ball holder and our goal, not just toward ball
        // 中文：站在持球者与我方球门之间，而非仅朝球方向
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
                // Position 2m on the opponent goal side -> block forward passes
                // 中文：在对手球门侧 2m 处站位 → 封堵向前传球
                press_target = opp->pos() + ( opp_to_goal / dist ) * 2.0;
            }
        }

        Vector2D press_offset = press_target - home_pos;
        // Do not cross past the ball
        // 中文：不要越过球
        if ( press_offset.x > ( ball_pos.x + 2.0 - home_pos.x ) )
            press_offset.x = ball_pos.x + 2.0 - home_pos.x;
        offset.x = press_offset.x;
        offset.y = press_offset.y * 0.7;
        // reduce lateral deviation
        // 中文：减小横向偏差

        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) PRESSER offset=(%.1f,%.1f)",
                      offset.x, offset.y );
        agent->debugClient().addMessage( "CB_Press_TC" );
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
        // v14 G2.5: MARK upgraded — position on passing lane (ball→opp line)
        // 中文：v14 G2.5: MARK 升级 — 站在传球线路上（球→对手连线）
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
            else if ( ball_to_opp < 12.0 ) mark_dist = 1.5;
            else                           mark_dist = 2.5;

            const Vector2D to_goal = goal - opp_pos;
            const double to_goal_len = to_goal.r();

            if ( to_goal_len > 1.0 && ball_to_opp > 0.5 )
            {
                // v14 G2.5: 60% pass-lane (ball→opp) + 40% goal-side
                // 中文：v14 G2.5: 60% 传球线路（球→对手）+ 40% 球门侧
                const Vector2D ball_to_opp_dir = ( opp_pos - ball_pos ) / ball_to_opp;
                const Vector2D goal_dir = to_goal / to_goal_len;

                // Pass-lane position: between ball and opponent, near opponent
                // 中文：传球线路位置：在球和对手之间，靠近对手
                const Vector2D pass_lane_pos = opp_pos - ball_to_opp_dir * mark_dist;
                // Goal-side position (original)
                // 中文：球门侧位置（原始）
                const Vector2D goal_side_pos = opp_pos + goal_dir * mark_dist;

                // Blend: 60% pass-lane + 40% goal-side
                // 中文：混合：60% 传球线路 + 40% 球门侧
                Vector2D mark_pos = pass_lane_pos * 0.6 + goal_side_pos * 0.4;

                // 审计修复⑤：ServerParam 派生（标准场 = ±51.0 / ±33.0，数值不变）
                const double mark_clamp_x = ServerParam::i().pitchHalfLength() - 1.5;
                const double mark_clamp_y = ServerParam::i().pitchHalfWidth()  - 1.0;
                if ( mark_pos.x < -mark_clamp_x ) mark_pos.x = -mark_clamp_x;
                if ( mark_pos.x >  mark_clamp_x ) mark_pos.x =  mark_clamp_x;
                if ( mark_pos.y < -mark_clamp_y ) mark_pos.y = -mark_clamp_y;
                if ( mark_pos.y >  mark_clamp_y ) mark_pos.y =  mark_clamp_y;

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

    // v14 WrightEagle-inspired: ACTIVE AREA elliptical constraint (replaces flat hard cap)
    // 中文：v14 借鉴 WrightEagle: 活跃区域椭圆约束（替代平面硬帽）
    // Fix: the ellipse used to clamp ALL targets unconditionally, which cut off
    // chase/press/mark destinations far from home — the back line could never
    // reach a ball 15m outside the ellipse. Now only positioning roles are
    // confined; ball-directed roles keep their full role-cap reach.
    // 中文：修复：原先无条件裁剪所有目标点，追球/逼抢/盯人目标超出椭圆即被
    // 掐断（后卫永远追不出 home 周围 10m）。现在仅站位类角色受限，
    // 指向球的角色保留其角色偏移上限的完整可达范围。
    if ( tactical_role != TACTICAL_BALL_CHASER
         && tactical_role != TACTICAL_PRESSER
         && tactical_role != TACTICAL_MARK
         && ! wm.existKickableTeammate() )
    {
        const double dx = target_point.x - home_pos.x;
        const double dy = target_point.y - home_pos.y;
        const double rx = CB_ACTIVE_AREA_RX;  // x semi-axis (home+10 = max forward reach ≈ -15)
        const double ry = CB_ACTIVE_AREA_RY;  // y semi-axis
        const double ellipse_val = ( dx * dx ) / ( rx * rx ) + ( dy * dy ) / ( ry * ry );
        if ( ellipse_val > 1.0 )
        {
            // Project back to ellipse boundary
            // 中文：投影回椭圆边界
            const double scale = 1.0 / std::sqrt( ellipse_val );
            target_point.x = home_pos.x + dx * scale;
            target_point.y = home_pos.y + dy * scale;
        }
    }

    // Final field-boundary clamp (1m margin; standard pitch: x=[-51.5,51.5] y=[-33.5,33.5])
    // 中文：最终场地边界钳制（1m 余量；标准场：x=[-51.5,51.5] y=[-33.5,33.5]）
    // 审计修复⑤：ServerParam 派生，非标准球场自动适配
    const double cb_clamp_x = ServerParam::i().pitchHalfLength() - 1.0;
    const double cb_clamp_y = ServerParam::i().pitchHalfWidth()  - 0.5;
    if ( target_point.x < -cb_clamp_x ) target_point.x = -cb_clamp_x;
    if ( target_point.x >  cb_clamp_x ) target_point.x =  cb_clamp_x;
    if ( target_point.y < -cb_clamp_y ) target_point.y = -cb_clamp_y;
    if ( target_point.y >  cb_clamp_y ) target_point.y =  cb_clamp_y;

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
