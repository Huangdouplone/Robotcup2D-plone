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
 * 文件：role_side_half.cpp
 * 作用：实现边前卫/边路中场（SideHalf）战术角色的每周期决策逻辑。
 */

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "role_side_half.h"

#include "bhv_chain_action.h"
#include "bhv_basic_offensive_kick.h"

#include "fm_params.h"
#include "tactical_context.h"
#include "tactical_helpers.h"
#include "voronoi_positioning.h"
#include "formation_coverage.h"
#include "bhv_basic_tackle.h"
#include "strategy.h"

#include <rcsc/player/player_agent.h>
#include <rcsc/player/intercept_table.h>
#include <rcsc/player/debug_client.h>

#include <rcsc/common/logger.h>
#include <rcsc/common/server_param.h>

#include <rcsc/action/basic_actions.h>
#include <rcsc/action/body_go_to_point.h>
#include <rcsc/action/body_intercept.h>
#include <rcsc/action/neck_turn_to_ball_or_scan.h>
#include <rcsc/action/neck_turn_to_low_conf_teammate.h>

#include "neck_offensive_intercept_neck.h"
#include "neck_default_intercept_neck.h"

#include <algorithm>

using namespace rcsc;

const std::string RoleSideHalf::NAME( "SideHalf" );

/*-------------------------------------------------------------------*/
/*!
  \brief 角色自动注册：把 RoleSideHalf 注册到 SoccerRole 工厂（按 NAME 查找）
 */
namespace {
rcss::RegHolder role = SoccerRole::creators().autoReg( &RoleSideHalf::create,
                                                       RoleSideHalf::NAME );
}

/*-------------------------------------------------------------------*/
/*!
  \brief 每周期决策入口：可踢球则执行 doKick，否则执行 doMove
 */
bool
RoleSideHalf::execute( PlayerAgent * agent )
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
  \brief 持球出球（边前卫）：优先 chain action，否则基础进攻踢
 */
void
RoleSideHalf::doKick( PlayerAgent * agent )
{
    if ( Bhv_ChainAction().execute( agent ) )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (execute) do chain action" );
        agent->debugClient().addMessage( "ChainAction" );
        return;
    }

    Bhv_BasicOffensiveKick().execute( agent );
}

/*-------------------------------------------------------------------*/
/*!
  \brief 无球边路攻防跑位（边前卫）：抢断/拦截、动态站位、OVERLAP/SUPPORT/COVER/BALL_CHASER/PRESSER 偏移
 */
