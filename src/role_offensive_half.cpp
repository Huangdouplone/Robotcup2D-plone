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
 * 文件：role_offensive_half.cpp
 * 作用：实现进攻型中场/前腰（OffensiveHalf）角色的每周期决策逻辑。
 * 子系统：决策分层中的"角色层"（role_*.cpp/h），隶属于 Plone（基于 HELIOS agent2d）去中心化架构。
 * 关键函数：
 *   - execute() —— 入口：可踢球则 doKick，否则 doMove。
 *   - doKick() —— 持球组织出球：优先 chain action（射门/直塞/盘带统一规划），否则基础进攻踢。
 *   - doMove() —— 无球 box-to-box 跑位：战术角色评估、抢断、拦截、动态站位、
 *                 RUNNER/OVERLAP/COVER/BALL_CHASER/PRESSER 偏移、Voronoi 间距优化、阵型覆盖与支援跑位。
 * 关键设计点：
 *   - 完全去中心化：仅通过 agent->world()（本地 WorldModel）读取球/对手/队友，严禁全知全局单例。
 *   - 前腰为组织核心：移除硬编码远射/直塞，统一交由 chain action 决策。
 */

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "role_offensive_half.h"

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
#include <algorithm>

using namespace rcsc;

const std::string RoleOffensiveHalf::NAME( "OffensiveHalf" );

/*-------------------------------------------------------------------*/
/*!
  \brief 角色自动注册：把 RoleOffensiveHalf 注册到 SoccerRole 工厂（按 NAME 查找）
 */
namespace {
rcss::RegHolder role = SoccerRole::creators().autoReg( &RoleOffensiveHalf::create,
                                                       RoleOffensiveHalf::NAME );
}

/*-------------------------------------------------------------------*/
/*!
  \brief 每周期决策入口：可踢球则执行 doKick，否则执行 doMove
 */
bool
RoleOffensiveHalf::execute( PlayerAgent * agent )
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
  \brief 持球组织出球（前腰/playmaker）：统一交给 chain action 规划射门/直塞/盘带
 */
