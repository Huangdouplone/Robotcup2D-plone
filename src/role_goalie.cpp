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
 * 文件：role_goalie.cpp
 * 作用：实现门将（Goalie）角色的每周期决策逻辑，含独立的"高反应机制"。
 * 子系统：决策分层中的"角色层"（role_*.cpp/h），隶属于 Plone（基于 HELIOS agent2d）去中心化架构。
 * 关键函数/结构：
 *   - execute() —— 入口：可接球则接，可踢则 doKick，否则 doMove。
 *   - doKick() —— 出球：优先安全短传后卫；落后时情境长传；否则清球解围。
 *   - doMove() —— 多状态移动：出击拦截 / 追球 / 动态站位（高反应机制决定冲刺力度）。
 *   - computeGKReflex() / buildGKBoxes() —— 依本地 wm 计算门将反应激进度与冲刺力度，独立于常规体力策略。
 * 关键设计点：
 *   - 完全去中心化：仅通过 agent->world() 读取球/对手信息，严禁全知全局单例。
 *   - 高反应机制绕过 StaminaManager，根据球/对手威胁动态提升冲刺功率。
 *   - 多状态移动严格钳制在场地与大/小禁区内，避免门将追出场地形成防守空缺。
 */

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "role_goalie.h"

#include "strategy.h"
#include "tactical_context.h"
#include "tactical_helpers.h"
#include "fm_params.h"

#include "bhv_goalie_basic_move.h"
#include "bhv_goalie_chase_ball.h"
#include "bhv_goalie_free_kick.h"

#include <rcsc/action/basic_actions.h>
#include <rcsc/action/body_go_to_point.h>
#include <rcsc/action/body_intercept.h>
#include <rcsc/action/neck_scan_field.h>
#include <rcsc/action/neck_turn_to_ball.h>
#include <rcsc/action/body_clear_ball.h>
#include <rcsc/action/body_kick_one_step.h>
#include <rcsc/action/body_pass.h>

#include <rcsc/player/player_agent.h>
#include <rcsc/player/debug_client.h>
#include <rcsc/player/world_model.h>
#include <rcsc/player/intercept_table.h>

#include <rcsc/common/logger.h>
#include <rcsc/common/server_param.h>
#include <rcsc/geom/rect_2d.h>
#include <rcsc/geom/line_2d.h>

using namespace rcsc;

const std::string RoleGoalie::NAME( "Goalie" );

/*-------------------------------------------------------------------*/
/*!
  \brief 角色自动注册：把 RoleGoalie 注册到 SoccerRole 工厂（按 NAME 查找）
 */
namespace {
rcss::RegHolder role = SoccerRole::creators().autoReg( &RoleGoalie::create,
                                                       RoleGoalie::name() );
}