void
RoleSideHalf::doMove( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();

    // === tactical role evaluation ===
    // 中文：=== 战术角色评估 ===
    const int self_unum = wm.self().unum();
    const TacticalRole tactical_role = TacticalContext::instance().evaluate(
        wm, self_unum );
    agent->debugClient().addMessage( "SH_%s",
        TacticalContext::roleName( tactical_role ) );

    // --- 1. Tackle (reuse OH's tackle probability) ---
    // 中文：--- 1. 抢断（复用前腰的抢断概率）---
    if ( Bhv_BasicTackle( fm::tackleProb( fm::POS_OH ), 85.0 ).execute( agent ) )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": SideHalf tackle" );
        agent->debugClient().addMessage( "SideHalfTackle" );
        return;
    }

    // === BALL_CHASER: aggressive intercept ===
    // 中文：=== 球权追逐者：积极拦截 ===
    const int self_min = wm.interceptTable()->selfReachCycle();

    if ( tactical_role == TACTICAL_BALL_CHASER
         && ! wm.existKickableTeammate()
         && self_min <= 5
         && self_min <= wm.interceptTable()->teammateReachCycle() )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) BALL_CHASER intercept self_min=%d",
                      self_min );
        agent->debugClient().addMessage( "SH_ChaseInt" );
        Body_Intercept().execute( agent );
        agent->setNeckAction( new Neck_OffensiveInterceptNeck() );
        return;
    }

    // --- 2. Intercept ---
    // 中文：--- 2. 拦截 ---

    if ( self_min <= 4
         && ! wm.existKickableTeammate() )
    {
        const Vector2D home_pos = Strategy::i().getPosition( self_unum );
        const Vector2D intercept_est = wm.ball().inertiaPoint( self_min );
        const double chase_dist = intercept_est.dist( home_pos );

        if ( chase_dist < 15.0 || self_min <= 1 )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": SideHalf intercept self_min=%d chase=%.1f", self_min, chase_dist );
            agent->debugClient().addMessage( "SideHalfIntercept" );

            Body_Intercept().execute( agent );
            agent->setNeckAction( new Neck_OffensiveInterceptNeck() );
            return;
        }
    }

    // --- 3. Dynamic positioning ---
    // 中文：--- 3. 动态站位 ---
    const Vector2D home_pos = Strategy::i().getPosition( self_unum );
    const double home_x = home_pos.x;
    const double home_y = home_pos.y;
    const Vector2D ball_pos = wm.ball().pos();

    // X: track ball position relative to home position
    // 中文：X：相对 home 位置追踪球的位置
    double target_x = home_x + ( ball_pos.x - home_x ) * 0.4;

    // Clamp X to [-30, 35]
    // 中文：将 X 钳制在 [-30, 35]
    if ( target_x < -30.0 ) target_x = -30.0;
    if ( target_x >  35.0 ) target_x =  35.0;

    // Fall back to defend when ball in our half
    // 中文：球在我方半场时回撤防守
    if ( ball_pos.x < -5.0 )
    {
        target_x -= 3.0;
    }

    // Push up and overlap when ball enters attacking third
    // 中文：球进入进攻三区时前压插上
    if ( ball_pos.x > 20.0 )
    {
        target_x += 5.0;
    }

    // Offside constraint: do not exceed offside line
    // 中文：越位约束：不超过越位线
    if ( target_x > wm.offsideLineX() - 1.0 )
    {
        target_x = wm.offsideLineX() - 1.0;
    }

    // Y: keep flank width (home-weighted + ball influence)
    // 中文：Y：保持边路宽度（home 加权 + 球的影响）
    double target_y = home_y * 0.75 + ball_pos.y * 0.25;

    // Clamp Y to [-28, 28]
    // 中文：将 Y 钳制在 [-28, 28]
    if ( target_y < -28.0 ) target_y = -28.0;
    if ( target_y >  28.0 ) target_y =  28.0;

    Vector2D base_target( target_x, target_y );

    // --- Offset relative to formation position (offset) ---
    // 中文：─── 相对阵型位置的偏移(offset) ───
    Vector2D offset = base_target - home_pos;
    double max_offset_x = TacticalContext::getRoleMaxOffsetX( tactical_role );
    double max_offset_y = TacticalContext::getRoleMaxOffsetY( tactical_role );

    // --- Formation elasticity decay ---
    // 中文：─── 阵型弹性衰减 ───
    int role_duration = TacticalContext::instance().getRoleDuration( self_unum );
    double spring_decay = 1.0;
    if ( role_duration > 15 )       spring_decay = 0.75;
    else if ( role_duration > 5 )   spring_decay = 0.88;
    else                            spring_decay = 0.95;

    // --- 3.5 Tactical roles: SUPPORT / OVERLAP (offset model) ---
    // 中文：--- 3.5 战术角色：SUPPORT / OVERLAP（偏移模型）
    if ( tactical_role == TACTICAL_OVERLAP )
    {
        double overlap_x = std::min( target_x + 12.0, 38.0 );
        double overlap_y = ( home_y > 0 ? 28.0 : -28.0 );
        if ( overlap_x > wm.offsideLineX() - 1.0 )
            overlap_x = wm.offsideLineX() - 1.0;
        Vector2D overlap_target( overlap_x, overlap_y );
        offset = overlap_target - home_pos;

        if ( offset.x >  max_offset_x ) offset.x =  max_offset_x;
        if ( offset.x < -max_offset_x ) offset.x = -max_offset_x;
        if ( offset.y >  max_offset_y ) offset.y =  max_offset_y;
        if ( offset.y < -max_offset_y ) offset.y = -max_offset_y;

        // OVERLAP attacking overlap no decay
        // 中文：OVERLAP 进攻套边不衰减
        offset *= 1.0;

        Vector2D final_target = home_pos + offset;

        if ( final_target.x > 51.5 ) final_target.x = 51.5;
        if ( final_target.y > 33.5 ) final_target.y = 33.5;
        if ( final_target.y < -33.5 ) final_target.y = -33.5;

        dlog.addText( Logger::TEAM,
                      __FILE__": SH OVERLAP to (%.1f, %.1f)",
                      final_target.x, final_target.y );
        agent->debugClient().addMessage( "SH_Ovlap" );

        if ( ! Body_GoToPoint( final_target, 1.5,
                               ServerParam::i().maxDashPower()
                               ).execute( agent ) )
        {
            Body_TurnToBall().execute( agent );
        }
        agent->setNeckAction( new Neck_TurnToBall() );
        return;
    }
    else if ( tactical_role == TACTICAL_SUPPORT )
    {
        Vector2D support_target( wm.ball().pos().x - 5.0, target_y );
        if ( support_target.x < -30.0 ) support_target.x = -30.0;
        offset = support_target - home_pos;

        if ( offset.x >  max_offset_x ) offset.x =  max_offset_x;
        if ( offset.x < -max_offset_x ) offset.x = -max_offset_x;
        if ( offset.y >  max_offset_y ) offset.y =  max_offset_y;
        if ( offset.y < -max_offset_y ) offset.y = -max_offset_y;

        offset *= spring_decay;

        Vector2D final_target = home_pos + offset;

        if ( final_target.x > 51.5 ) final_target.x = 51.5;
        if ( final_target.y > 33.5 ) final_target.y = 33.5;
        if ( final_target.y < -33.5 ) final_target.y = -33.5;

        dlog.addText( Logger::TEAM,
                      __FILE__": SH SUPPORT to (%.1f, %.1f)",
                      final_target.x, final_target.y );
        agent->debugClient().addMessage( "SH_Supp" );

        if ( ! Body_GoToPoint( final_target, 2.0,
#ifdef FM_ENABLE_MOVE_FIX
                               Strategy::get_normal_dash_power( wm )
                               * ( wm.self().stamina() > 0.5 * ServerParam::i().staminaMax()
                                   ? 1.0 : 0.9 )
#else
                               Strategy::get_normal_dash_power( wm ) * 0.9
#endif
                               ).execute( agent ) )
        {
            Body_TurnToBall().execute( agent );
        }
        agent->setNeckAction( new Neck_TurnToBallOrScan() );
        return;
    }
    else if ( tactical_role == TACTICAL_COVER )
    {
        // COVER: SH drops to cover, moves toward defensive line
        // 中文：COVER: SH 回撤补位, 向防线靠拢
        const double def_line_x = tactical::getDefensiveLineX( wm, ball_pos.x );
        double cover_x = def_line_x + 4.0;
        if ( cover_x < -28.0 ) cover_x = -28.0;
        if ( cover_x >  5.0 ) cover_x = 5.0;
        double cover_y = home_y * 0.7;
        // Shift 30% toward the center
        // 中文：向中路收缩 30%
        Vector2D cover_target( cover_x, cover_y );
        offset = cover_target - home_pos;

        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) COVER to (%.1f, %.1f)",
                      cover_target.x, cover_target.y );
        agent->debugClient().addMessage( "SH_Cover" );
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
        agent->debugClient().addMessage( "SH_Chase" );
    }
    else if ( tactical_role == TACTICAL_PRESSER )
    {
        Vector2D press_target = ball_pos;
        if ( wm.existKickableOpponent() )
        {
            const Vector2D our_goal = ServerParam::i().ourTeamGoalPos();
            Vector2D ball_to_goal = our_goal - ball_pos;
            double bg_dist = ball_to_goal.r();
            if ( bg_dist < 0.1 ) bg_dist = 0.1;
            press_target = ball_pos + ( ball_to_goal / bg_dist ) * 2.5;
        }
        offset = press_target - home_pos;
        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) PRESSER offset=(%.1f,%.1f)",
                      offset.x, offset.y );
        agent->debugClient().addMessage( "SH_Press" );
    }

    // --- Apply offset clamp ---
    // 中文：─── 应用偏移钳制 ───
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

    // But no decay for BALL_CHASER/PRESSER—chase offset must stay
    // 中文：但对 BALL_CHASER / PRESSER 不衰减——追球偏移必须保持
    if ( tactical_role != TACTICAL_BALL_CHASER
         && tactical_role != TACTICAL_PRESSER
         && tactical_role != TACTICAL_OVERLAP
         && tactical_role != TACTICAL_FINISH )
    {
        offset *= spring_decay;
    }

    // coordinated cover offset (decentralized gap filling)
    // 中文：─── 协同补位偏移（去中心化补空）───
    Vector2D coord_offset = TacticalContext::computeGapFillOffset( wm, self_unum, tactical_role );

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

    const double dash_power = Strategy::get_normal_dash_power( wm );

    dlog.addText( Logger::TEAM,
                  __FILE__": SideHalf target=(%.1f %.1f) home=(%.1f %.1f) ball=(%.1f %.1f)",
                  target.x, target.y, home_x, home_y, ball_pos.x, ball_pos.y );

    agent->debugClient().addMessage( "SideHalfMove" );
    agent->debugClient().setTarget( target );

    // Final field-boundary clamp (field range: x=[-52.5,52.5] y=[-34,34])
    // 中文：最终场地边界钳制（球场范围：x=[-52.5,52.5] y=[-34,34]）
    Vector2D clamped_target = target;
    if ( clamped_target.x < -51.5 ) clamped_target.x = -51.5;
    if ( clamped_target.x >  51.5 ) clamped_target.x =  51.5;
    if ( clamped_target.y < -33.5 ) clamped_target.y = -33.5;
    if ( clamped_target.y >  33.5 ) clamped_target.y =  33.5;

    // --- 4. Normal movement: move to target point ---
    // 中文：--- 4. 常规跑位：移动到目标点 ---
    if ( ! Body_GoToPoint( clamped_target, 2.0, dash_power ).execute( agent ) )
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