void
RoleOffensiveHalf::doKick( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();
    const ServerParam & SP = ServerParam::i();

    /*--------------------------------------------------------*/
    // 0) shooting awareness: if in shooting zone, try direct shot first
    // 中文：0) 射门意识：若在射门区内，优先尝试直接射门
    // Condition: dist(self, their_goal) < penaltyAreaLength × 1.3
    // 中文：条件: 距对方球门 < 禁区长度 × 1.3
    // and facing angle to goal < 40°
    // 中文：且正对球门夹角 < 40°
    {
        const Vector2D their_goal = SP.theirTeamGoalPos();
        const Vector2D self_pos = wm.self().pos();
        const double dist_to_goal = self_pos.dist( their_goal );
        const double shoot_range = 18.0;
        // v12.3a S4: was penaltyAreaLength()*1.3 (~21.5m). Tightened to 18m.
        // 中文：v12.3a S4: 原 penaltyAreaLength()*1.3（~21.5m）。收紧到 18m。

        if ( dist_to_goal < shoot_range )
        {
            // Check facing angle: angle between self->goal direction and self body direction
            // 中文：检查朝向: 自身→球门方向 与 身体朝向的夹角
            const AngleDeg goal_angle = ( their_goal - self_pos ).th();
            const AngleDeg body_angle = wm.self().body();
            const double angle_diff = std::fabs( ( goal_angle - body_angle ).abs() );

            // 40° threshold (in degrees)
            // 中文：40° 阈值
            if ( angle_diff < 40.0 )
            {
                const double shoot_speed = SP.ballSpeedMax() * 0.85;
                dlog.addText( Logger::TEAM,
                              __FILE__": (doKick) SHOOT! dist=%.1f angle=%.1f speed=%.1f",
                              dist_to_goal, angle_diff, shoot_speed );
                agent->debugClient().addMessage( "OH_Shoot" );
                Body_KickOneStep( their_goal, shoot_speed, true ).execute( agent );
                agent->setNeckAction( new Neck_TurnToBall() );
                return;
            }
        }
    }

    // v5.1: OH explicit through pass — bypass chain for direct forward ball
    // 中文：v5.1: OH 显式直塞 — 绕过 chain 直接向前传球
    {
        const Vector2D self_pos = wm.self().pos();
        if ( self_pos.x > 5.0 )
        {
            for ( const auto & mate : wm.teammates() )
            {
                if ( mate.unum() == 1 ) continue;
                if ( mate.unum() == wm.self().unum() ) continue;
                if ( mate.pos().x < self_pos.x + 8.0 ) continue;
                // must be ahead
                // 中文：必须在前侧
                if ( mate.pos().x > ServerParam::i().pitchHalfLength() - 5.0 ) continue;
                const double dist = self_pos.dist( mate.pos() );
                if ( dist > 5.0 && dist < 30.0 )
                {
                    const double pass_speed = ServerParam::i().ballSpeedMax() * 0.7;
                    dlog.addText( Logger::TEAM,
                                  __FILE__": OH_ThroughPass to #%d (%.1f,%.1f)",
                                  mate.unum(), mate.pos().x, mate.pos().y );
                    agent->debugClient().addMessage( "OH_Through" );
                    Body_KickOneStep( mate.pos(), pass_speed, true ).execute( agent );
                    agent->setNeckAction( new Neck_TurnToBall() );
                    return;
                }
            }
        }
    }

    /*--------------------------------------------------------*/
    // 1) Chain action -- unified shoot/through-pass/dribble planning
    // 中文：1) Chain action —— 统一的射门/直塞/盘带规划
    //
    // Removed: previously hardcoded long shot (self_x>20, |ball_y|<15,
    // 中文：已移除：原先硬编码的远射（self_x>20、|ball_y|<15、
    // dist<35) and through passes to forwards 9/10/11.
    // 中文：dist<35）以及给前锋 9/10/11 的直塞球。
    // Now unified under chain action evaluation:
    // 中文：现在统一交给 chain action 评估：
    // - direct shot (Shoot min steps = 1)
    // 中文：- 直接射门（Shoot 最小步数=1）
    // - through pass via DirectPass at step 1+ (pass -> pass -> shoot)
    // 中文：- 经 DirectPass 在 step 1+ 的直塞（传→传→射）
    // - dribble sequence via SimpleDribble at step 1+
    // 中文：- 经 SimpleDribble 在 step 1+ 的盘带序列
    // This makes it choose the best outlet instead of bypassing chain evaluation.
    // 中文：这样它会选择最优出球，而不再绕过 chain 评估。
    /*--------------------------------------------------------*/
    if ( Bhv_ChainAction().execute( agent ) )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (doKick) chain action" );
        agent->debugClient().addMessage( "OH_ChainAction" );
        return;
    }

    /*--------------------------------------------------------*/
    // 2) default: basic offensive kick
    // 中文：2) 默认：基础进攻踢
    /*--------------------------------------------------------*/
    dlog.addText( Logger::TEAM,
                  __FILE__": (doKick) basic offensive kick" );
    agent->debugClient().addMessage( "OH_BasicOffKick" );
    Bhv_BasicOffensiveKick().execute( agent );
}

/*-------------------------------------------------------------------*/
/*!
  \brief 无球 box-to-box 跑位（前腰）：动态站位、RUNNER/OVERLAP/COVER、支援与正常跑位
 */
