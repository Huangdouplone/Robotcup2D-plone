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
 * 文件：role_center_forward.cpp
 * 作用：实现中锋（CenterForward）战术角色的每周期决策逻辑。
 */

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "role_center_forward.h"

#include "fm_params.h"
#include "tactical_context.h"
#include "tactical_helpers.h"
#include "voronoi_positioning.h"
#include "formation_coverage.h"
#include "bhv_basic_tackle.h"
#include "strategy.h"
#include "bhv_chain_action.h"
#include "bhv_basic_offensive_kick.h"
#include "bhv_strict_check_shoot.h"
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
#include <rcsc/action/body_kick_one_step.h>
#include <rcsc/action/neck_turn_to_ball.h>
#include <rcsc/action/neck_turn_to_ball_or_scan.h>
#include <rcsc/action/neck_turn_to_low_conf_teammate.h>

#include <cmath>

using namespace rcsc;

const std::string RoleCenterForward::NAME( "CenterForward" );

/*-------------------------------------------------------------------*/
/*!
  \brief 角色自动注册：把 RoleCenterForward 注册到 SoccerRole 工厂（按 NAME 查找）
 */
namespace {
rcss::RegHolder role = SoccerRole::creators().autoReg( &RoleCenterForward::create,
                                                       RoleCenterForward::NAME );
}

/*-------------------------------------------------------------------*/
/*!
  \brief 每周期决策入口：可踢球则执行 doKick，否则执行 doMove
 */
bool
RoleCenterForward::execute( PlayerAgent * agent )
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
  \brief 持球出球（中锋）：优先射门，其次 chain action，最后基础进攻踢
 */
void
RoleCenterForward::doKick( PlayerAgent * agent )
{
    // ============================================================
    // 1) try shooting first -- if in attacking third (x>20), check shootability first
    // 中文：1) 优先尝试射门 — 只要在进攻三区(x>20)就先检查能否射门
    // ============================================================
    if (agent->world().self().pos().x > 20.0
        && Bhv_StrictCheckShoot().execute(agent)) {
        dlog.addText(Logger::TEAM, __FILE__": (doKick) CF shoot!");
        agent->debugClient().addMessage("CF_ShootFirst");
        return;
    }

    // ============================================================
    // 2) Chain action -- unified shoot/pass/dribble planning
    // 中文：2) Chain action —— 统一的射门/传球/盘带规划
    // ============================================================
    if ( Bhv_ChainAction().execute( agent ) )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (doKick) chain action" );
        agent->debugClient().addMessage( "CF_ChainAction" );
        return;
    }

    // ============================================================
    // 3) fallback: basic offensive kick (Fallback)
    // 中文：3) 兜底：基础进攻踢（Fallback）
    // ============================================================
    Bhv_BasicOffensiveKick().execute( agent );
}

/*-------------------------------------------------------------------*/
/*!
  \brief 无球进攻跑位（中锋）：动态站位、RUNNER/FINISH/SUPPORT、反击触发与正常跑位
 */
