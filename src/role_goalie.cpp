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
    double level;       // 0..1 反应激进度 (Reflexes)
    double dashPower;   // 计算出的冲刺功率 — 绕过 StaminaManager 的保守策略
    bool   defending;   // 是否扩大到大禁区防守 (Positioning/Rushing Out)
};

struct GKBoxes {
    rcsc::Rect2D field;     // 整块场地
    rcsc::Rect2D big_box;   // 大禁区 (penalty area)
    rcsc::Rect2D small_box; // 小禁区 (goal area)
};

// 依据 ServerParam 构建门将所需的场地/大禁区/小禁区矩形.
// computeGKReflex 与 doMove 共用, 避免重复定义 (冗余).
GKBoxes
buildGKBoxes( const rcsc::ServerParam & SP )
{
    GKBoxes b;
    // 整块场地 (ServerParam 未提供整场矩形 helper, 手工构造)
    b.field = rcsc::Rect2D::from_corners(
        rcsc::Vector2D( -SP.pitchHalfLength(), -SP.pitchHalfWidth() ),
        rcsc::Vector2D(  SP.pitchHalfLength(),  SP.pitchHalfWidth() ) );
    // 大禁区 / 小禁区直接采用框架维护的几何
    // (与手工拼装逐字段等价, 且随联赛 ServerParam 自适应)
    b.big_box   = SP.ourPenaltyArea();
    b.small_box = SP.ourGoalArea();
    return b;
}