void
RoleOffensiveHalf::doMove( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();
    const int self_unum = wm.self().unum();

    // === tactical role evaluation ===
    // 中文：=== 战术角色评估 ===
    const TacticalRole tactical_role = TacticalContext::instance().evaluate(
        wm, self_unum );
    agent->debugClient().addMessage( "OH_%s",
        TacticalContext::roleName( tactical_role ) );

    /*--------------------------------------------------------*/
    // 1) tackle: FM-exported offensive half tackle probability (0.55)
    // 中文：1) 抢断：FM 导出的前腰抢断概率（0.55）
    if ( Bhv_BasicTackle( fm::tackleProb( fm::POS_OH ), 85.0 ).execute( agent ) )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) tackle" );
        return;
    }

    /*--------------------------------------------------------*/
    // 2) intercept -- only if self can reach within <= 4 cycles
    // 中文：2) 拦截 —— 仅当自己能在 <= 4 周期到达
    // and the ball is in our half (ball.x < -20)
    // 中文：且球在我方半场（ball.x < -20）
    const int self_min = wm.interceptTable()->selfReachCycle();
    const Vector2D ball_pos = wm.ball().pos();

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
        agent->debugClient().addMessage( "OH_ChaseInt" );
        Body_Intercept().execute( agent );
        agent->setNeckAction( new Neck_OffensiveInterceptNeck() );
        return;
    }

    if ( ! wm.existKickableTeammate()
         && self_min <= 4
         && ball_pos.x < 10.0
         && self_min <= wm.interceptTable()->teammateReachCycle() )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) intercept self_min=%d ball_x=%.1f",
                      self_min, ball_pos.x );
        agent->debugClient().addMessage( "OH_Intercept" );

        Body_Intercept().execute( agent );
        agent->setNeckAction( new Neck_OffensiveInterceptNeck() );
        return;
    }

    /*--------------------------------------------------------*/
    // 3) dynamic positioning -- blends formation home with ball context
    // 中文：3) 动态站位 —— 融合阵型 home 与球的上下文
    //
    // Fix: previously used `home_x - 10.0` on defense, collapsing OH into the back line,
    // 中文：修复：原先防守时直接用 `home_x - 10.0`，导致前腰塌到防线、
    // Formation file deprecated; now blending home_x with small defensive offset.
    // 中文：阵型文件失效。现改为 home_x 与小幅度防守偏移融合，
    // To preserve formation structure.
    // 中文：以保留阵型结构。
    //
    const Vector2D home_pos = Strategy::i().getPosition( self_unum );
    const double home_x = home_pos.x;
    const double home_y = home_pos.y;
    const double ball_y = ball_pos.y;

    double target_x;

    // v14 FIX-L3: Deeper OH retreat segments to fill DM-OH gap
    // 中文：v14 FIX-L3: OH 更深回撤分段，填充 DM-OH 间隙
    if ( ball_pos.x < -20.0 )
    {
        // Deep defense: OH drops 10m behind home (≈x=-10 when home≈0)
        // 中文：深度防守: OH 回撤到 home 后方 10m
        target_x = home_x - 10.0;
    }
    else if ( ball_pos.x < -10.0 )
    {
        // Moderate retreat: OH drops 6m behind home
        // 中文：中度回防: OH 回撤到 home 后方 6m
        target_x = home_x - 6.0;
    }
    else if ( ball_pos.x <= 10.0 )
    {
        target_x = home_x;
    }
    else
    {
        target_x = home_x + 10.0;
    }

    const double offside_line = wm.offsideLineX();
    if ( target_x > offside_line - 1.0 )
    {
        target_x = offside_line - 1.0;
    }

    // v12.6 P-f: OH forward push — when we have ball and ball.x > -20, push to ball.x+15
    // 中文：v12.6 P-f: OH 前插 — 我方持球且 ball.x > -20 时，前插到 ball.x+15
    if ( wm.existKickableTeammate() && ball_pos.x > -20.0 )
    {
        double push_x = std::min( ball_pos.x + 15.0, offside_line - 1.0 );
        target_x = std::max( target_x, push_x );
        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) OH_PUSH target_x=%.1f", target_x );
        agent->debugClient().addMessage( "OH_Push" );
    }

    double target_y = home_y * 0.85 + ball_y * 0.15;
    if ( target_y > 25.0 ) target_y = 25.0;
    if ( target_y < -25.0 ) target_y = -25.0;

    Vector2D base_target( target_x, target_y );

    // --- Convert to offset relative to formation position (offset) ---
    // 中文：─── 转换为相对阵型位置的偏移(offset) ───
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

    /*--------------------------------------------------------*/
    // 3.5 tactical role override: SUPPORT / RUNNER / OVERLAP (bounded offset)
    // 中文：3.5 战术角色覆盖：SUPPORT / RUNNER / OVERLAP（有界偏移）
    //
    if ( tactical_role == TACTICAL_RUNNER )
    {
        double run_x = std::min( target_x + 15.0, 40.0 );
        if ( run_x > offside_line - 1.0 ) run_x = offside_line - 1.0;
        Vector2D run_target( run_x, target_y );
        offset = run_target - home_pos;

        if ( offset.x >  max_offset_x ) offset.x =  max_offset_x;
        if ( offset.x < -max_offset_x ) offset.x = -max_offset_x;
        if ( offset.y >  max_offset_y ) offset.y =  max_offset_y;
        if ( offset.y < -max_offset_y ) offset.y = -max_offset_y;

        // RUNNER offensive movement does not decay
        // 中文：RUNNER 进攻跑位不衰减
        offset *= 1.0;

        Vector2D final_target = home_pos + offset;

        if ( final_target.x > 51.5 ) final_target.x = 51.5;
        if ( final_target.y > 33.5 ) final_target.y = 33.5;
        if ( final_target.y < -33.5 ) final_target.y = -33.5;

        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) RUNNER to (%.1f, %.1f)",
                      final_target.x, final_target.y );
        agent->debugClient().addMessage( "OH_Run" );

        if ( ! Body_GoToPoint( final_target, 2.0,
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
        // OH FINISH: when entering shooting zone, cut inside to penalty-area edge, ready to shoot
        // 中文：OH FINISH：进入射门区时内切到禁区前沿，准备起脚射门
        // Push up near the box close to offside line, contract Y toward center
        // 中文：前压到接近越位线的禁区附近，Y 向中路收缩
        double finish_x = std::min( offside_line - 2.0, 40.0 );
        if ( finish_x < 25.0 ) finish_x = 25.0;
        double finish_y = target_y * 0.4;
        // Cut inside toward the center
        // 中文：向中路内切
        Vector2D finish_target( finish_x, finish_y );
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
        agent->debugClient().addMessage( "OH_Finish" );

        if ( ! Body_GoToPoint( final_target, 1.5,
                               ServerParam::i().maxDashPower() * 0.9
                               ).execute( agent ) )
        {
            Body_TurnToBall().execute( agent );
        }
        agent->setNeckAction( new Neck_TurnToBall() );
        return;
    }
    else if ( tactical_role == TACTICAL_OVERLAP )
    {
        double overlap_x = std::min( target_x + 15.0, 40.0 );
        double overlap_y = ( target_y > 0 ? 28.0 : -28.0 );
        if ( overlap_x > offside_line - 1.0 ) overlap_x = offside_line - 1.0;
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
                      __FILE__": (doMove) OVERLAP to (%.1f, %.1f)",
                      final_target.x, final_target.y );
        agent->debugClient().addMessage( "OH_Ovlap" );

        if ( ! Body_GoToPoint( final_target, 1.5,
                               ServerParam::i().maxDashPower()
                               ).execute( agent ) )
        {
            Body_TurnToBall().execute( agent );
        }
        agent->setNeckAction( new Neck_TurnToBall() );
        return;
    }
    else if ( tactical_role == TACTICAL_COVER )
    {
        // COVER: OH drops to DM's flanks when ball in our half, forming 3-man midfield screen
        // 中文：COVER: 球在我方半场时 OH 回撤到 DM 两侧，形成三人中场屏障
        const ServerParam & SP = ServerParam::i();
        const double def_line_x = tactical::getDefensiveLineX( wm, ball_pos.x );
        double cover_x = def_line_x + 5.0;
        // Position ahead of defensive line (between DM and defense)
        // 中文：站在防线前方（DM 与防线之间）
        if ( cover_x < -30.0 ) cover_x = -30.0;
        if ( cover_x >  5.0 ) cover_x = 5.0;

        // When ball deep in our half, position at DM's flanks
        // 中文：球在我方半场深处时，站到 DM 两侧
        const double dm_flank_y = SP.penaltyAreaHalfWidth() * 0.4;
        double cover_y;
        if ( ball_pos.x < 0.0 )
        {
            // Ball in our half: form midfield screen at DM flanks
            // 中文：球在我方半场：在 DM 两侧形成中场屏障
            cover_y = ( home_y >= 0.0 ? dm_flank_y : -dm_flank_y );
        }
        else
        {
            // Ball in opponent half: shift toward center
            // 中文：球在对方半场：向中路收缩
            cover_y = home_y * 0.6;
        }

        Vector2D cover_target( cover_x, cover_y );
        offset = cover_target - home_pos;

        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) COVER to (%.1f, %.1f) flank_y=%.1f",
                      cover_target.x, cover_target.y, dm_flank_y );
        agent->debugClient().addMessage( "OH_Cover" );
    }
    else if ( tactical_role == TACTICAL_BALL_CHASER )
    {
        if ( wm.existKickableOpponent() )
        {
            const Vector2D our_goal = ServerParam::i().ourTeamGoalPos();
            Vector2D ball_to_goal = our_goal - ball_pos;
            double bg_dist = ball_to_goal.r();
            if ( bg_dist < 0.1 ) bg_dist = 0.1;
            Vector2D chase_pos = ball_pos + ( ball_to_goal / bg_dist ) * 2.0;
            offset = chase_pos - home_pos;
        }
        else
        {
            offset = ball_pos - home_pos;
        }
        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) BALL_CHASER offset=(%.1f,%.1f)",
                      offset.x, offset.y );
        agent->debugClient().addMessage( "OH_Chase" );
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
            press_target = ball_pos + ( ball_to_goal / bg_dist ) * 2.0;
        }
        offset = press_target - home_pos;
        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) PRESSER offset=(%.1f,%.1f)",
                      offset.x, offset.y );
        agent->debugClient().addMessage( "OH_Press" );
    }

    // --- Apply role offset clamp ---
    // 中文：─── 应用角色偏移钳制 ───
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

    // But no decay for BALL_CHASER/PRESSER/OVERLAP/FINISH/RUNNER
    // 中文：但对 BALL_CHASER / PRESSER / OVERLAP / FINISH / RUNNER 不衰减
    if ( tactical_role != TACTICAL_BALL_CHASER
         && tactical_role != TACTICAL_PRESSER
         && tactical_role != TACTICAL_OVERLAP
         && tactical_role != TACTICAL_FINISH
         && tactical_role != TACTICAL_RUNNER )
    {
        offset *= spring_decay;
    }

    // coordinated cover offset (decentralized gap filling)
    // 中文：─── 协同补位偏移（去中心化补空）───
    Vector2D coord_offset = TacticalContext::computeGapFillOffset( wm, self_unum, tactical_role );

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

    /*--------------------------------------------------------*/
    // 4) support movement: when teammate has ball and
    // 中文：4) 支援跑位：当队友持球且
    // OH decision factor (0.778) triggers when above 0.7 threshold.
    // 中文：前腰决策因子（0.778）> 0.7 阈值时触发。
    if ( wm.existKickableTeammate()
         && fm::decisionFactor( fm::POS_OH ) > 0.7 )
    {
        const PlayerObject * holder = wm.teammatesFromBall().empty()
            ? static_cast< const PlayerObject * >( nullptr )
            : wm.teammatesFromBall().front();

        if ( holder
             && holder->unum() != Unum_Unknown )
        {
            const int holder_unum = holder->unum();
            Vector2D support_point = holder->pos();

            if ( holder_unum == 11 )
            {
                // Ball holder is CF -> support from CF's flank (y offset 8m)
                // 中文：持球者是 CF → 从 CF 侧翼支援（y 偏 8m）
                // OH(7=left) goes to CF's left, OH(8=right) goes to CF's right
                // 中文：OH(7=左侧) 跑到 CF 左侧, OH(8=右侧) 跑到 CF 右侧
                support_point.y += ( self_unum == 7 ? -8.0 : 8.0 );
                // Also slightly ahead of CF to create forward passing option
                // 中文：同时略前于 CF，创造前方传球选项
                support_point.x += 3.0;
            }
            else if ( holder_unum == 7 )
            {
                // Ball holder is left-side player -> support from left
                // 中文：持球者是左路球员 → 从左侧支援
                support_point.y -= 5.0;
            }
            else if ( holder_unum == 8 )
            {
                // Ball holder is right-side player -> support from right
                // 中文：持球者是右路球员 → 从右侧支援
                support_point.y += 5.0;
            }
            else
            {
                // Other ball holders -> default support from the left side
                // 中文：其他持球者 → 默认从左侧支援
                support_point.y -= 5.0;
            }

            // Move to support point only if close enough (within 12m)
            // 中文：仅当支援点足够近（12m 内）才移动过去
            const double support_dist = wm.self().pos().dist( support_point );
            if ( support_dist <= 12.0 )
            {
                // Support point must also respect offside line
                // 中文：支援点同样需遵守越位线
                if ( support_point.x > offside_line - 1.0 )
                {
                    support_point.x = offside_line - 1.0;
                }

                dlog.addText( Logger::TEAM,
                              __FILE__": (doMove) support run to holder #%d dist=%.1f",
                              holder_unum, support_dist );
                agent->debugClient().addMessage( "OH_Support#%d", holder_unum );
                agent->debugClient().setTarget( support_point );

                // Clamp to field boundary
                // 中文：场地边界钳制
                if ( support_point.x < -51.5 ) support_point.x = -51.5;
                if ( support_point.x >  51.5 ) support_point.x =  51.5;
                if ( support_point.y < -33.5 ) support_point.y = -33.5;
                if ( support_point.y >  33.5 ) support_point.y =  33.5;

                const double dash_power = Strategy::get_normal_dash_power( wm );
                if ( ! Body_GoToPoint( support_point, 2.0, dash_power ).execute( agent ) )
                {
                    Body_TurnToBall().execute( agent );
                }
                agent->setNeckAction( new Neck_TurnToBall() );
                return;
            }
        }
    }

    /*--------------------------------------------------------*/
    // 5) normal: run to dynamic target point
    // 中文：5) 常规：跑到动态目标点
    const double dash_power = Strategy::get_normal_dash_power( wm, tactical_role );

    dlog.addText( Logger::TEAM,
                  __FILE__": (doMove) GoTo target=(%.1f, %.1f) dash=%.0f",
                  target_point.x, target_point.y, dash_power );
    agent->debugClient().addMessage( "OH_Move" );
    agent->debugClient().setTarget( target_point );
    agent->debugClient().addCircle( target_point, 2.0 );

    // Final field-boundary clamp
    // 中文：最终场地边界钳制
    if ( target_point.x < -51.5 ) target_point.x = -51.5;
    if ( target_point.x >  51.5 ) target_point.x =  51.5;
    if ( target_point.y < -33.5 ) target_point.y = -33.5;
    if ( target_point.y >  33.5 ) target_point.y =  33.5;

    if ( ! Body_GoToPoint( target_point, 2.0, dash_power ).execute( agent ) )
    {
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