/*-------------------------------------------------------------------*/
/*!
  \brief GK 高反应机制 (独立于常规体力策略)

  参考 FM 数据库门将量化评估指标 (球员属性.csv):
    - 反应(Reflexes)    : 球距我方球门越近, reflex 增益越高
    - 预判(Anticipation): 球进入我方半场即提前提升速度
    - 防守站位(Positioning): 平时在小禁区, 防守时扩大到大禁区
    - 出击(Rushing Out)/爆发力: 最近对方球员踏入禁区即开动最大功率
  全部仅使用本地 WorldModel (wm), 不依赖任何全知数据 — 符合 HELIOS 架构.
*/
namespace {

struct GKReflex {
    double level;
    // 0..1 reflex aggressiveness (Reflexes)
    // 中文：0..1 反应激进度 (Reflexes)
    double dashPower;
    // Computed dash power — bypasses StaminaManager's conservative strategy
    // 中文：计算出的冲刺功率 — 绕过 StaminaManager 的保守策略
    bool   defending;
    // Extend to big-penalty-area defense (Positioning/Rushing Out)?
    // 中文：是否扩大到大禁区防守 (Positioning/Rushing Out)
};

struct GKBoxes {
    rcsc::Rect2D field;
    // Whole field
    // 中文：整块场地
    rcsc::Rect2D big_box;
    // Big penalty area (penalty area)
    // 中文：大禁区 (penalty area)
    rcsc::Rect2D small_box;
    // Goal area
    // 中文：小禁区 (goal area)
};

// Build GK's field/penalty/six-yard rectangles from ServerParam.
// 中文：依据 ServerParam 构建门将所需的场地/大禁区/小禁区矩形.
// computeGKReflex shared with doMove to avoid duplicate definition (redundant).
// 中文：computeGKReflex 与 doMove 共用, 避免重复定义 (冗余).
GKBoxes
buildGKBoxes( const rcsc::ServerParam & SP )
{
    GKBoxes b;
    // Whole field (ServerParam has no full-field rect helper, built manually)
    // 中文：整块场地 (ServerParam 未提供整场矩形 helper, 手工构造)
    b.field = rcsc::Rect2D::from_corners(
        rcsc::Vector2D( -SP.pitchHalfLength(), -SP.pitchHalfWidth() ),
        rcsc::Vector2D(  SP.pitchHalfLength(),  SP.pitchHalfWidth() ) );
    // Big / small penalty area use the geometry maintained by the framework directly
    // 中文：大禁区 / 小禁区直接采用框架维护的几何
    // (equivalent to manual field-by-field assembly, and adapts to league ServerParam)
    // 中文：(与手工拼装逐字段等价, 且随联赛 ServerParam 自适应)
    b.big_box   = SP.ourPenaltyArea();
    b.small_box = SP.ourGoalArea();
    return b;
}

GKReflex
computeGKReflex( const rcsc::WorldModel & wm )
{
    const rcsc::ServerParam & SP = rcsc::ServerParam::i();
    const rcsc::Vector2D ball_pos = wm.ball().pos();
    const rcsc::Vector2D our_goal = SP.ourTeamGoalPos();

    GKReflex r;
    r.level = 0.0;
    r.defending = false;

    const GKBoxes boxes = buildGKBoxes( SP );
    const rcsc::Rect2D & big_box = boxes.big_box;

    // (1) the closer the ball is to our goal -> the higher the base reaction (Reflexes / Anticipation)
    // 中文：(1) 球距我方球门越近 -> 基础反应越高 (Reflexes / Anticipation)
    const double dist_goal_to_ball = ball_pos.dist( our_goal );
    const double REFLEX_RANGE = 45.0;
    if ( dist_goal_to_ball < REFLEX_RANGE )
    {
        const double prox = ( REFLEX_RANGE - dist_goal_to_ball ) / REFLEX_RANGE;
        r.level = std::max( r.level, prox );
    }

    // (2) ball within 2x penalty area length of our goal -> increase speed + extend defense
    // 中文：(2) 球距球门在 2 倍禁区长度内 → 提升速度 + 扩大防守到大禁区
    if ( dist_goal_to_ball < 2.0 * SP.penaltyAreaLength() )
    {
        r.level = std::max( r.level, 0.4 );
        // Ball near our goal -> enter defensive state (expand positioning to penalty area)
        // 中文：球在我方球门附近 -> 进入防守态 (扩大站位到大禁区)
        r.defending = true;
    }

    // (2a) ball in our half -> always extend to big box (fixes GK stuck in small box)
    // 中文：(2a) 球在我方半场 → 始终扩到大禁区 (修复门将困在小禁区)
    if ( dist_goal_to_ball < SP.pitchHalfLength() )
    {
        r.level = std::max( r.level, 0.3 );
        r.defending = true;
    }

    // (2b) ball within penalty area of goal -> heightened alert
    // 中文：(2b) 球距球门在 1 倍禁区长度内 -> 更高警觉
    if ( dist_goal_to_ball < SP.penaltyAreaLength() )
    {
        r.level = std::max( r.level, 0.5 );
        r.defending = true;
    }

    // (3) opponent nearest to ball inside penalty area -> extend defense
    // 中文：(3) 离球最近的对方球员 在大禁区内 -> 扩大防守
    {
        const rcsc::PlayerPtrCont & opps = wm.opponentsFromBall();
        if ( ! opps.empty() )
        {
            const rcsc::PlayerObject * nb = opps.front();
            if ( nb && big_box.contains( nb->pos() ) )
            {
                r.defending = true;
            }
        }
    }

    // (4) opponent nearest to self steps into penalty area -> engage max power (Rushing Out)
    // 中文：(4) 离自己最近的对方球员 踏入大禁区 -> 开动最大功率 (爆发力 / Rushing Out)
    {
        const rcsc::PlayerObject * nearest = wm.getOpponentNearestToSelf( 10, false );
        if ( nearest && big_box.contains( nearest->pos() ) )
        {
            r.level = 1.0;
            r.defending = true;
        }
    }

    // (5) fast shot flying toward goal -> near-max reaction
    // 中文：(5) 快速射门飞向球门 -> 接近最大反应
    {
        const Vector2D ball_vel = wm.ball().vel();
        const Vector2D ball_to_goal_dir = our_goal - ball_pos;
        const double dist_bg = ball_to_goal_dir.r();
        const double cos_angle = ( ball_vel.r() > 0.1 && dist_bg > 0.1 )
            ? ball_vel.innerProduct( ball_to_goal_dir ) / ( ball_vel.r() * dist_bg )
            : 0.0;
        if ( ball_vel.r() > 1.5
             && cos_angle > 0.3
             && dist_bg < 2.0 * SP.penaltyAreaLength() )
        {
            r.level = std::max( r.level, 0.9 );
        }
    }

    // Ensure level has at least 0.10 base reaction (v5.1: lowered from 0.2 to save stamina)
    // 中文：确保 level 至少有 0.10 的基础反应 (v5.1: 从 0.2 降低以节省体力)
    r.level = std::max( 0.10, std::min( 1.0, r.level ) );

    // Dash power: linearly rises from 0.35*max to max as reaction intensifies.
    // 中文：冲刺功率: 由 0.35*max 线性升至 max, 随反应增强.
    // v5.1: lowered min from 0.50 to 0.35 — saves ~18.5 stamina/cycle when ball is far
    // 中文：v5.1: 最低功率从 0.50 降到 0.35 — 球远时每周期节省约 18.5 体力
    const double max_p = SP.maxDashPower();
    const double min_p = max_p * 0.35;
    r.dashPower = min_p + ( max_p - min_p ) * r.level;

    // Emergency burst: close-range shot heading toward goal -> 100% power (dive save)
    // 中文：紧急爆发: 近距离射门飞向球门 → 100% 功率 (扑救)
    {
        const Vector2D ball_vel = wm.ball().vel();
        const Vector2D ball_to_goal_dir = our_goal - ball_pos;
        const double dist_bg = ball_to_goal_dir.r();
        const double cos_angle = ( ball_vel.r() > 0.1 && dist_bg > 0.1 )
            ? ball_vel.innerProduct( ball_to_goal_dir ) / ( ball_vel.r() * dist_bg )
            : 0.0;
        if ( ball_vel.r() > 1.2
             && cos_angle > 0.4
             && dist_bg < 1.5 * SP.penaltyAreaLength() )
        {
            r.dashPower = max_p;
            r.level = 1.0;
            r.defending = true;
        }
    }

    return r;
}

} // namespace

/*-------------------------------------------------------------------*/
/*!
  \brief 每周期决策入口：可接球则接，可踢则 doKick，否则执行 doMove
 */