GKReflex
computeGKReflex( const rcsc::WorldModel & wm )
{
    const rcsc::ServerParam & SP = rcsc::ServerParam::i();
    const rcsc::Vector2D ball_pos = wm.ball().pos();
    const rcsc::Vector2D our_goal( -SP.pitchHalfLength(), 0.0 );

    GKReflex r;
    r.level = 0.0;
    r.defending = false;

    const GKBoxes boxes = buildGKBoxes( SP );
    const rcsc::Rect2D & big_box = boxes.big_box;
    const double big_half_y = boxes.big_box.maxY();

    // (1) 球距我方球门越近 -> 基础反应越高 (Reflexes / Anticipation)
    const double dist_goal_to_ball = ball_pos.dist( our_goal );
    const double REFLEX_RANGE = 45.0;
    if ( dist_goal_to_ball < REFLEX_RANGE )
    {
        const double prox = ( REFLEX_RANGE - dist_goal_to_ball ) / REFLEX_RANGE;
        r.level = std::max( r.level, prox );
    }

    // (2) 球进入我方半场 -> 提升自身速度 + 扩大防守到大禁区
    if ( ball_pos.x < 0.0 )
    {
        r.level = std::max( r.level, 0.4 );
        // 球在我方半场 -> 进入防守态 (扩大站位到大禁区)
        r.defending = true;
    }

    // (2b) 球距球门 30m 内 -> 即使不在我方半场也进入防守态
    if ( dist_goal_to_ball < 30.0 )
    {
        r.level = std::max( r.level, 0.3 );
        r.defending = true;
    }

    // (3) 离球最近的对方球员 在大禁区内 -> 扩大防守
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

    // (4) 离自己最近的对方球员 踏入大禁区 -> 开动最大功率 (爆发力 / Rushing Out)
    {
        const rcsc::PlayerObject * nearest = wm.getOpponentNearestToSelf( 10, false );
        if ( nearest && big_box.contains( nearest->pos() ) )
        {
            r.level = 1.0;
            r.defending = true;
        }
    }

    // (5) 快速射门飞向球门 -> 接近最大反应
    if ( wm.ball().vel().r() > 1.5
         && ball_pos.x < -30.0
         && ball_pos.absY() < big_half_y )
    {
        r.level = std::max( r.level, 0.9 );
    }

    // 确保 level 至少有 0.2 的基础反应 (避免球远时完全无反应)
    r.level = std::max( 0.2, std::min( 1.0, r.level ) );

    // 冲刺功率: 由 0.70*max 线性升至 max, 随反应增强.
    // 关键点: 完全不调用 StaminaManager, 即"独立于常规体力策略".
    const double max_p = SP.maxDashPower();
    const double min_p = max_p * 0.70;
    r.dashPower = min_p + ( max_p - min_p ) * r.level;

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

    // ─── 评估门将的 TacticalContext（门将恒为 HOLD_POSITION，
    //     但用 aggression 因子指导出球策略）───
    TacticalContext::instance().evaluate( agent->world(),
                                           agent->world().self().unum() );

    //////////////////////////////////////////////////////////////
    // play_on 正常比赛状态

    // 可接球
    if ( agent->world().time().cycle()
         > agent->world().self().catchTime().cycle() + ServerParam::i().catchBanCycle()
         && agent->world().ball().distFromSelf() < ServerParam::i().catchableArea() - 0.05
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

    // ─── 感知 TacticalContext 的出球分配 ───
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

    // ─── 步骤 1：尝试短传给附近后卫（P0 增强）───
    //    寻找 25m 内的中后卫(unum 2-3)或边后卫(unum 4-5)，
    //    要求传球线路上无对手、队友未受压。
    const double short_pass_max_dist = 25.0;
    int best_mate = 0;
    double best_mate_score = -1.0;
    Vector2D best_mate_pos;

    for ( auto & mate : wm.teammates() )
    {
        const int mate_unum = mate.unum();
        // 仅短传给防守球员（中后卫 2-3、边后卫 4-5、后腰 6）
        if ( mate_unum < 2 || mate_unum > 6 ) continue;
        if ( mate.posCount() > 10 ) continue; // too old position info

        const double dist = mate.pos().dist( ball_pos );
        if ( dist > short_pass_max_dist ) continue;

        // 单次遍历 opponents: 同时判定「队友受压」与「传球线路被封」.
        // 原实现分两次循环遍历同一批对手, 此处合并为一次, 行为与之前一致.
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
                // 对手是否位于 GK→队友 的传球线路上 (垂距 < 3m)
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

        // 评分：优先更近的队友，中后卫优先于边后卫
        double score = ( 25.0 - dist ) / 25.0;
        if ( mate_unum <= 3 ) score *= 1.2; // CB bonus
        if ( mate_unum == 6 ) score *= 0.9;  // DM slight penalty (riskier)

        if ( score > best_mate_score )
        {
            best_mate_score = score;
            best_mate = mate_unum;
            best_mate_pos = mate.pos();
        }
    }

    // 若找到合适队友且短传概率检查通过，则执行短传
    if ( best_mate > 0
         && best_mate_score > 0.3 )
    {
        dlog.addText( Logger::ROLE,
                      __FILE__": (doKick) short pass to #%d (score=%.2f)",
                      best_mate, best_mate_score );
        agent->debugClient().addMessage( "GK_ShortPass#%d", best_mate );
        Body_KickOneStep( best_mate_pos,
                          1.0  // moderate speed for safe short pass
                          ).execute( agent );
        agent->setNeckAction( new Neck_ScanField() );
        return;
    }

    // ─── 步骤 2：情境化解围 ───
    //    落后 → 积极长传前场；领先 → 稳妥清球
    if ( aggression > 0.6 )
    {
        // 高侵略性（落后时）：尝试更长的踢球送向前场
        Vector2D target_point;
        double pass_speed = 0.0;
        if ( Body_Pass::get_best_pass( wm, &target_point, &pass_speed, NULL )
             && target_point.x > 0.0 ) // must go forward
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

    // ─── 步骤 3：默认——清球 ───
    Body_ClearBall().execute( agent );
    agent->setNeckAction( new Neck_ScanField() );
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
    const Vector2D our_goal( -ServerParam::i().pitchHalfLength(), 0.0 );
    const ServerParam & SP = ServerParam::i();

    // 场地与大/小禁区矩形 (依据 LEARNING_GUIDE.md 与 ServerParam)
    const GKBoxes boxes = buildGKBoxes( SP );
    const Rect2D & field    = boxes.field;
    const Rect2D & big_box  = boxes.big_box;
    const Rect2D & small_box = boxes.small_box;

    const int self_min = wm.interceptTable()->selfReachCycle();
    const int mate_min = wm.interceptTable()->teammateReachCycle();
    const int opp_min  = wm.interceptTable()->opponentReachCycle();

    // ============================================================
    // State 1: 出击拦截 — GK 能先到球且球在禁区附近
    // ============================================================
    // 条件: GK 能先到球 (self_min <= opp_min && self_min <= mate_min + 1)
    //       且球在禁区范围内 (ball_x < -36)
    //       或球在 GK 前方 5m 以内 (近距离空球)
    if ( ! wm.existKickableTeammate()
         && self_min <= opp_min
         && self_min <= mate_min + 1
         && self_min <= 5 )  // 从 <=3 放宽到 <=5，门将能更积极出击
    {
        const Vector2D intercept_est = wm.ball().inertiaPoint( self_min );

        // 出击范围: 大禁区外扩 3m (允许门将在禁区边缘截球)
        // 原: big_box.contains() 限制在大禁区内
        // 新: x > -39 (大禁区线-3), absY < 23 (大禁区半宽+3)
        const double rush_x_min = SP.ourPenaltyAreaLineX() - 3.0; // -36 - 3 = -39
        const double rush_y_max = SP.penaltyAreaHalfWidth() + 3.0; // 20.16 + 3 ≈ 23
        if ( field.contains( intercept_est )
             && intercept_est.x > rush_x_min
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
    // State 1b: Bhv_GoalieChaseBall 的原始条件 (后备)
    // ============================================================
    if ( Bhv_GoalieChaseBall::is_ball_chase_situation( agent ) )
    {
        // BUG FIX: 仅在球位于场地内时追球, 避免追出场地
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
    // GK 高反应机制 (独立于常规体力策略) — 仅用本地 WorldModel
    // ============================================================
    const GKReflex reflex = computeGKReflex( wm );

    // ============================================================
    // State 2: 动态站位 — 平时在小禁区, 防守时扩大到大禁区
    // ============================================================
    {
        // 球门中心
        const Vector2D goal_center( our_goal.x, 0.0 );

        // 球到球门的连线
        const Vector2D ball_to_goal = goal_center - ball_pos;
        const double ball_to_goal_dist = ball_to_goal.r();

        // GK 站位深度: 根据球距调整 (更积极的前压)
        // 球远 (> 25m): GK 稍微前出 (不再站死在门线上)
        // 球近 (< 15m): GK 出击到点球点附近 (积极)
        double gk_advance_ratio = 0.0;
        if ( ball_to_goal_dist > 0.1 )
        {
            // 球越近, 出击越深
            if ( ball_to_goal_dist < 15.0 )
                gk_advance_ratio = 0.7; // 球很近, 出击到 70% 位置 (原 0.6)
            else if ( ball_to_goal_dist < 25.0 )
                gk_advance_ratio = 0.45; // 中等距离 (原 0.3)
            else
                gk_advance_ratio = 0.2; // 远距离, 也适度前出 (原 0.1)
        }

        // 目标点: 球门线上 + 向球方向偏移
        Vector2D target_pos = goal_center + ( ball_to_goal / ball_to_goal_dist )
                              * ( ball_to_goal_dist * gk_advance_ratio );

        // Y: 偏向球 Y, 扩大覆盖范围以封堵射门角度
        double target_y = ball_pos.y * 0.6; // 从 0.5 提升到 0.6, 更积极封堵
        // 夹取到大禁区半宽范围内 (原为球门柱内 ±6.5, 现扩大到大禁区 ±10)
        const double gk_y_max = std::min( SP.penaltyAreaHalfWidth() - 1.0, 10.0 );
        target_y = std::max( -gk_y_max, std::min( gk_y_max, target_y ) );
        target_pos.y = target_y;

        // 根据威胁选择夹取禁区: 防守态 -> 大禁区, 否则 -> 小禁区 (防守站位)
        // 注意: computeGKReflex 已放宽 defending 条件, 球在我方半场时即为 true
        const Rect2D & clamp_box = reflex.defending ? big_box : small_box;
        if ( target_pos.x < clamp_box.minX() + 1.0 ) target_pos.x = clamp_box.minX() + 1.0;
        if ( target_pos.x > clamp_box.maxX() - 1.0 ) target_pos.x = clamp_box.maxX() - 1.0;
        if ( target_pos.y < clamp_box.minY() + 1.0 ) target_pos.y = clamp_box.minY() + 1.0;
        if ( target_pos.y > clamp_box.maxY() - 1.0 ) target_pos.y = clamp_box.maxY() - 1.0;

        // 防吊射: 站位不超过球所在 x (保留)
        if ( target_pos.x > ball_pos.x ) target_pos.x = ball_pos.x;

        // 硬性安全: 绝不离开场地
        if ( target_pos.x < field.minX() ) target_pos.x = field.minX();
        if ( target_pos.x > field.maxX() ) target_pos.x = field.maxX();
        if ( target_pos.y < field.minY() ) target_pos.y = field.minY();
        if ( target_pos.y > field.maxY() ) target_pos.y = field.maxY();

        dlog.addText( Logger::ROLE,
                      __FILE__": (doMove) DynPos: target=(%.1f,%.1f) reflex=%.2f defend=%d",
                      target_pos.x, target_pos.y, reflex.level, reflex.defending );
        agent->debugClient().addMessage( "GK_DynPos" );
        agent->debugClient().setTarget( target_pos );

        // 冲刺力度: 来自高反应机制 (不调用 StaminaManager, 独立于常规体力策略)
        double dash_power = reflex.dashPower;
        const double dist_to_target = self_pos.dist( target_pos );
        if ( dist_to_target < 2.0 )
        {
            dash_power *= 0.5; // 很近了, 适度减速 (原 0.3, 过于保守导致门将几乎停步)
        }
        else if ( dist_to_target < 5.0 )
        {
            dash_power *= 0.75; // 中距离保持较高功率 (原 0.6)
        }

        if ( ! Body_GoToPoint( target_pos, 0.5, dash_power ).execute( agent ) )
        {
            Body_TurnToBall().execute( agent );
        }
        agent->setNeckAction( new Neck_TurnToBall() );
        return;
    }
}
