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
 * 文件：role_side_forward.cpp
 * 作用：实现边锋（SideForward）战术角色的每周期决策逻辑。
 */

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "role_side_forward.h"

#include "fm_params.h"
#include "tactical_context.h"
#include "tactical_helpers.h"
#include "voronoi_positioning.h"
#include "formation_coverage.h"
#include "bhv_basic_tackle.h"
#include "strategy.h"
#include "bhv_chain_action.h"
#include "bhv_basic_offensive_kick.h"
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

#include <algorithm>
#include <cmath>

using namespace rcsc;

const std::string RoleSideForward::NAME( "SideForward" );

/*-------------------------------------------------------------------*/
/*!
  \brief 角色自动注册：把 RoleSideForward 注册到 SoccerRole 工厂（按 NAME 查找）
 */
namespace {
rcss::RegHolder role = SoccerRole::creators().autoReg( &RoleSideForward::create,
                                                       RoleSideForward::NAME );
}

/*-------------------------------------------------------------------*/
/*!
  \brief 每周期决策入口：可踢球则执行 doKick，否则执行 doMove
 */
bool
RoleSideForward::execute( PlayerAgent * agent )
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
  \brief 持球出球（边锋）：统一交给 chain action 规划射门/传中/传球/盘带
 */
void
RoleSideForward::doKick( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();
    const ServerParam & SP = ServerParam::i();

    //
    // 0) Wing cross priority: when SF is wide in attacking third, cross to penalty area
    // 中文：0) 边路传中优先：SF 在进攻三区边路时向禁区传中
    // Condition: |self.y| > penaltyAreaHalfWidth AND self.x > theirPenaltyAreaLineX - penaltyAreaLength
    // 中文：条件: |自身y| > 禁区半宽 且 自身x > 对方禁区线 - 禁区长度
    {
        const Vector2D self_pos = wm.self().pos();
        const double pen_half_w = SP.penaltyAreaHalfWidth();
        const double cross_x_threshold = SP.theirPenaltyAreaLineX() - SP.penaltyAreaLength();

        if ( std::fabs( self_pos.y ) > pen_half_w
             && self_pos.x > cross_x_threshold )
        {
            // Determine cross target: near post or penalty spot
            // 中文：确定传中目标：近门柱或罚球点
            const Vector2D their_goal = SP.theirTeamGoalPos();
            Vector2D cross_target;

            if ( std::fabs( self_pos.y ) > pen_half_w * 1.3 )
            {
                // Very wide: cross to near post
                // 中文：非常靠边：传向近门柱
                cross_target.assign( SP.theirPenaltyAreaLineX() - 2.0,
                                     self_pos.y > 0 ? pen_half_w * 0.3 : -pen_half_w * 0.3 );
            }
            else
            {
                // Moderately wide: cross to penalty spot (center of box)
                // 中文：适度靠边：传向罚球点（禁区中心）
                cross_target.assign( their_goal.x - SP.penaltyAreaLength() * 0.7, 0.0 );
            }

            // Check if any teammate is in the penalty area to receive
            // 中文：检查禁区内是否有队友接应
            bool has_receiver = false;
            for ( auto & mate : wm.teammates() )
            {
                if ( mate.posCount() > 5 ) continue;
                if ( mate.pos().x > SP.theirPenaltyAreaLineX() - SP.penaltyAreaLength()
                     && std::fabs( mate.pos().y ) < pen_half_w )
                {
                    has_receiver = true;
                    break;
                }
            }

            if ( has_receiver )
            {
                const double cross_speed = SP.ballSpeedMax() * 0.75;
                dlog.addText( Logger::TEAM,
                              __FILE__": (doKick) CROSS to (%.1f, %.1f) speed=%.1f",
                              cross_target.x, cross_target.y, cross_speed );
                agent->debugClient().addMessage( "SF_Cross" );
                Body_KickOneStep( cross_target, cross_speed, true ).execute( agent );
                agent->setNeckAction( new Neck_TurnToBall() );
                return;
            }
        }
    }

    //
    // 1) Chain action -- unified shoot/cross/pass/dribble planning
    // 中文：1) Chain action —— 统一的射门/传中/传球/盘带规划
    //
    // Removed: previously hardcoded cut-in shot (dist<32, |y|<20, self_x>15)
    // 中文：已移除：原先硬编码的内切射门（dist<32、|y|<20、self_x>15）
    // And crosses (|ball_y|>15, ball_x>20).
    // 中文：以及传中（|ball_y|>15、ball_x>20）。
    // Now unified under chain evaluation:
    // 中文：现在统一交给 chain 评估：
    // - direct shot (Shoot min steps = 1)
    // 中文：- 直接射门（Shoot 最小步数=1）
    // - cross (Cross generator at step 0)
    // 中文：- 传中（Cross 生成器在 step 0）
    // - pass sequence (DirectPass at step 1+)
    // 中文：- 传球序列（DirectPass 在 step 1+）
    // - dribble sequence (SimpleDribble at step 1+)
    // 中文：- 盘带序列（SimpleDribble 在 step 1+）
    // This makes it choose the best action instead of bypassing chain evaluation at role level.
    // 中文：这样它会选择最优动作，而不在角色层绕过 chain 评估。
    //
    if ( Bhv_ChainAction().execute( agent ) )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": doKick() chain action" );
        agent->debugClient().addMessage( "SF_ChainAction" );
        return;
    }

    //
    // 2) Basic offensive kick (default fallback)
    // 中文：2）基础进攻踢球（默认回退方案）
    //
    Bhv_BasicOffensiveKick().execute( agent );
}