void
RoleCenterForward::doMove( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();

    // --- Position category: CF ---
    const int pos_cat = fm::POS_CF;

    // === tactical role evaluation ===
    // 中文：=== 战术角色评估 ===
    const TacticalRole tactical_role = TacticalContext::instance().evaluate(
        wm, wm.self().unum() );
    agent->debugClient().addMessage( "CF_%s",
        TacticalContext::roleName( tactical_role ) );

    // =========================================================
    // 1. tackle: use FM-exported tackle probability (center forward 0.49)
    // 中文：1. 抢断：使用 FM 导出的抢断概率（中锋 0.49）
    // =========================================================
    if ( Bhv_BasicTackle( fm::tackleProb( pos_cat ), 90.0 ).execute( agent ) )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) tackle" );
        return;
    }

    // =========================================================
    // 2. intercept: only when can reach quickly and ball is near front field
    // 中文：2. 拦截：仅当能快速到达且球在前场附近时执行
    // =========================================================
    const int self_min = wm.interceptTable()->selfReachCycle();

    // === BALL_CHASER: aggressive intercept ===
    // 中文：=== 球权追逐者：积极拦截 ===
    if ( tactical_role == TACTICAL_BALL_CHASER
         && ! wm.existKickableTeammate()
         && self_min <= 4
         && self_min <= wm.interceptTable()->teammateReachCycle() )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) BALL_CHASER intercept self_min=%d",
                      self_min );
        agent->debugClient().addMessage( "CF_ChaseInt" );
        Body_Intercept().execute( agent );
        agent->setNeckAction( new Neck_OffensiveInterceptNeck() );
        return;
    }

    if ( self_min <= 3 && wm.ball().pos().x < 5.0
         && ! wm.existKickableTeammate() )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) intercept self_min=%d ball.x=%.1f",
                      self_min, wm.ball().pos().x );
        agent->debugClient().addMessage( "CF_Intercept" );

        Body_Intercept().execute( agent );
        agent->setNeckAction( new Neck_OffensiveInterceptNeck() );
        return;
    }

    // =========================================================
    // 3. dynamic positioning -- based on offset model
    // 中文：3. 动态站位 —— 基于偏移量(offset)模型
    // =========================================================
    const double ball_x = wm.ball().pos().x;
    const double ball_y = wm.ball().pos().y;
    const Vector2D ball_pos = wm.ball().pos();
    // Add ball position vector definition
    // 中文：添加球位置向量定义
    const Vector2D home_pos = Strategy::i().getPosition( wm.self().unum() );

    // --- X coordinate: strongly anchored to formation, ball only a slight tracking correction ---
    // 中文：--- X 坐标：强烈锚定阵型，球仅作轻微追踪修正 ---
    // v14 FIX-B1: CF tracks ball more aggressively, never retreats to our half
    // 中文：v14 FIX-B1: CF 更积极跟球，永不回我方半场
    double cf_x = home_pos.x * 0.50 + ( ball_x + 5.0 ) * 0.50;

    if ( cf_x < 5.0 ) cf_x = 5.0;
    if ( cf_x > 42.0 ) cf_x = 42.0;

    if ( ball_x > 25.0 )
        cf_x += 5.0;

    // v14 micro-tune: Offside offset -1.0 → -0.3 (CF rides the offside line)
    // 中文：v14 微调: 越位偏移 -1.0 → -0.3（CF 贴着越位线站位）
    const double offside_x = wm.offsideLineX() - 0.3;
    if ( cf_x > offside_x )
        cf_x = offside_x;

    // v14 FIX-B3: CF forward run — expanded trigger to ball_x > -35
    // 中文：v14 FIX-B3: CF 前插 — 触发条件放宽到 ball_x > -35
    if ( wm.existKickableTeammate() && ball_x > -35.0 )
    {
        double last_opp_x = 52.0;
        for ( const auto & opp : wm.opponents() )
        {
            if ( opp.unum() == 1 ) continue;
            if ( opp.posCount() > 10 ) continue;
            if ( opp.pos().x < last_opp_x ) last_opp_x = opp.pos().x;
        }
        double run_x = std::min( last_opp_x - 1.5, 50.0 );
        // Respect offside line
        // 中文：尊重越位线
        if ( run_x > offside_x ) run_x = offside_x;
        cf_x = std::max( cf_x, run_x );
        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) CF_RUN_BEHIND last_opp_x=%.1f cf_x=%.1f",
                      last_opp_x, cf_x );
        agent->debugClient().addMessage( "CF_RunBehind" );
    }

    // v14 FIX-B2: CF pre-positioning — push up whenever opponent has ball and ball not too far forward
    // 中文：v14 FIX-B2: CF 预跑位 — 对手持球且球不太靠前时即前压
    if ( wm.existKickableOpponent() && ball_x < 10.0 && ! wm.existKickableTeammate() )
    {
        double ready_x = std::min( offside_x - 1.0, 30.0 );
        cf_x = std::max( cf_x, ready_x );
        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) CF_PRE_POSITION ready_x=%.1f", ready_x );
        agent->debugClient().addMessage( "CF_PrePos" );
    }

    // --- Y coordinate: pull away from ball to open a gap (formation-based) ---
    // 中文：--- Y 坐标：与球反向拉开空当（以阵型为主）---
    const double home_y = home_pos.y;
    double target_y = home_y * 0.85 + ( -ball_y ) * 0.15;

    // v12.3c P-d: When running behind, narrow Y toward center (home_y * 0.4)
    // 中文：v12.3c P-d: 前插时 Y 向中路收缩（home_y * 0.4）
    if ( wm.existKickableTeammate() && ball_x > -25.0 )
    {
        target_y = home_y * 0.4;
    }

    if ( target_y < -20.0 ) target_y = -20.0;
    if ( target_y > 20.0 ) target_y = 20.0;

    Vector2D base_target( cf_x, target_y );

    // v14 G2.3: CF shows for pass — when teammate has ball in opp half,
    // nudge toward goal to create passing lane and shooting readiness
    // 中文：v14 G2.3: CF 示位要球 — 队友在对方半场持球时，
    // 向球门方向微移创造传球通道和射门准备
    if ( wm.existKickableTeammate() && ball_x > 0.0 )
    {
        base_target.x += 3.0;  // push 3m toward goal
        base_target.y *= 0.7;  // narrow toward center (shooting corridor)
        agent->debugClient().addMessage( "CF_ShowPass" );
    }

    // --- Offset relative to formation position (offset) ---
    // 中文：─── 相对阵型位置的偏移(offset) ───
    Vector2D offset = base_target - home_pos;
    double max_offset_x = TacticalContext::getRoleMaxOffsetX( tactical_role );
    double max_offset_y = TacticalContext::getRoleMaxOffsetY( tactical_role );

    int role_duration = TacticalContext::instance().getRoleDuration( wm.self().unum() );
    double spring_decay = 1.0;
    if ( role_duration > 15 )       spring_decay = 0.75;
    else if ( role_duration > 5 )   spring_decay = 0.88;
    else                            spring_decay = 0.95;

    // =========================================================
    // 3.5 tactical roles: RUNNER / FINISH / SUPPORT (offset model)
    // 中文：3.5 战术角色：RUNNER / FINISH / SUPPORT（偏移模型）
    // =========================================================
    if ( tactical_role == TACTICAL_RUNNER )
    {
        double run_x = wm.offsideLineX() - 2.0;
        if ( run_x > 50.0 ) run_x = 50.0;
        Vector2D run_target( run_x, target_y );
        offset = run_target - home_pos;

        if ( offset.x >  max_offset_x ) offset.x =  max_offset_x;
        if ( offset.x < -max_offset_x ) offset.x = -max_offset_x;
        if ( offset.y >  max_offset_y ) offset.y =  max_offset_y;
        if ( offset.y < -max_offset_y ) offset.y = -max_offset_y;

        // RUNNER offensive dash does not decay
        // 中文：RUNNER 进攻冲刺不衰减
        offset *= 1.0;
        Vector2D final_target = home_pos + offset;

        if ( final_target.x > 51.5 ) final_target.x = 51.5;
        if ( final_target.y > 33.5 ) final_target.y = 33.5;
        if ( final_target.y < -33.5 ) final_target.y = -33.5;

        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) RUNNER sprint to (%.1f, %.1f)",
                      final_target.x, final_target.y );
        agent->debugClient().addMessage( "CF_Run" );


        if ( ! Body_GoToPoint( final_target, 1.0,
                               ServerParam::i().maxDashPower() * 0.8
                               ).execute( agent ) )
        {
            Body_TurnToBall().execute( agent );
        }
        agent->setNeckAction( new Neck_TurnToBall() );
        return;
    }
    else if ( tactical_role == TACTICAL_FINISH )
    {
        Vector2D finish_target( 42.0, target_y * 0.5 );
        offset = finish_target - home_pos;

        if ( offset.x >  max_offset_x ) offset.x =  max_offset_x;
        if ( offset.x < -max_offset_x ) offset.x = -max_offset_x;
        if ( offset.y >  max_offset_y ) offset.y =  max_offset_y;
        if ( offset.y < -max_offset_y ) offset.y = -max_offset_y;

        // FINISH attacking finish no decay
        // 中文：FINISH 进攻终结不衰减
        offset *= 1.0;
        Vector2D final_target = home_pos + offset;

        if ( final_target.x > 51.5 ) final_target.x = 51.5;
        if ( final_target.y > 33.5 ) final_target.y = 33.5;
        if ( final_target.y < -33.5 ) final_target.y = -33.5;

        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) FINISH to (%.1f, %.1f)",
                      final_target.x, final_target.y );
        agent->debugClient().addMessage( "CF_Finish" );


        if ( ! Body_GoToPoint( final_target, 1.5,
                               Strategy::get_normal_dash_power( wm )
                               ).execute( agent ) )
        {
            Body_TurnToBall().execute( agent );
        }
        agent->setNeckAction( new Neck_TurnToBall() );
        return;
    }
    else if ( tactical_role == TACTICAL_SUPPORT )
    {
        Vector2D support_target( wm.ball().pos().x - 8.0,
                                 target_y * 0.8 );
        if ( support_target.x < -5.0 ) support_target.x = -5.0;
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
                      __FILE__": (doMove) SUPPORT to (%.1f, %.1f)",
                      final_target.x, final_target.y );
        agent->debugClient().addMessage( "CF_Supp" );


        if ( ! Body_GoToPoint( final_target, 2.0,
                               Strategy::get_normal_dash_power( wm ) * 0.9
                               ).execute( agent ) )
        {
            Body_TurnToBall().execute( agent );
        }
        agent->setNeckAction( new Neck_TurnToBallOrScan() );
        return;
    }
    else if ( tactical_role == TACTICAL_BALL_CHASER )
    {
        if ( wm.existKickableOpponent() )
        {
            const Vector2D our_goal = ServerParam::i().ourTeamGoalPos();
            Vector2D ball_to_goal = our_goal - ball_pos;
            double bg_dist = ball_to_goal.r();
            if ( bg_dist < 0.1 ) bg_dist = 0.1;
            Vector2D chase_pos = ball_pos + ( ball_to_goal / bg_dist ) * 1.5;
            offset = chase_pos - home_pos;
        }
        else
        {
            offset = ball_pos - home_pos;
        }
        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) BALL_CHASER offset=(%.1f,%.1f)",
                      offset.x, offset.y );
        agent->debugClient().addMessage( "CF_Chase" );
    }
    else if ( tactical_role == TACTICAL_PRESSER )
    {
        // Front-field counter-press: dash straight at ball
        // 中文：前场反抢：直接向球冲刺
        Vector2D press_target = ball_pos;
        if ( wm.existKickableOpponent() )
        {
            const Vector2D our_goal = ServerParam::i().ourTeamGoalPos();
            Vector2D ball_to_goal = our_goal - ball_pos;
            double bg_dist = ball_to_goal.r();
            if ( bg_dist < 0.1 ) bg_dist = 0.1;
            press_target = ball_pos + ( ball_to_goal / bg_dist ) * 1.5;
        }
        offset = press_target - home_pos;
        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) PRESSER offset=(%.1f,%.1f)",
                      offset.x, offset.y );
        agent->debugClient().addMessage( "CF_Press" );
    }
    else if ( tactical_role == TACTICAL_COVER )
    {
        // CF COVER: drop to ~5m behind ball, ready for second ball
        // 中文：CF COVER：回撤到球后方约 5m，准备争抢第二点
        // X: stay 5m behind the ball, but not too deep past our half
        // 中文：X 取球后方 5m，但不退过本方半场太深
        double cover_x = ball_pos.x - 5.0;
        if ( cover_x < -10.0 ) cover_x = -10.0;
        if ( cover_x > 35.0 )  cover_x = 35.0;
        // Y: shift toward center (CF is already central), follow the ball slightly
        // 中文：Y 向中路靠拢（CF 本就居中），略微跟随球
        double cover_y = ball_pos.y * 0.3;
        if ( cover_y < -12.0 ) cover_y = -12.0;
        if ( cover_y >  12.0 ) cover_y =  12.0;
        Vector2D cover_target( cover_x, cover_y );
        offset = cover_target - home_pos;

        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) COVER offset=(%.1f,%.1f)",
                      offset.x, offset.y );
        agent->debugClient().addMessage( "CF_Cover" );
    }
    else if ( tactical_role == TACTICAL_HOLD_POSITION
              && ball_pos.x > -15.0 && ball_pos.x < 15.0
              && ! wm.existKickableTeammate() )
    {
        // CF drop to receive: when ball in midfield unpossessed, CF drops to offer vertical outlet
        // 中文：CF 回撤接球：球在中场无人持球时，CF 回撤提供纵向出球点
        double dropback_x = ball_pos.x + 8.0;
        if ( dropback_x < 5.0 )  dropback_x = 5.0;
        if ( dropback_x > 25.0 ) dropback_x = 25.0;
        double dropback_y = ball_pos.y * 0.3;
        // Slightly follow ball Y, but mostly centered
        // 中文：略跟球 Y，但居中为主
        if ( dropback_y < -8.0 ) dropback_y = -8.0;
        if ( dropback_y >  8.0 ) dropback_y =  8.0;
        Vector2D dropback_target( dropback_x, dropback_y );
        offset = dropback_target - home_pos;

        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) CF_DROPBACK to (%.1f, %.1f)",
                      dropback_x, dropback_y );
        agent->debugClient().addMessage( "CF_Drop" );
    }

    // --- Clamp + Voronoi spacing optimization + cooperative gap-fill ---
    // 中文：─── 钳制 + Voronoi 间距优化 + 协同补位 ───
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
            wm, wm.self().unum(), home_pos + offset );
        offset = voronoi_pos - home_pos;
    }

    // But no decay for BALL_CHASER/PRESSER/OVERLAP/FINISH
    // 中文：但对 BALL_CHASER / PRESSER / OVERLAP / FINISH 不衰减
    if ( tactical_role != TACTICAL_BALL_CHASER
         && tactical_role != TACTICAL_PRESSER
         && tactical_role != TACTICAL_OVERLAP
         && tactical_role != TACTICAL_FINISH )
    {
        offset *= spring_decay;
    }

    Vector2D coord_offset = TacticalContext::computeGapFillOffset( wm, wm.self().unum(), tactical_role );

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

    // =========================================================
    // 4. counter-attack trigger
    // 中文：4. 反击触发（counter-attack）
    // =========================================================
    bool counter_attack = false;

    if ( wm.existKickableTeammate() && ball_x > 0.0 )
    {
        int opponents_behind = 0;

        const PlayerCont::const_iterator o_end = wm.opponents().end();
        for ( PlayerCont::const_iterator o = wm.opponents().begin();
              o != o_end;
              ++o )
        {
            if ( o->posCount() <= 10
                 && o->pos().x < ball_x - 5.0 )
            {
                ++opponents_behind;
            }
        }

        if ( opponents_behind < 3 )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": (doMove) counter-attack! opps_behind=%d",
                          opponents_behind );
            agent->debugClient().addMessage( "CF_CounterAttack" );

            double sprint_x = wm.offsideLineX() - 2.0;
            if ( sprint_x > 50.0 ) sprint_x = 50.0;
            Vector2D sprint_target( sprint_x, target_y );

            // Field boundary clamp
            // 中文：场地边界限制
            if ( sprint_target.x > 51.5 ) sprint_target.x = 51.5;
            if ( sprint_target.y > 33.5 ) sprint_target.y = 33.5;
            if ( sprint_target.y < -33.5 ) sprint_target.y = -33.5;

            if ( ! Body_GoToPoint( sprint_target, 1.0,
                                   ServerParam::i().maxDashPower() ).execute( agent ) )
            {
                Body_TurnToBall().execute( agent );
            }
            agent->setNeckAction( new Neck_TurnToBall() );
            counter_attack = true;
        }
    }

    // =========================================================
    // 5. normal movement: move to target point
    // 中文：5. 常规跑位：移动到目标点
    // =========================================================
    if ( ! counter_attack )
    {
        const double dash_power = Strategy::get_normal_dash_power( wm, tactical_role );

        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) target=(%.1f, %.1f) dash_power=%.1f",
                      target.x, target.y, dash_power );
        agent->debugClient().addMessage( "CF_Move" );
        agent->debugClient().setTarget( target );

        // Final field-boundary clamp
        // 中文：最终场地边界钳制
        if ( target.x < -51.5 ) target.x = -51.5;
        if ( target.x >  51.5 ) target.x =  51.5;
        if ( target.y < -33.5 ) target.y = -33.5;
        if ( target.y >  33.5 ) target.y =  33.5;

        if ( ! Body_GoToPoint( target, 2.0, dash_power ).execute( agent ) )
        {
            Body_TurnToBall().execute( agent );
        }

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
}