bool
RoleGoalie::execute( PlayerAgent * agent )
{
    static const Rect2D our_penalty( Vector2D( -ServerParam::i().pitchHalfLength(),
                                               -ServerParam::i().penaltyAreaHalfWidth() + 1.0 ),
                                     Size2D( ServerParam::i().penaltyAreaLength() - 1.0,
                                             ServerParam::i().penaltyAreaWidth() - 2.0 ) );

    // --- Evaluate goalkeeper's TacticalContext (GK is always HOLD_POSITION,
    // 中文：─── 评估门将的 TacticalContext（门将恒为 HOLD_POSITION，
    // But use aggression factor to guide ball-out strategy)---
    // 中文：但用 aggression 因子指导出球策略）───
    TacticalContext::instance().evaluate( agent->world(),
                                           agent->world().self().unum() );

    //////////////////////////////////////////////////////////////
    // play_on normal match state
    // 中文：play_on 正常比赛状态

    // Can receive
    // 中文：可接球
    if ( agent->world().time().cycle()
         > agent->world().self().catchTime().cycle() + ServerParam::i().catchBanCycle()
         && agent->world().ball().distFromSelf() < ServerParam::i().catchableArea() * 0.95
         && our_penalty.contains( agent->world().ball().pos() ) )
    {
        dlog.addText( Logger::ROLE,
                      __FILE__": catchable. ball dist=%.1f, my_catchable=%.1f",
                      agent->world().ball().distFromSelf(),
                      ServerParam::i().catchableArea() );
        agent->doCatch();
        agent->setNeckAction( new Neck_TurnToBall() );
    }
    else if ( agent->world().self().isKickable() )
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
  \brief 门将出球：优先安全短传后卫，落后时情境长传，否则清球解围
 */
void
RoleGoalie::doKick( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();
    const Vector2D ball_pos = wm.ball().pos();
    const ServerParam & SP = ServerParam::i();

    // --- Perceive ball distribution assignment from TacticalContext ---
    // 中文：─── 感知 TacticalContext 的出球分配 ───
    const double aggression = TacticalContext::instance().aggressionFactor();
    const int our_score = ( wm.ourSide() == LEFT )
        ? wm.gameMode().scoreLeft() : wm.gameMode().scoreRight();
    const int opp_score = ( wm.ourSide() == LEFT )
        ? wm.gameMode().scoreRight() : wm.gameMode().scoreLeft();
    const int goal_diff = our_score - opp_score;

    dlog.addText( Logger::ROLE,
                  __FILE__": (doKick) agg=%.2f goal_diff=%d",
                  aggression,
                  goal_diff );

    // --- Step 1: try short pass to a nearby defender (P0 enhancement) ---
    // 中文：─── 步骤 1：尝试短传给附近后卫（P0 增强）───
    // Find center backs (unum 2-3) or side backs (unum 4-5) within 35m,
    // 中文：寻找 35m 内的中后卫(unum 2-3)或边后卫(unum 4-5)，（v5.1: 从 25m 扩到 35m）
    // require no opponent on pass line & teammate not pressured.
    // 中文：要求传球线路上无对手、队友未受压。
    const double short_pass_max_dist = 35.0;
    int best_mate = 0;
    double best_mate_score = -1.0;
    Vector2D best_mate_pos;

    for ( auto & mate : wm.teammates() )
    {
        const int mate_unum = mate.unum();
        // Short-pass only to defenders (CB 2-3, SB 4-5, DM 6)
        // 中文：仅短传给防守球员（中后卫 2-3、边后卫 4-5、后腰 6）
        if ( mate_unum < 2 || mate_unum > 6 ) continue;
        if ( mate.posCount() > 10 ) continue;
        // too old position info
        // 中文：位置信息过于陈旧

        const double dist = mate.pos().dist( ball_pos );
        if ( dist > short_pass_max_dist ) continue;

        // Single pass over opponents: simultaneously decide teammate pressured and pass lane blocked.
        // 中文：单次遍历 opponents: 同时判定「队友受压」与「传球线路被封」.
        // Original implementation looped over the same opponents twice; merged into one here, behavior unchanged.
        // 中文：原实现分两次循环遍历同一批对手, 此处合并为一次, 行为与之前一致.
        bool under_pressure = false;
        bool lane_blocked = false;
        const Vector2D gk_to_mate = mate.pos() - ball_pos;
        const double mt_dist = gk_to_mate.r();
        for ( auto & opp : wm.opponents() )
        {
            if ( ! under_pressure
                 && opp.pos().dist( mate.pos() ) < 3.0 )
            {
                under_pressure = true;
            }
            if ( ! lane_blocked
                 && mt_dist > 0.01 )
            {
                // Whether the opponent lies on the GK->teammate pass lane (perpendicular distance < 3m)
                // 中文：对手是否位于 GK→队友 的传球线路上 (垂距 < 3m)
                const Vector2D gk_to_opp = opp.pos() - ball_pos;
                const double proj_dist = gk_to_opp.innerProduct( gk_to_mate )
                                         / mt_dist;
                if ( proj_dist > 0 && proj_dist < dist )
                {
                    const double perp_dist = ( gk_to_opp
                        - ( gk_to_mate / mt_dist ) * proj_dist ).r();
                    if ( perp_dist < 3.0 )
                    {
                        lane_blocked = true;
                    }
                }
            }
            if ( under_pressure && lane_blocked ) break;
        }
        if ( under_pressure ) continue;
        if ( lane_blocked ) continue;

        // Score: prefer closer teammate; center back over side back
        // 中文：评分：优先更近的队友，中后卫优先于边后卫
        double score = ( 35.0 - dist ) / 35.0;
        // v5.1: match short_pass_max_dist
        // 中文：v5.1：与 short_pass_max_dist 保持一致
        if ( mate_unum <= 3 ) score *= 1.2;
        // CB bonus
        // 中文：中后卫加成
        if ( mate_unum == 6 ) score *= 0.9;
        // DM slight penalty (riskier)
        // 中文：DM 轻微减分（风险更高）

        if ( score > best_mate_score )
        {
            best_mate_score = score;
            best_mate = mate_unum;
            best_mate_pos = mate.pos();
        }
    }

    // if suitable teammate found & short-pass probability check passes, do short pass
    // 中文：若找到合适队友且短传概率检查通过，则执行短传
    if ( best_mate > 0
         && best_mate_score > 0.3 )
    {
        dlog.addText( Logger::ROLE,
                      __FILE__": (doKick) short pass to #%d (score=%.2f)",
                      best_mate, best_mate_score );
        agent->debugClient().addMessage( "GK_ShortPass#%d", best_mate );
        // Fix: was max(1.2, kickRate*0.7) — kickRate()<=1 makes the second
        // term <=0.7, so the speed was the constant 1.2, which decays to a
        // stop after ~20m; receivers 20-35m away never received these passes.
        // Now scaled by distance, clamped to the one-step kickable maximum.
        // 中文：修复：原 max(1.2, kickRate*0.7) 恒等于 1.2（第二项恒≤0.7），
        // 1.2 球速最多滚 20m，20-35m 的接应者根本接不到。改为按距离定速，
        // 上限为一步踢可达的最大球速。
        {
            const double gk_pass_dist = wm.ball().pos().dist( best_mate_pos );
            const double gk_pass_speed = std::min(
                wm.self().kickRate() * ServerParam::i().maxPower(),
                std::max( 1.2, gk_pass_dist / 8.0 ) );
            Body_KickOneStep( best_mate_pos, gk_pass_speed ).execute( agent );
        }
        agent->setNeckAction( new Neck_ScanField() );
        return;
    }

    // --- Step 2: contextual clear ---
    // 中文：─── 步骤 2：情境化解围 ───
    // behind -> aggressive long pass to front; ahead -> safe clearance
    // 中文：落后 → 积极长传前场；领先 → 稳妥清球
    if ( aggression > 0.6 )
    {
        // High aggression (when behind): longer kicks to push ball forward.
        // 中文：高侵略性（落后时）：尝试更长的踢球送向前场
        Vector2D target_point;
        double pass_speed = 0.0;
        if ( Body_Pass::get_best_pass( wm, &target_point, &pass_speed, NULL )
             && target_point.x > 0.0 )
             // must go forward
             // 中文：必须向前推进
        {
            dlog.addText( Logger::ROLE,
                          __FILE__": (doKick) aggressive pass to (%.1f,%.1f)",
                          target_point.x, target_point.y );
            agent->debugClient().addMessage( "GK_AggressivePass" );
            Body_KickOneStep( target_point, pass_speed ).execute( agent );
            agent->setNeckAction( new Neck_ScanField() );
            return;
        }
    }

    // --- Step 3: default -- clear to wing if safe, else body clear (v5.1) ---
    // 中文：─── 步骤 3：默认——安全时定向边路清球，否则大脚（v5.1）───
    {
        bool wing_clear_done = false;
        const Vector2D ball_pos = wm.ball().pos();
        // Try wing clear: find a teammate on the wing (|y| > 15) within 30m, no opp within 5m
        // 中文：尝试边路清球：找边路(|y|>15)30m内队友，且5m内无对手
        for ( auto & mate : wm.teammates() )
        {
            if ( mate.unum() == 1 ) continue;
            if ( mate.posCount() > 10 ) continue;
            if ( mate.pos().absY() < ServerParam::i().pitchHalfWidth() * 0.44 ) continue; // ≈15m，去裸数字
            // must be on wing
            // 中文：必须在边路（|y| ≳ 场地半宽×0.44 ≈ 15m，用比例替代硬编码）
            const double dist = mate.pos().dist( ball_pos );
            if ( dist > 30.0 || dist < 5.0 ) continue;
            // Check no opponent within 5m of target
            // 中文：确认目标点 5m 内无对手
            bool opp_near = false;
            for ( auto & opp : wm.opponents() )
            {
                if ( opp.pos().dist( mate.pos() ) < 5.0 ) { opp_near = true; break; }
            }
            if ( opp_near ) continue;
            // Safe wing target found
            // 中文：找到安全的边路目标点
            Body_KickOneStep( mate.pos(), SP.ballSpeedMax() * 0.8 ).execute( agent );
            agent->debugClient().addMessage( "GK_WingClear" );
            agent->setNeckAction( new Neck_ScanField() );
            wing_clear_done = true;
            break;
        }
        if ( ! wing_clear_done )
        {
            Body_ClearBall().execute( agent );
            agent->setNeckAction( new Neck_ScanField() );
        }
    }
}

/*-------------------------------------------------------------------*/
/*!
  \brief 多状态门将移动系统

  状态优先级:
    1. 出击拦截 — 仅当拦截点在「场地内且大禁区内」才出击 (修复追出场地 bug)
    2. 追球     — 仅当球在场地内 (Bhv_GoalieChaseBall, 同样受场地约束)
    3. 动态站位 — 小禁区常态站位, 防守时扩大到大禁区; 冲刺力度由
                  GK 高反应机制 (computeGKReflex) 决定, 独立于常规体力策略
*/
void
RoleGoalie::doMove( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();
    const Vector2D ball_pos = wm.ball().pos();
    const Vector2D self_pos = wm.self().pos();
    const Vector2D our_goal = ServerParam::i().ourTeamGoalPos();
    const ServerParam & SP = ServerParam::i();

    // Field and big/small penalty-area rectangles (per LEARNING_GUIDE.md and ServerParam)
    // 中文：场地与大/小禁区矩形 (依据 LEARNING_GUIDE.md 与 ServerParam)
    const GKBoxes boxes = buildGKBoxes( SP );
    const Rect2D & field    = boxes.field;
    const Rect2D & big_box  = boxes.big_box;
    const Rect2D & small_box = boxes.small_box;

    const int self_min = wm.interceptTable()->selfReachCycle();
    const int mate_min = wm.interceptTable()->teammateReachCycle();
    const int opp_min  = wm.interceptTable()->opponentReachCycle();

    // ============================================================
    // State 0: shot save — detect fast shots heading toward goal (DIVE SAVE)
    // 中文：State 0: 射门扑救 — 检测快速射门并飞身扑救
    // ============================================================
    {
        const Vector2D ball_vel = wm.ball().vel();
        const Vector2D ball_to_goal = our_goal - ball_pos;
        const double dist_ball_goal = ball_to_goal.r();
        const double ball_speed = ball_vel.r();
        const double cos_angle = ( ball_speed > 0.1 && dist_ball_goal > 0.1 )
            ? ball_vel.innerProduct( ball_to_goal ) / ( ball_speed * dist_ball_goal )
            : 0.0;
        // v14 FIX-C3: Expanded save detection range (2.5→3.0 × penalty area length)
        // 中文：v14 FIX-C3: 扩大扑救检测范围（2.5→3.0 倍禁区长度）
        const double save_dist_threshold = 3.0 * SP.penaltyAreaLength();

        // Fix: tightened the dive-save trigger. Old thresholds (speed>1.0,
        // cos>0.3, dist<49.5m) fired on almost any goalward pass, so the GK
        // kept sprinting to the goal line and oscillated. Now it takes an
        // actual shot: faster, more directly goalward, and within ~36m.
        // 中文：修复：收紧扑救触发。旧阈值（球速>1.0、cos>0.3、49.5m 内）几乎
        // 任何朝球门的传球都会触发，门将反复冲门线、站位震荡。现在只有
        // 真射门（更快、更正对球门、36m 内）才触发。
        if ( ball_speed > 1.7
             && cos_angle > 0.45
             && dist_ball_goal < save_dist_threshold * 0.73 )
        {
            // Predict where ball will cross the goal-line plane or GK intercept line
            // 中文：预测球越过门线或门将拦截线的位置
            const double speed_toward_goal = ball_speed * cos_angle;
            const double t_est = dist_ball_goal / std::max( speed_toward_goal, 0.5 );
            Vector2D predicted = wm.ball().inertiaPoint( std::min( static_cast<int>( t_est ), 20 ) );

            // Save point: between current GK position and goal, stepping forward to meet ball
            // 中文：扑救点: 在当前门将位置和球门之间，主动前迎
            const double goal_y_max = SP.goalWidth() * 0.5 * 1.3;
            // Wider Y coverage: 1.3x goal half-width (was 1.0x)
            // 中文：更宽的 Y 覆盖: 1.3 倍球门半宽 (原 1.0 倍)
            double save_y = std::max( -goal_y_max, std::min( goal_y_max, predicted.y ) );

            // === 斜射横向补偿: 球有显著 y 方向速度时，额外偏移补偿 ===
            // 中文：斜射时球横向飞行快，扑救点需向横向运动方向多偏 0.5m
            {
                const double lateral_speed = std::fabs( ball_vel.y );
                if ( lateral_speed > 0.5 )
                {
                    const double lateral_bias = ( ball_vel.y > 0.0 ? 1.0 : -1.0 )
                        * std::min( lateral_speed * 0.3, 1.5 );
                    save_y += lateral_bias;
                    save_y = std::max( -goal_y_max, std::min( goal_y_max, save_y ) );
                }
            }

            // Step forward from goal line to meet the ball (1.5m, was 0.5m)
            // 中文：从门线前迎 1.5m (原 0.5m)
            Vector2D save_point = our_goal;
            save_point.y = save_y;
            Vector2D goal_to_ball_dir = ( ball_pos - our_goal );
            double gtb_r = goal_to_ball_dir.r();
            if ( gtb_r > 0.1 )
            {
                // Meet ball 2.5m in front of goal line (dive forward)
                // 中文：在门线前方 2.5m 迎球 (飞身扑救)（v5.1: 从 1.5 前移到 2.5，多覆盖射门角度）
                save_point += ( goal_to_ball_dir / gtb_r ) * 2.5;
            }

            // === b66 (A1): 就近截断点优先 ===
            // 中文：球路径上离 GK 最近的点若在场内，优先作为扑救点。
            //       原逻辑固定门前 2.5m 迎前——66' 观测（40号档§14.6/14.7）实证：
            //       GK 常态距球路径 2~5m（87% 物理可达），但被派去 5~8m 外的门前点，
            //       扑救窗口(2~8cyc)内不可达 → 失球。本刀只改扑救点选择，单变量。
            {
                const double cross_x = SP.ourTeamGoalLineX();
                const double t_cross = ( std::fabs( ball_vel.x ) > 0.3 )
                    ? ( cross_x - ball_pos.x ) / ball_vel.x
                    : 20.0;
                const Vector2D path_end( cross_x, ball_pos.y + ball_vel.y * t_cross );
                const Vector2D seg = path_end - ball_pos;
                const double seg2 = seg.r2();
                const double s = ( seg2 > 1e-6 )
                    ? std::max( 0.0, std::min( 1.0,
                        ( self_pos - ball_pos ).innerProduct( seg ) / seg2 ) )
                    : 0.0;
                const Vector2D p_near = ball_pos + seg * s;
                if ( field.contains( p_near ) )
                {
                    save_point = p_near;
                    dlog.addText( Logger::ROLE,
                                  __FILE__": (doMove) DIVE_SAVE near=(%.1f,%.1f)",
                                  p_near.x, p_near.y );
                }
            }

            // FIX (v15): save_point 位于门线前 ~2.5m (x≈-50)。原 save_x_min = ourPenaltyAreaLineX()-3.0 = -39,
            //      用 'save_point.x > save_x_min' 比较, 因 -50 > -39 恒为假, 导致 save_reachable 永假、
            //      State 0 整体失效 —— 这正是"门将在线却从不扑救"的根因。
            //      修正为合理可扑区间: 门线内 1m (≈-51.5) ≤ x ≤ 禁区线外扩 3m (≈-33)
            // 中文：修复可扑区间符号错误（根因：门将在线但扑救动作从未发生）
            // v16 (合规化): 用 Rect2D 区域包含替代绝对坐标区间比较，符合"相对坐标/区域包含"铁律
            // 中文：v16: 以 ourPenaltyArea() 为基构造可扑区域（门线内 1m ~ 禁区线外扩 3m，y 上下各外扩 3m），
            //      与原 save_x_min/save_x_max/save_y_max 数值等价，仅表达合规
            Rect2D save_region = SP.ourPenaltyArea();
            save_region.setMinX( SP.ourTeamGoalLineX() + 1.0 );    // ≈ -51.5, 门线内侧 1m
            save_region.setMaxX( SP.ourPenaltyAreaLineX() + 3.0 ); // ≈ -33, 禁区线外扩 3m
            save_region.setMinY( save_region.minY() - 3.0 );       // y 下扩 3m
            save_region.setMaxY( save_region.maxY() + 3.0 );       // y 上扩 3m
            const bool save_reachable = ( save_region.contains( save_point )
                                          && field.contains( save_point ) );

            if ( save_reachable )
            {
                // v5.1+: Prefer Body_Intercept (tracks ball trajectory) over fixed save_point
                // 中文：v5.1+: 优先用 Body_Intercept（追踪球轨迹）而非固定扑救点
                const Vector2D gk_intercept_est = wm.ball().inertiaPoint( self_min );
                // v14 FIX-C1: Relaxed from <=8 to <=12 for faster reaction to shots
                // 中文：v14 FIX-C1: 从 <=8 放宽到 <=12，更快反应射门
                const bool can_intercept = ( self_min <= 12
                    && save_region.contains( gk_intercept_est )
                    && field.contains( gk_intercept_est ) );

                dlog.addText( Logger::ROLE,
                              __FILE__": (doMove) DIVE_SAVE: pred=(%.1f,%.1f) save=(%.1f,%.1f) t=%d self_min=%d",
                              predicted.x, predicted.y, save_point.x, save_point.y,
                              static_cast<int>( t_est ), self_min );
                agent->debugClient().addMessage( "GK_DiveSave" );

                if ( can_intercept )
                {
                    // Track ball trajectory — more accurate than fixed point
                    // 中文：追踪球轨迹 — 比固定点更精确
                    Body_Intercept().execute( agent );
                }
                else
                {
                    // Fallback: go to calculated save point
                    // 中文：后备：去计算的扑救点
                    Body_GoToPoint( save_point, 0.1, SP.maxDashPower() ).execute( agent );
                }
                agent->setNeckAction( new Neck_TurnToBall() );
                return;
            }
        }
    }

    // ============================================================
    // State 1: come out to intercept — GK can reach ball first and ball is near the box
    // 中文：State 1: 出击拦截 — GK 能先到球且球在禁区附近
    // ============================================================
    // Condition: GK reaches ball first (self_min <= opp_min && self_min <= mate_min + 1)
    // 中文：条件: GK 能先到球 (self_min <= opp_min && self_min <= mate_min + 1)
    // and the ball is within the penalty area (ball_x < -36)
    // 中文：且球在禁区范围内 (ball_x < -36)
    // Or ball within 5m in front of GK (close free ball)
    // 中文：或球在 GK 前方 5m 以内 (近距离空球)
    if ( ! wm.existKickableTeammate()
         && self_min <= opp_min
         && self_min <= mate_min + 1
         && self_min <= 9 )
         // v5.1: relaxed from <=6 to <=9 — GK at x≈-47 needs ~9 cycles to reach box edge (~12m)
         // 中文：v5.1: 从 <=6 放宽到 <=9 — GK 在 x≈-47 需约 9 周期到达禁区边缘(~12m)
    {
        const Vector2D intercept_est = wm.ball().inertiaPoint( self_min );

        // Rush-out range: entire big penalty area (v5.1: use big_box.contains for full coverage)
        // 中文：出击范围: 整个大禁区 (v5.1: 用 big_box.contains 覆盖全禁区)
        const double rush_y_max = SP.penaltyAreaHalfWidth() + SP.penaltyAreaLength() * 0.2;
        if ( field.contains( intercept_est )
             && big_box.contains( intercept_est )
             && intercept_est.absY() < rush_y_max )
        {
            dlog.addText( Logger::ROLE,
                          __FILE__": (doMove) RUSH: self_min=%d int_pt=(%.1f,%.1f)",
                          self_min, intercept_est.x, intercept_est.y );
            agent->debugClient().addMessage( "GK_Rush" );

            Body_Intercept().execute( agent );
            agent->setNeckAction( new Neck_TurnToBall() );
            return;
        }
    }

    // ============================================================
    // State 1.5 (b67): goalward reachable ball — proactive intercept
    // 中文：State 1.5 (批67): 朝门且几何可达的球 — 主动拦截
    // ============================================================
    // 66'/67' 观测（40号档 §14/§18）: 球速<=1.7 或 cos<=0.45 的朝门球在
    // State 0/1/1b 全不接（触发缝），GK 57% 停 DynPos 看球滚进。
    // 本分支补缝：几何可达才出击（防 v14 旧版宽触发「反复冲门线震荡」
    // 翻车重演）；对手 2m 内/控球中不出击（铁律 14: 贴球追球必输, 65b' 定谳）。
    // 预注册=球队知识库 40 号档 §19（参数锁定, 不得事后调整）
    {
        const Vector2D bvel = wm.ball().vel();
        const double bspeed = bvel.r();
        const Vector2D ball_to_goal_v = our_goal - ball_pos;
        const double dist_bg = ball_to_goal_v.r();
        const double cos_ag = ( bspeed > 0.4 && dist_bg > 0.1 )
            ? bvel.innerProduct( ball_to_goal_v ) / ( bspeed * dist_bg )
            : 0.0;

        if ( bspeed > 0.4
             && cos_ag > 0.30
             && ! wm.existKickableOpponent() )
        {
            // 球位置: 比我方禁区线外扩 4m 更靠门（侧别自适应, ≈-32/+32）
            const double front_x = SP.ourPenaltyAreaLineX() + 4.0;
            const bool ball_in_front_zone =
                ( SP.ourTeamGoalLineX() < 0.0 )
                ? ( ball_pos.x < front_x )
                : ( ball_pos.x > front_x );

            double opp_ball_dist = 10000.0;
            wm.getOpponentNearestTo( ball_pos, 30, &opp_ball_dist );

            if ( ball_in_front_zone && opp_ball_dist > 2.0 )
            {
                const double spd_goal = std::max( bspeed * cos_ag, 0.5 );
                const double t_goal = dist_bg / spd_goal;

                if ( t_goal <= 30.0 )
                {
                    // 球→门线路径线段上离 GK 最近点（结构同 b66 补丁）
                    const double cross_x = SP.ourTeamGoalLineX();
                    const double t_cross = ( std::fabs( bvel.x ) > 0.3 )
                        ? ( cross_x - ball_pos.x ) / bvel.x
                        : 20.0;
                    const bool x_toward_goal =
                        ( std::fabs( bvel.x ) > 0.3 )
                        ? ( bvel.x * ( cross_x - ball_pos.x ) > 0.0 )
                        : true;
                    const Vector2D path_end( cross_x,
                                             ball_pos.y + bvel.y * t_cross );
                    const Vector2D seg = path_end - ball_pos;
                    const double seg2 = seg.r2();
                    const double seg_len = std::sqrt( seg2 );
                    double s = ( seg2 > 1e-6 )
                        ? ( ( self_pos - ball_pos ).innerProduct( seg ) / seg2 )
                        : 0.0;
                    s = std::max( 0.0, std::min( 1.0, s ) );
                    const Vector2D p_near = ball_pos + seg * s;
                    // s>=0.02: 拦截点在球前方（球尚未越过 GK 投影）
                    if ( x_toward_goal
                         && s >= 0.02
                         && field.contains( p_near )
                         && field.contains( ball_pos ) )
                    {
                        const double t_ball_pn = ( s * seg_len ) / std::max( bspeed, 0.3 );
                        const double t_gk_pn = self_pos.dist( p_near ) / 1.05; // GK 速度上限 m/cyc（批66' 定标）
                        // 几何可达: GK 先于球抵达路径拦截点
                        if ( t_gk_pn <= std::max( t_ball_pn, 1.0 ) )
                        {
                            dlog.addText( Logger::ROLE,
                                          __FILE__": (doMove) b67: state1.5 intercept: pn=(%.1f,%.1f) t_gk=%.1f t_ball=%.1f tg=%.1f opp=%.1f",
                                          p_near.x, p_near.y,
                                          t_gk_pn, t_ball_pn, t_goal, opp_ball_dist );
                            agent->debugClient().addMessage( "GK_B67Intercept" );
                            Body_Intercept( false ).execute( agent );
                            agent->setNeckAction( new Neck_TurnToBall() );
                            return;
                        }
                    }
                }
            }
        }
    }

    // ============================================================
    // State 1b: original condition for Bhv_GoalieChaseBall (fallback)
    // 中文：State 1b: Bhv_GoalieChaseBall 的原始条件 (后备)
    // ============================================================
    if ( Bhv_GoalieChaseBall::is_ball_chase_situation( agent ) )
    {
        // BUG FIX: chase ball only when inside field, avoid chasing out
        // 中文：BUG FIX: 仅在球位于场地内时追球, 避免追出场地
        if ( field.contains( ball_pos ) )
        {
            dlog.addText( Logger::ROLE,
                          __FILE__": (doMove) ChaseBall" );
            agent->debugClient().addMessage( "GK_Chase" );
            Bhv_GoalieChaseBall().execute( agent );
            return;
        }
    }

    // ============================================================
    // State 1c: RECOVERY — GK out of position after save attempt, return to base
    // 中文：State 1c: 回位恢复 — 扑救后偏离球门，快速回到基础站位
    // 斜射扑救失败后 GK 可能偏离到禁区边缘，此时若球无即时威胁则全速回位
    // ============================================================
    {
        const double goal_dist_self = self_pos.dist( our_goal );
        // GK 偏离条件: 距球门中心 > 12m (正常站位约 5-8m)
        // 中文：偏离阈值 12m
        const bool out_of_position = ( goal_dist_self > 12.0 );
        // 球无即时威胁: 非对手可踢状态、球速不快、球不在禁区深处
        // 中文：安全条件
        const bool ball_not_threatening = ( ! wm.existKickableOpponent()
            && wm.ball().vel().r() < 1.0
            && ball_pos.dist( our_goal ) > SP.penaltyAreaLength() * 1.5 );

        if ( out_of_position && ball_not_threatening )
        {
            // 回位目标: 球门中心前方 3m，y 朝球方向微偏
            // 中文：基础站位
            Vector2D recovery_pos = our_goal;
            recovery_pos.x += 3.0; // 门线前 3m
            // y 方向略微朝球偏移 (保持对球的基本朝向)
            recovery_pos.y = std::max( -SP.goalWidth() * 0.3,
                                       std::min( SP.goalWidth() * 0.3, ball_pos.y * 0.2 ) );

            dlog.addText( Logger::ROLE,
                          __FILE__": (doMove) RECOVERY: self=(%.1f,%.1f) goal_dist=%.1f",
                          self_pos.x, self_pos.y, goal_dist_self );
            agent->debugClient().addMessage( "GK_Recovery" );
            Body_GoToPoint( recovery_pos, 0.3, SP.maxDashPower() ).execute( agent );
            agent->setNeckAction( new Neck_TurnToBall() );
            return;
        }
    }

    // ============================================================
    // GK high-reaction mechanism (independent of normal stamina strategy) -- local WorldModel only
    // 中文：GK 高反应机制 (独立于常规体力策略) — 仅用本地 WorldModel
    // ============================================================
    const GKReflex reflex = computeGKReflex( wm );

    // ============================================================
    // State 2: dynamic positioning — stay in the small box normally, expand to the big box when defending
    // 中文：State 2: 动态站位 — 平时在小禁区, 防守时扩大到大禁区
    // ============================================================
    {
        // Goal center
        // 中文：球门中心
        const Vector2D goal_center = SP.ourTeamGoalPos();

        // Vector from goal to ball (OUTWARD — this is the critical fix)
        // 中文：从球门指向球的方向（向外 — 这是关键修复）
        // Old code used ball_to_goal (inward) which pushed GK behind goal line → clamped back → stuck on line
        // 中文：旧代码用 ball_to_goal（向内）导致门将推向门线后方→被钳制回→贴死门线
        const Vector2D goal_to_ball = ball_pos - goal_center;
        const double dist_goal_to_ball = goal_to_ball.r();

        // GK positioning depth: adjust by ball distance (relative to penalty area)
        // 中文：GK 站位深度: 根据球距调整 (相对禁区长度)
        double gk_advance_ratio = 0.0;
        if ( dist_goal_to_ball > 0.1 )
        {
            if ( dist_goal_to_ball < 0.8 * SP.penaltyAreaLength() )
                gk_advance_ratio = 0.75;
                // Ball very close (< ~13m): aggressive rush to seal angles (was 0.55)
                // 中文：球很近 (< ~13m): 激进前出封角度 (原 0.55)
            else if ( dist_goal_to_ball < 1.3 * SP.penaltyAreaLength() )
                gk_advance_ratio = 0.50;
                // Medium distance (~13-21m): come out to penalty spot
                // 中文：中距离 (~13-21m): 出击到点球点
            else
                gk_advance_ratio = 0.20;
                // Ball far (> ~21m): hold depth. Fix: was 0.35, which put the
                // GK at x≈-34.5 with the ball at midfield — a chip over the
                // top needs a 15m+ retreat and gets beaten regularly.
                // 中文：球远 (> ~21m): 收住站位。修复：原 0.35 会把门将顶到
                // x≈-34.5（球在中圈时），被过顶吊射打身后几乎必丢。
        }

        // Fix: hard cap on how far the GK may stand from the goal line.
        // 10m keeps the keeper inside ~x=-42.5 and reachable for lobs.
        // 中文：修复：硬性限制门将离门线的最大前出距离（10m，
        // 站位不浅于约 x=-42.5），保证吊身后时来得及回追。
        double advance_dist = dist_goal_to_ball * gk_advance_ratio;
        advance_dist = std::min( advance_dist, 10.0 );
        // Move from goal center TOWARD ball by advance_dist
        // 中文：从球门中心向球方向移动 advance_dist
        Vector2D target_pos = goal_center
            + ( goal_to_ball / std::max( dist_goal_to_ball, 1e-6 ) ) * advance_dist;

        // Y offset: block shooting angle, reduce as GK advances
        // 中文：Y 偏移: 封堵射门角度，随前出距离递减
        // Wider Y when defending (big box): cover more lateral range
        // 中文：防守态更宽 Y 覆盖: 封堵更多角度
        const double gk_y_max = reflex.defending
            ? std::max( SP.goalWidth() * 0.5 * 1.1, SP.penaltyAreaHalfWidth() * 0.6 )
            : SP.goalWidth() * 0.5 * 1.1;
        // v14 FIX-L1: Y tracking — use predicted ball y when ball is in flight toward goal
        // 中文：v14 FIX-L1: Y 跟踪 — 球飞向球门时用预测落点 y 替代当前球 y
        // This lets GK pre-position at the predicted shot destination
        // 中文：让门将预先移动到预测射门落点
        double target_y = ball_pos.y;
        {
            const Vector2D bvel = wm.ball().vel();
            const double bspeed = bvel.r();
            if ( bspeed > 1.0 )
            {
                const Vector2D ball_to_goal_dir = goal_center - ball_pos;
                const double dbg = ball_to_goal_dir.r();
                const double cos_ang = ( dbg > 0.1 )
                    ? bvel.innerProduct( ball_to_goal_dir ) / ( bspeed * dbg )
                    : 0.0;
                if ( cos_ang > 0.3 && dbg > 1.0 )
                {
                    // Ball heading toward goal: predict where it arrives
                    // 中文：球飞向球门：预测到达位置
                    const double speed_toward = bspeed * cos_ang;
                    int cycles = static_cast<int>( dbg / std::max( speed_toward, 0.5 ) );
                    cycles = std::min( cycles, 20 );
                    const Vector2D predicted = wm.ball().inertiaPoint( cycles );
                    target_y = predicted.y;
                }
            }
            // === 斜射预判: 对手持球且处于斜射角度 → 偏向近门柱 ===
            // 中文：斜射大概率打近柱，GK 提前偏移封堵
            else if ( wm.existKickableOpponent()
                      && dist_goal_to_ball < 2.0 * SP.penaltyAreaLength() )
            {
                const AbstractPlayerObject * opp = wm.interceptTable()->fastestOpponent();
                if ( opp && opp->pos().isValid() )
                {
                    const Vector2D opp_pos = opp->pos();
                    const Vector2D opp_to_goal = goal_center - opp_pos;
                    const double opp_goal_dist = opp_to_goal.r();
                    if ( opp_goal_dist > 1.0 )
                    {
                        // 斜射角度: 对手 y 偏离球门中心 > 5m 且距门 < 30m
                        // 中文：对角射门条件
                        const double opp_y_abs = std::fabs( opp_pos.y );
                        if ( opp_y_abs > 5.0 && opp_goal_dist < 30.0 )
                        {
#ifdef FM_ENABLE_MOVE_FIX
                            // S10-B5b: center bias instead of near-post bias.
                            // The old "diagonal shots aim at the near post"
                            // assumption is inverted by the data: across 20+
                            // matches, 70-76% of opponent shots CROSS the
                            // goal face (start-y vs crossing-y correlation
                            // -0.41~-0.55) and the crossing-point prior is
                            // 90% within |y|<8. Biasing toward the near post
                            // put the keeper on the wrong half (measured
                            // standing-to-crossing deviation 11.4-12.3m).
                            // Shrinking toward center minimizes the expected
                            // distance to ANY crossing point.
                            // 中文：B5-b：用中心收缩替换近柱偏置。旧假设
                            // "斜射打近柱"被实测反转:20+ 场中 70-76% 对手
                            // 射门穿门(起点/落点相关 -0.41~-0.55),落点先验
                            // 90% 在 |y|<8。近柱偏置把门将推向错误半边
                            // (实测站位-落点偏差 11.4-12.3m);向中心收缩
                            // 对任何落点的期望距离最小。
                            target_y = target_y * 0.4;
#else
                            // 偏向近门柱: 球在哪侧就偏哪侧 (60% 权重给近柱)
                            // 中文：近柱优先
                            const double near_post_y = ( opp_pos.y > 0.0 )
                                ? SP.goalWidth() * 0.5 * 0.8
                                : -SP.goalWidth() * 0.5 * 0.8;
                            target_y = target_y * 0.4 + near_post_y * 0.6;
#endif
                        }
                    }
                }
            }
        }
        target_y = std::max( -gk_y_max, std::min( gk_y_max, target_y ) );
        target_pos.y = target_y;

        // Choose which box to pinch by threat: defensive -> big box, else -> small box (defensive positioning)
        // 中文：根据威胁选择夹取禁区: 防守态 -> 大禁区, 否则 -> 小禁区 (防守站位)
        // Note: computeGKReflex has relaxed defending condition, true when ball is in our half
        // 中文：注意: computeGKReflex 已放宽 defending 条件, 球在我方半场时即为 true
        const Rect2D & clamp_box = reflex.defending ? big_box : small_box;
        if ( target_pos.x < clamp_box.minX() + 1.0 ) target_pos.x = clamp_box.minX() + 1.0;
        if ( target_pos.x > clamp_box.maxX() - 1.0 ) target_pos.x = clamp_box.maxX() - 1.0;
        if ( target_pos.y < clamp_box.minY() + 1.0 ) target_pos.y = clamp_box.minY() + 1.0;
        if ( target_pos.y > clamp_box.maxY() - 1.0 ) target_pos.y = clamp_box.maxY() - 1.0;

        // Anti-lob: stay within ball x (kept).
        // 中文：防吊射: 站位不超过球所在 x (保留)
        if ( target_pos.x > ball_pos.x ) target_pos.x = ball_pos.x;

        // Hard safety: never leave the field
        // 中文：硬性安全: 绝不离开场地
        if ( target_pos.x < field.minX() ) target_pos.x = field.minX();
        if ( target_pos.x > field.maxX() ) target_pos.x = field.maxX();
        if ( target_pos.y < field.minY() ) target_pos.y = field.minY();
        if ( target_pos.y > field.maxY() ) target_pos.y = field.maxY();

        dlog.addText( Logger::ROLE,
                      __FILE__": (doMove) DynPos: target=(%.1f,%.1f) reflex=%.2f defend=%d",
                      target_pos.x, target_pos.y, reflex.level, reflex.defending );
        agent->debugClient().addMessage( "GK_DynPos" );
        agent->debugClient().setTarget( target_pos );

        // Dash power: from high-reaction mechanism (no StaminaManager call, independent of normal stamina strategy)
        // 中文：冲刺力度: 来自高反应机制 (不调用 StaminaManager, 独立于常规体力策略)
        double dash_power = reflex.dashPower;
        const double dist_to_target = self_pos.dist( target_pos );

        // Emergency burst: reflex.level 1.0 means shot detected — no slowdown
        // 中文：紧急爆发: reflex.level=1.0 表示检测到射门 — 不减速
        if ( reflex.level < 0.95 )
        {
            if ( dist_to_target < 2.0 )
            {
                dash_power *= 0.6;
                // Very close, moderate slowdown (was 0.5)
                // 中文：很近了, 适度减速 (原 0.5)
            }
            else if ( dist_to_target < 5.0 )
            {
                dash_power *= 0.80;
                // Keep higher power at medium distance (was 0.75)
                // 中文：中距离保持较高功率 (原 0.75)
            }
        }

        if ( ! Body_GoToPoint( target_pos, 0.5, dash_power ).execute( agent ) )
        {
            Body_TurnToBall().execute( agent );
        }
        agent->setNeckAction( new Neck_TurnToBall() );
        return;
    }
}