/*-------------------------------------------------------------------*/
/*!
  \brief 无球边路进攻跑位（边锋）：内切、动态站位、OVERLAP/FINISH/SUPPORT/BALL_CHASER/PRESSER 偏移、反击套边
 */
void
RoleSideForward::doMove( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();
    const int self_min = wm.interceptTable()->selfReachCycle();

    // === tactical role evaluation ===
    // 中文：=== 战术角色评估 ===
    const TacticalRole tactical_role = TacticalContext::instance().evaluate(
        wm, wm.self().unum() );
    agent->debugClient().addMessage( "SF_%s",
        TacticalContext::roleName( tactical_role ) );

    //
    // 1) tackle: side forward tackle probability 0.52, body-angle threshold 85
    // 中文：1) 抢断：边锋抢断概率 0.52，身体朝向阈值 85
    //
    if ( Bhv_BasicTackle( fm::tackleProb( fm::POS_SF ), 85.0 ).execute( agent ) )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": doMove() tackle" );
        return;
    }

    // === BALL_CHASER: aggressive intercept ===
    // 中文：=== BALL_CHASER：激进拦截 ===
    if ( tactical_role == TACTICAL_BALL_CHASER
         && ! wm.existKickableTeammate()
         && self_min <= 4
         && self_min <= wm.interceptTable()->teammateReachCycle() )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) BALL_CHASER intercept self_min=%d",
                      self_min );
        agent->debugClient().addMessage( "SF_ChaseInt" );
        Body_Intercept().execute( agent );
        agent->setNeckAction( new Neck_OffensiveInterceptNeck() );
        return;
    }

    //
    // 2) intercept -- chase ball when can reach quickly,
    // 中文：2) 拦截 —— 能快速到达球时追球，
    // and not deviating too far from this tactical role's positioning
    // 中文：且不偏离本战术角色站位太远
    //
    if ( self_min <= 4 )
    {
        const Vector2D home_pos = Strategy::i().getPosition( wm.self().unum() );
        const Vector2D intercept_est = wm.ball().inertiaPoint( self_min );
        const double chase_dist = intercept_est.dist( home_pos );

        if ( chase_dist < 15.0 || self_min <= 1 )
        {
            if ( Body_Intercept().execute( agent ) )
            {
                dlog.addText( Logger::TEAM,
                              __FILE__": doMove() intercept (self_min=%d chase=%.1f)", self_min, chase_dist );
                agent->debugClient().addMessage( "SFIntercept" );
                agent->setNeckAction( new Neck_OffensiveInterceptNeck() );
                return;
            }
        }
    }

    //
    // 3) determine flank: unum 9 = left side forward, others = right side forward
    // 中文：3) 判断边路：unum 9 = 左边锋，其余 = 右边锋
    //
    const bool is_left = ( wm.self().unum() == 9 );
    (void)is_left;
    // side is implicitly encoded in home_y from formation
    // 中文：左右侧由阵型中的 home_y 隐式编码

    //
    // 4) dynamic positioning -- based on offset model
    // 中文：4) 动态站位 —— 基于偏移量(offset)模型
    //
    const Vector2D home_pos = Strategy::i().getPosition( wm.self().unum() );
    const double home_x = home_pos.x;
    const double home_y = home_pos.y;
    const Vector2D ball_pos = wm.ball().pos();

    // === new: side forward cut-inside logic ===
    // 中文：=== 新增：边锋内切逻辑 ===
    // In 1v1 on wing, prefer cutting inside (but OVERLAP role must stay wide, no cut-in)
    // 中文：边路1v1时优先内切（但 OVERLAP 角色必须保持拉边，不内切）
    // 中文：合规化——"拉边且前压"的判定用场地比例替代裸数字（18.0≈pitchHalfWidth()*0.53，12.0≈pitchHalfLength()*0.23）
    if (wm.self().pos().absY() > ServerParam::i().pitchHalfWidth() * 0.53
        && wm.self().pos().x > ServerParam::i().pitchHalfLength() * 0.23
        && tactical_role != TACTICAL_OVERLAP) {
        double nearest_opp_dist = 1000.0;
        const PlayerCont::const_iterator o_end = wm.opponents().end();
        for (PlayerCont::const_iterator o = wm.opponents().begin(); o != o_end; ++o) {
            double dist = wm.self().pos().dist(o->pos());
            if (dist < nearest_opp_dist) {
                nearest_opp_dist = dist;
            }
        }

        if (nearest_opp_dist > 2.5) {
            // Cut inside toward the center
            // 中文：向中路内切
            double target_y = std::max(-10.0, std::min(wm.self().pos().y * 0.5, 10.0));
            Vector2D cut_in_target(wm.self().pos().x + 5.0, target_y);
            cut_in_target.x = std::min(cut_in_target.x, wm.offsideLineX() - 1.0);

            dlog.addText(Logger::TEAM,
                        __FILE__": doMove() cut in from wing (%.1f, %.1f)",
                        cut_in_target.x, cut_in_target.y);
            agent->debugClient().addMessage("SF_CutIn");

            if (!Body_GoToPoint(cut_in_target, 1.5,
                            ServerParam::i().maxDashPower()).execute(agent)) {
                Body_TurnToBall().execute(agent);
            }
            agent->setNeckAction(new Neck_TurnToBall());
            return;
        }
    }

    // v14 FIX-B4: SF pushes further forward, never retreats to our half
    // 中文：v14 FIX-B4: SF 更积极前压，永不回我方半场
    double sf_x = std::max( home_x, ball_pos.x + 12.0 );
    sf_x = std::max( 0.0, std::min( sf_x, 42.0 ) );

    sf_x = std::min( sf_x, wm.offsideLineX() - 0.3 );  // v14: was -1.0

    // Y: strongly anchor to formation (near touchline), ball only slight correction
    // 中文：Y：强烈锚定阵型（贴近边线），球仅作轻微修正
    double sf_y = home_y * 0.85 + ball_pos.y * 0.15;
    sf_y = std::max( -30.0, std::min( sf_y, 30.0 ) );

    // v14: When we have ball, SF narrows Y and pushes X further forward
    // 中文：v14: 我方持球时，SF 收窄 Y 并更积极前插
    if ( wm.existKickableTeammate() )
    {
        sf_x = std::max( sf_x, std::min( ball_pos.x + 20.0,
                                         wm.offsideLineX() - 1.0 ) );
        sf_y = home_y * 0.5;
        dlog.addText( Logger::TEAM,
                      __FILE__": doMove() SF_PUSH sf=(%.1f,%.1f)", sf_x, sf_y );
        agent->debugClient().addMessage( "SF_Push" );
    }

    // v14 FIX-B4: SF pre-positioning — opponent has ball and ball not too far forward
    // 中文：v14 FIX-B4: SF 预跑位 — 对手持球且球不太靠前时前压准备反击
    if ( wm.existKickableOpponent() && ball_pos.x < 10.0 && ! wm.existKickableTeammate() )
    {
        double ready_x = std::min( wm.offsideLineX() - 0.3, 28.0 );  // v14: was -1.0
        sf_x = std::max( sf_x, ready_x );
        sf_y = home_y * 0.6;
        dlog.addText( Logger::TEAM,
                      __FILE__": doMove() SF_PRE_POS sf=(%.1f,%.1f)", sf_x, sf_y );
        agent->debugClient().addMessage( "SF_PrePos" );
    }

    Vector2D base_target( sf_x, sf_y );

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

    //
    // 4.5 tactical roles: OVERLAP / FINISH / SUPPORT (offset model)
    // 中文：4.5 战术角色：OVERLAP / FINISH / SUPPORT（偏移模型）
    //
    if ( tactical_role == TACTICAL_OVERLAP )
    {
        double overlap_x = std::min( sf_x + 15.0, 48.0 );
        if ( overlap_x > wm.offsideLineX() - 1.0 )
            overlap_x = wm.offsideLineX() - 1.0;
        Vector2D overlap_target( overlap_x, home_y );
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
                      __FILE__": doMove() OVERLAP to (%.1f, %.1f)",
                      final_target.x, final_target.y );
        agent->debugClient().addMessage( "SF_Ovlap" );


        if ( ! Body_GoToPoint( final_target, 1.5,
                        ServerParam::i().maxDashPower()
                        ).execute( agent ) )
        {
            Body_TurnToBall().execute( agent );
        }
        agent->setNeckAction( new Neck_TurnToBall() );
        return;
    }
    else if ( tactical_role == TACTICAL_FINISH )
    {
        Vector2D finish_target( 42.0, sf_y * 0.4 );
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
                      __FILE__": doMove() FINISH to (%.1f, %.1f)",
                      final_target.x, final_target.y );
        agent->debugClient().addMessage( "SF_Finish" );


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
        Vector2D support_target( sf_x - 5.0, sf_y );
        offset = support_target - home_pos;

        if ( offset.x >  max_offset_x ) offset.x =  max_offset_x;
        if ( offset.x < -max_offset_x ) offset.x = -max_offset_x;
        if ( offset.y >  max_offset_y ) offset.y =  max_offset_y;
        if ( offset.y < -max_offset_y ) offset.y = -max_offset_y;

        offset *= spring_decay;
        Vector2D final_target = home_pos + offset;

        if ( final_target.x < -51.5 ) final_target.x = -51.5;
        if ( final_target.x > 51.5 ) final_target.x = 51.5;
        if ( final_target.y > 33.5 ) final_target.y = 33.5;
        if ( final_target.y < -33.5 ) final_target.y = -33.5;

        dlog.addText( Logger::TEAM,
                      __FILE__": doMove() SUPPORT to (%.1f, %.1f)",
                      final_target.x, final_target.y );
        agent->debugClient().addMessage( "SF_Supp" );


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
        agent->debugClient().addMessage( "SF_Chase" );
    }
    else if ( tactical_role == TACTICAL_PRESSER )
    {
        // Front-field pressing: shift toward ball, cut pass lane from the side
        // 中文：前场逼抢：向球方向偏移，从侧面切断传球路线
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
        agent->debugClient().addMessage( "SF_Press" );
    }
    else if ( tactical_role == TACTICAL_COVER )
    {
        // SF COVER: drop to midfield line, keep width for counter-attack
        // 中文：SF COVER：回撤到中场线附近，保持宽度准备反击
        double cover_x = std::max( ball_pos.x - 10.0, 0.0 );
        double cover_y = home_y * 0.9;
        // Keep flank width
        // 中文：保持边路宽度
        Vector2D cover_pos( cover_x, cover_y );
        offset = cover_pos - home_pos;

        dlog.addText( Logger::TEAM,
                      __FILE__": (doMove) COVER offset=(%.1f,%.1f)",
                      offset.x, offset.y );
        agent->debugClient().addMessage( "SF_Cover" );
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

    //
    // Dash power: use role-aware stamina-perceived dash power
    // 中文：冲刺功率：使用考虑战术角色的体力感知冲刺功率
    //
    const double dash_power = Strategy::get_normal_dash_power( wm, tactical_role );
    const double max_dash_power = wm.self().getSafetyDashPower( dash_power );

    //
    // 5) counter-attack overlap: when teammate has ball and enters attacking half,
    // 中文：5) 反击套边：队友持球且进入进攻半场时，
    // Decide whether can dash in behind the defense line
    // 中文：判断能否从防线身后插上冲刺
    //
    if ( wm.existKickableTeammate()
         && ball_pos.x > 10.0 )
    {
        int opponents_behind = 0;
        for ( const PlayerObject & opp : wm.opponents() )
        {
            if ( opp.pos().x > ball_pos.x )
            {
                ++opponents_behind;
            }
        }

        if ( opponents_behind < 4 )
        {
            const Vector2D sprint_target( 48.0, home_y );
            const double sprint_power = wm.self().getSafetyDashPower(
                ServerParam::i().maxDashPower() );

            Vector2D clamped_sprint = sprint_target;
            if ( clamped_sprint.x > 51.5 ) clamped_sprint.x = 51.5;
            if ( clamped_sprint.y > 33.5 ) clamped_sprint.y = 33.5;
            if ( clamped_sprint.y < -33.5 ) clamped_sprint.y = -33.5;

            agent->debugClient().addMessage( "SFOverlap" );
            dlog.addText( Logger::TEAM,
                          __FILE__": doMove() overlap sprint to (%.1f, %.1f) opps_behind=%d",
                          clamped_sprint.x, clamped_sprint.y, opponents_behind );

            if ( ! Body_GoToPoint( clamped_sprint,
                            2.0,
                            sprint_power ).execute( agent ) )
            {
                Body_TurnToBall().execute( agent );
            }
            agent->setNeckAction( new Neck_TurnToBall() );
            return;
        }
    }

    //
    // 6) normal movement: move to dynamically computed target point
    // 中文：6) 常规跑位：移动到动态计算出的目标点
    //
    agent->debugClient().addMessage( "SFMove" );
    dlog.addText( Logger::TEAM,
                  __FILE__": doMove() target=(%.1f, %.1f) home=(%.1f, %.1f)",
                  target.x, target.y, home_x, home_y );

    // Final field-boundary clamp
    // 中文：最终场地边界钳制
    if ( target.x < -51.5 ) target.x = -51.5;
    if ( target.x >  51.5 ) target.x =  51.5;
    if ( target.y < -33.5 ) target.y = -33.5;
    if ( target.y >  33.5 ) target.y =  33.5;

    if ( ! Body_GoToPoint( target,
                    2.0,
                    max_dash_power ).execute( agent ) )
    {
        Body_TurnToBall().execute( agent );
    }
    agent->setNeckAction( new Neck_TurnToBallOrScan( 0 ) );
}
