// -*-c++-*-

/*!
  \file self_pass_generator.cpp
  \brief self pass generator Source File
*/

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

/////////////////////////////////////////////////////////////////////

// File description (Chinese comments, for reading aid only, no code logic changed)
// 中文：文件说明（中文注释，仅用于帮助阅读，未改动任何代码逻辑）
// File: self_pass_generator.cpp
// 中文：文件名：self_pass_generator.cpp
// Subsystem: chain_action (action-chain decision system) -- candidate action generator
// 中文：所属子系统：chain_action（动作链决策系统）—— 候选动作生成器
// Function overview:
// 中文：功能概述：
// Implement SelfPassGenerator (self-pass / dribble-run candidate generator). When an attacking player cannot immediately
// 中文：实现 SelfPassGenerator（自传/带球跑动候选生成器）。进攻球员在无法立刻
// On pass/shoot, advance by kicking into space then chasing it
// 中文：传球或射门时，通过"把球踢向空当、再自己追上去"的方式实现带球推进
// (self pass / kick-and-run); this file enumerates and generates these candidate actions.
// 中文：（self pass / 踢球带跑），本文件负责枚举并生成这类候选动作
// (type CooperativeAction::Dribble: kick then run to the receive point).
// 中文：（类型为 CooperativeAction::Dribble，即"踢球后自己跑到接球点"的带球动作）。
// Key classes/data structures:
// 中文：关键类/数据结构：
// - SelfPassGenerator: singleton (instance()), generates all self-pass candidate actions.
// 中文：- SelfPassGenerator：单例（instance()），生成所有自传候选动作。
// Key design points:
// 中文：关键设计点：
// - data source: fully based on local WorldModel(wm), no omniscient singleton used;
// 中文：- 数据来源：完全基于本地 WorldModel(wm)，不使用任何全知单例；
// Opponent info from wm.opponentsFromSelf() (opponents seen from this agent's view).
// 中文：对手信息取自 wm.opponentsFromSelf()（本机视角看到的对手列表）。
// - enumeration strategy: split 360 degrees into 60 directions, simulate a dash trajectory for each direction,
// 中文：- 枚举策略：将 360 度均分为 60 份方向，对每个方向模拟一段 dash 轨迹，
// Find receive points 'reachable by self and opponent cannot reach earlier' as candidates
// 中文：找出"自己能踢到、且对手无法更早抢到"的接球点作为候选。
// - candidate ordering: ascending by distance to opponent goal (closer to opponent goal = higher priority).
// 中文：- 候选排序：按到对方球门距离的升序排列（越靠近对方球门越优先）。
// - cache: createSelfCache pre-simulates local dash trajectory for later reuse.
// 中文：- 缓存：createSelfCache 预先模拟本机 dash 轨迹，供后续判断复用。
// Depends on: dribble.h (Dribble co-action), field_analyzer.h (turn-cycle prediction),
// 中文：依赖：dribble.h（Dribble 协作动作）、field_analyzer.h（转向周期预测）、
// rcsc's kick_table / world_model / server_param, etc.
// 中文：rcsc 的 kick_table / world_model / server_param 等。

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "self_pass_generator.h"

#include "dribble.h"
#include "field_analyzer.h"

#include <rcsc/action/kick_table.h>
#include <rcsc/player/world_model.h>
#include <rcsc/common/server_param.h>
#include <rcsc/common/logger.h>
#include <rcsc/timer.h>

#include <limits>
#include <cmath>

#define DEBUG_PROFILE
// #define DEBUG_PRINT
// #define DEBUG_PRINT_SELF_CACHE
// #define DEBUG_PRINT_OPPONENT
// #define DEBUG_PRINT_OPPONENT_LEVEL2

// #define DEBUG_PRINT_SUCCESS_COURSE
// #define DEBUG_PRINT_FAILED_COURSE

using namespace rcsc;


namespace {

inline
void
debug_paint_failed( const int count,
                    const Vector2D & receive_point )
{
    dlog.addRect( Logger::DRIBBLE,
                  receive_point.x - 0.1, receive_point.y - 0.1,
                  0.2, 0.2,
                  "#ff0000" );
    char num[8];
    snprintf( num, 8, "%d", count );
    dlog.addMessage( Logger::DRIBBLE,
                     receive_point, num );
}

}

/*-------------------------------------------------------------------*/
/*!
  \brief 构造函数（中文注释）
  为候选动作容器预留容量，并调用 clear() 完成初始化。
 */
SelfPassGenerator::SelfPassGenerator()
{
    M_courses.reserve( 128 );

    clear();
}

/*-------------------------------------------------------------------*/
/*!
  \brief 获取单例（中文注释）
  返回进程内唯一的 SelfPassGenerator 实例（函数内静态变量）。
 */
SelfPassGenerator &
SelfPassGenerator::instance()
{
    static SelfPassGenerator s_instance;
    return s_instance;
}

/*-------------------------------------------------------------------*/
/*!
  \brief 清空（中文注释）
  重置已生成的候选总数与各候选动作列表，供每次重新生成前调用。
 */
void
SelfPassGenerator::clear()
{
    M_total_count = 0;
    M_courses.clear();
}

/*-------------------------------------------------------------------*/
/*!
  \brief 生成自传候选动作（中文注释）
  功能：根据当前本地 WorldModel(wm) 生成所有可行的自传（带球跑动）候选动作。
  参数：wm —— 本地世界模型（数据来源，去中心化架构，不使用全知单例）。
  关键步骤：
    1) 同一周期内已生成过则直接返回（避免重复计算）；
    2) 仅当比赛进行中（PlayOn）或点球模式、且本机可踢球且未冻结时才继续；
    3) 调用 createCourses() 枚举各方向的接球点候选；
    4) 按到对方球门距离升序排序。
 */
void
SelfPassGenerator::generate( const WorldModel & wm )
{
    if ( M_update_time == wm.time() )
    {
        return;
    }
    M_update_time = wm.time();

    clear();

    if ( wm.gameMode().type() != GameMode::PlayOn
         && ! wm.gameMode().isPenaltyKickMode() )
    {
        return;
    }

    if ( ! wm.self().isKickable()
         || wm.self().isFrozen() )
    {
        return;
    }

#ifdef DEBUG_PROFILE
    Timer timer;
#endif

    createCourses( wm );

    std::sort( M_courses.begin(), M_courses.end(),
               CooperativeAction::DistCompare( ServerParam::i().theirTeamGoalPos() ) );

#ifdef DEBUG_PROFILE
    dlog.addText( Logger::DRIBBLE,
                  __FILE__": (generate) PROFILE size=%d/%d elapsed %.3f [ms]",
                  (int)M_courses.size(),
                  M_total_count,
                  timer.elapsedReal() );
#endif
}

/*-------------------------------------------------------------------*/
/*!
  \brief 枚举并生成各方向的自传候选（中文注释）
  功能：将 360 度均匀分成 60 份（ANGLE_DIVS），对每个方向模拟一段 dash
        轨迹，找出"本机能踢到、对手无法更早抢到"的接球点，生成 Dribble 候选。
  参数：wm —— 本地世界模型。
  关键步骤：
    - 依据本机所在 x 区决定最大 dash 步数 max_dash；
    - 对每个角度：先判断是否能在 1 步内转身，再模拟 dash 轨迹（createSelfCache）；
    - 用 canKick 判断能否 1 步踢到接球点，用 checkOpponent 判断对手是否会抢先；
    - 计算出所需首球速 first_speed，构造 Dribble 候选并加入 M_courses。
 */
void
SelfPassGenerator::createCourses( const WorldModel & wm )
{
    static const int ANGLE_DIVS = 60;
    static const double ANGLE_STEP = 360.0 / ANGLE_DIVS;

    static std::vector< Vector2D > self_cache( 24 );

    const ServerParam & SP = ServerParam::i();

    const Vector2D ball_pos = wm.ball().pos();
    const AngleDeg body_angle = wm.self().body();

    const int min_dash = 5;
    const int max_dash = ( ball_pos.x < -20.0 ? 6
                           : ball_pos.x < 0.0 ? 7
                           : ball_pos.x < 10.0 ? 13
                           : ball_pos.x < 20.0 ? 15
                           : 20 );

    const PlayerType & ptype = wm.self().playerType();

    const double max_effective_turn
        = ptype.effectiveTurn( SP.maxMoment(),
                               wm.self().vel().r() * ptype.playerDecay() );

    const Vector2D our_goal = ServerParam::i().ourTeamGoalPos();
    const double goal_dist_thr2 = std::pow( 18.0, 2 );
    // Magic Number (magic number: squared-distance threshold < 18 from own goal)
    // 中文：Magic Number（魔法数：距离本方球门小于 18 的距离平方阈值）

    for ( int a = 0; a < ANGLE_DIVS; ++a )
    {
        const double add_angle = ANGLE_STEP * a;

        int n_turn = 0;
        if ( a != 0 )
        {
            if ( AngleDeg( add_angle ).abs() > max_effective_turn )
            {
                // cannot turn within 1 step (exceeds max effective turn angle)
                // 中文：1 步内无法转身（超过最大有效转身角）
#ifdef DEBUG_PRINT_FAILED_COURSE
                dlog.addText( Logger::DRIBBLE,
                              "?: xxx SelfPass rel_angle=%.1f > maxTurn=%.1f cannot turn by 1 step.",
                              add_angle, max_effective_turn );
#endif
                continue;
            }

            n_turn = 1;
        }

        const AngleDeg dash_angle = body_angle + add_angle;

        if ( ball_pos.x < SP.theirPenaltyAreaLineX() + 5.0
             && dash_angle.abs() > 85.0 )
             // Magic Number (magic number: max offset angle when approaching opponent penalty area)
             // 中文：Magic Number（魔法数：限制靠近对方禁区时的最大偏移角）
        {
#ifdef DEBUG_PRINT_FAILED_COURSE
            dlog.addText( Logger::DRIBBLE,
                          "?: xxx SelfPass angle=%.1f over angle.",
                          dash_angle.degree() );
#endif
            continue;
        }

        createSelfCache( wm, dash_angle,
                         n_turn, max_dash,
                         self_cache );

        int n_dash = self_cache.size() - n_turn;

        if ( n_dash < min_dash )
        {
#ifdef DEBUG_PRINT_FAILED_COURSE
            dlog.addText( Logger::DRIBBLE,
                          "?: xxx SelfPass angle=%.1f turn=%d dash=%d too short dash step.",
                          dash_angle.degree(),
                          n_turn, n_dash );
#endif
            continue;
        }

#if (defined DEBUG_PRINT_SUCCESS_COURSE) || (defined DEBUG_PRINT_SUCCESS_COURSE)
        dlog.addText( Logger::DRIBBLE,
                      "===== SelfPass angle=%.1f turn=%d dash=%d =====",
                      dash_angle.degree(),
                      n_turn,
                      n_dash );
#endif

        int count = 0;
        int dash_dec = 2;
        for ( ; n_dash >= min_dash; n_dash -= dash_dec )
        {
            ++M_total_count;

            if ( n_dash <= 10 )
            {
                dash_dec = 1;
            }

            const Vector2D receive_pos = self_cache[n_turn + n_dash - 1];

            if ( receive_pos.dist2( our_goal ) < goal_dist_thr2 )
            {
#ifdef DEBUG_PRINT_FAILED_COURSE
                dlog.addText( Logger::DRIBBLE,
                              "%d: xxx SelfPass step=%d(t:%d,d:%d) pos=(%.1f %.1f) near our goal",
                              M_total_count,
                              1 + n_turn, n_turn, n_dash,
                              receive_pos.x, receive_pos.y );
#endif
                continue;
            }

            if ( ! canKick( wm, n_turn, n_dash, receive_pos ) )
            {
                continue;
            }

            if ( ! checkOpponent( wm, n_turn, n_dash, ball_pos, receive_pos ) )
            {
                continue;
            }

            // double first_speed = calc_first_term_geom_series( ball_pos.dist( receive_pos ),
            //                                                   ServerParam::i().ballDecay(),
            //                                                   1 + n_turn + n_dash );
            double first_speed = SP.firstBallSpeed( ball_pos.dist( receive_pos ),
                                                    1 + n_turn + n_dash );

            CooperativeAction::Ptr ptr( new Dribble( wm.self().unum(),
                                                     receive_pos,
                                                     first_speed,
                                                     1, // 1 kick
                                                     n_turn,
                                                     n_dash,
                                                     "SelfPass" ) );
            ptr->setIndex( M_total_count );
            M_courses.push_back( ptr );

#ifdef DEBUG_PRINT_SUCCESS_COURSE
            dlog.addText( Logger::DRIBBLE,
                          "%d: ok SelfPass step=%d(t:%d,d:%d) pos=(%.1f %.1f) speed=%.3f",
                          M_total_count,
                          1 + n_turn + n_dash, n_turn, n_dash,
                          receive_pos.x, receive_pos.y,
                          first_speed );
            char num[8];
            snprintf( num, 8, "%d", M_total_count );
            dlog.addMessage( Logger::DRIBBLE,
                             receive_pos, num );
            dlog.addRect( Logger::DRIBBLE,
                          receive_pos.x - 0.1, receive_pos.y - 0.1,
                          0.2, 0.2,
                          "#00ff00" );
#endif

            ++count;
            if ( count >= 10 )
            {
                break;
            }
        }
    }

}

/*-------------------------------------------------------------------*/
/*!
  \brief 模拟本机沿某方向的 dash 轨迹（中文注释）
  功能：从当前位置出发，模拟"1 次等待 + n_turn 次转身 + n_dash 次冲刺"后
        本机每周期到达的位置，写入 self_cache 供 createCourses 复用。
  参数：wm —— 本地世界模型；dash_angle —— 冲刺方向；
        n_turn/n_dash —— 转身/冲刺步数；self_cache —— 输出本机轨迹。
  关键细节：
    - 使用本地 stamina 模型模拟体力消耗，体力不足时提前停止冲刺；
    - 越过底线或边线时停止模拟（避免算出界外位置）。
 */
void
SelfPassGenerator::createSelfCache( const WorldModel & wm,
                                    const AngleDeg & dash_angle,
                                    const int n_turn,
                                    const int n_dash,
                                    std::vector< Vector2D > & self_cache )
{
    self_cache.clear();

    const PlayerType & ptype = wm.self().playerType();

    const double dash_power = ServerParam::i().maxDashPower();
    const double stamina_thr = ( wm.self().staminaModel().capacityIsEmpty()
                                 ? -ptype.extraStamina()
                                 // minus value to set available stamina
                                 // 中文：用负值设置可用体力
                                 : ServerParam::i().recoverDecThrValue() + 350.0 );

    StaminaModel stamina_model = wm.self().staminaModel();

    Vector2D my_pos = wm.self().pos();
    Vector2D my_vel = wm.self().vel();

    //
    // kick once (wait 1 cycle for ball to leave feet)
    // 中文：1 次踢球（先等待 1 周期让球离开脚下）
    //
    my_pos += my_vel;
    my_vel *= ptype.playerDecay();
    stamina_model.simulateWait( ptype );

    //
    // Turn phase
    // 中文：转身阶段
    //
    for ( int i = 0; i < n_turn; ++i )
    {
        my_pos += my_vel;
        my_vel *= ptype.playerDecay();
        stamina_model.simulateWait( ptype );

        self_cache.push_back( my_pos );
    }

    //
    // Simulate dash phase
    // 中文：模拟冲刺阶段
    //
    for ( int i = 0; i < n_dash; ++i )
    {
        if ( stamina_model.stamina() < stamina_thr )
        {
#ifdef DEBUG_PRINT_SELF_CACHE
            dlog.addText( Logger::DRIBBLE,
                          "?: SelfPass (createSelfCache) turn=%d dash=%d. stamina=%.1f < threshold",
                          n_turn, n_dash, stamina_model.stamina() );
#endif
            break;
        }

        double available_stamina =  std::max( 0.0, stamina_model.stamina() - stamina_thr );
        double actual_dash_power = std::min( dash_power, available_stamina );
        double accel_mag = actual_dash_power * ptype.dashPowerRate() * stamina_model.effort();
        Vector2D dash_accel = Vector2D::polar2vector( accel_mag, dash_angle );

        // TODO: check playerSpeedMax if needed and update actual_dash_power accordingly
        // 中文：TODO: 必要时检查 playerSpeedMax 并据此更新 actual_dash_power
        // if ( ptype.normalizeAccel( my_vel, &dash_accel ) ) actual_dash_power = ...

        my_vel += dash_accel;
        my_pos += my_vel;

// #ifdef DEBUG_PRINT_SELF_CACHE
//         dlog.addText( Logger::DRIBBLE,
//                       "___ dash=%d accel=(%.2f %.2f)r=%.2f th=%.1f pos=(%.2f %.2f) vel=(%.2f %.2f)",
//                       i + 1,
//                       dash_accel.x, dash_accel.y, dash_accel.r(), dash_accel.th().degree(),
//                       my_pos.x, my_pos.y,
//                       my_vel.x, my_vel.y );
// #endif

        if ( my_pos.x > ServerParam::i().pitchHalfLength() - 2.5 )
        {
#ifdef DEBUG_PRINT_SELF_CACHE
            dlog.addText( Logger::DRIBBLE,
                          "?: SelfPass (createSelfCache) turn=%d dash=%d. my_x=%.2f. over goal line",
                          n_turn, n_dash, my_pos.x );
#endif
            break;
        }

        if ( my_pos.absY() > ServerParam::i().pitchHalfWidth() - 3.0
             && ( ( my_pos.y > 0.0 && dash_angle.degree() > 0.0 )
                  || ( my_pos.y < 0.0 && dash_angle.degree() < 0.0 ) )
             )
        {
#ifdef DEBUG_PRINT_SELF_CACHE
            dlog.addText( Logger::DRIBBLE,
                          "?: SelfPass (createSelfCache) turn=%d dash=%d."
                          " my_pos=(%.2f %.2f). dash_angle=%.1f",
                          n_turn, n_dash,
                          my_pos.x, my_pos.y,
                          dash_angle.degree() );
            dlog.addText( Logger::DRIBBLE,
                          "__ dash_accel=(%.2f %.2f)r=%.2f  vel=(%.2f %.2f)r=%.2f th=%.1f",
                          dash_accel.x, dash_accel.y, accel_mag,
                          my_vel.x, my_vel.y, my_vel.r(), my_vel.th().degree() );

#endif

            break;
        }

        my_vel *= ptype.playerDecay();
        stamina_model.simulateDash( ptype, actual_dash_power );

        self_cache.push_back( my_pos );
    }
}

/*-------------------------------------------------------------------*/
/*!
  \brief 判断本机能否在 n_turn+n_dash 步后踢到接球点（中文注释）
  功能：校验给定接球点是否为一个可执行的自传目标。
  参数：wm —— 本地世界模型；n_turn/n_dash —— 转身/冲刺步数；
        receive_pos —— 目标接球点。
  校验内容：
    1) 踢球可能性：所需首球速是否在 1 步踢球可达的最大速度范围内；
    2) 碰撞检查：本机下一步位置与球下一步位置是否过近（会撞在一起）；
    3) 对手可踢区检查：球到达时，各对手（来自 wm.opponentsFromSelf()）
       是否已在可踢范围内。
  返回：全部通过则返回 true。
 */
bool
SelfPassGenerator::canKick( const WorldModel & wm,
                            const int n_turn,
                            const int n_dash,
                            const Vector2D & receive_pos )
{
    const ServerParam & SP = ServerParam::i();

    const Vector2D ball_pos = wm.ball().pos();
    const Vector2D ball_vel = wm.ball().vel();
    const AngleDeg target_angle = ( receive_pos - ball_pos ).th();

    //
    // Check kickability
    // 中文：检查可踢性
    //
    double first_speed = calc_first_term_geom_series( ball_pos.dist( receive_pos ),
                                                      SP.ballDecay(),
                                                      1 + n_turn + n_dash );
    Vector2D max_vel = KickTable::calc_max_velocity( target_angle,
                                                     wm.self().kickRate(),
                                                     ball_vel );
    if ( max_vel.r2() < std::pow( first_speed, 2 ) )
    {
#ifdef DEBUG_PRINT_FAILED_COURSE
        dlog.addText( Logger::DRIBBLE,
                      "%d: xxx SelfPass step=%d(t:%d,d=%d) cannot kick by 1 step."
                      " first_speed=%.2f > max_speed=%.2f",
                      M_total_count,
                      1 + n_turn + n_dash, n_turn, n_dash,
                      first_speed,
                      max_vel.r() );
        debug_paint_failed( M_total_count, receive_pos );
#endif
        return false;
    }

    //
    // Check collision
    // 中文：检查碰撞
    //
    const Vector2D my_next = wm.self().pos() + wm.self().vel();
    const Vector2D ball_next
        = ball_pos
        + ( receive_pos - ball_pos ).setLengthVector( first_speed );

    if ( my_next.dist2( ball_next ) < std::pow( wm.self().playerType().playerSize()
                                                + SP.ballSize()
                                                + 0.1,
                                                2 ) )
    {
#ifdef DEBUG_PRINT_FAILED_COURSE
        dlog.addText( Logger::DRIBBLE,
                      "%d: xxx SelfPass step=%d(t:%d,d=%d) maybe collision. next_dist=%.3f first_speed=%.2f",
                      M_total_count,
                      1 + n_turn + n_dash, n_turn, n_dash,
                      my_next.dist( ball_next ),
                      first_speed );
        debug_paint_failed( M_total_count, receive_pos );
#endif
        return false;
    }

    //
    // Check opponent kickable area
    // 中文：检查对手可踢区域
    //

    const PlayerPtrCont::const_iterator o_end = wm.opponentsFromSelf().end();
    for ( PlayerPtrCont::const_iterator o = wm.opponentsFromSelf().begin();
          o != o_end;
          ++o )
    {
        const PlayerType * ptype = (*o)->playerTypePtr();
        Vector2D o_next = (*o)->pos() + (*o)->vel();

        const double control_area = ( ( (*o)->goalie()
                                        && ball_next.x > SP.theirPenaltyAreaLineX()
                                        && ball_next.absY() < SP.penaltyAreaHalfWidth() )
                                      ? SP.catchableArea()
                                      : ptype->kickableArea() );

        if ( ball_next.dist2( o_next ) < std::pow( control_area + 0.1, 2 ) )
        {
#ifdef DEBUG_PRINT_FAILED_COURSE
            dlog.addText( Logger::DRIBBLE,
                          "%d: xxx SelfPass (canKick) opponent may be kickable(1) dist=%.3f < control=%.3f + 0.1",
                          M_total_count, ball_next.dist( o_next ), control_area );
            debug_paint_failed( M_total_count, receive_pos );
#endif
            return false;
        }

        if ( (*o)->bodyCount() <= 1 )
        {
            o_next += Vector2D::from_polar( SP.maxDashPower() * ptype->dashPowerRate() * ptype->effortMax(),
                                            (*o)->body() );
        }
        else
        {
            o_next += (*o)->vel().setLengthVector( SP.maxDashPower()
                                                   * ptype->dashPowerRate()
                                                   * ptype->effortMax() );
        }

        if ( ball_next.dist2( o_next ) < std::pow( control_area, 2 ) )
        {
#ifdef DEBUG_PRINT_FAILED_COURSE
            dlog.addText( Logger::DRIBBLE,
                          "%d xxx SelfPass (canKick) opponent may be kickable(2) dist=%.3f < control=%.3f",
                          M_total_count, ball_next.dist( o_next ), control_area );
            debug_paint_failed( M_total_count, receive_pos );
#endif
            return false;
        }

    }

    return true;
}

/*-------------------------------------------------------------------*/
/*!
  \brief 判断对手是否会在本机之前抢到接球点（中文注释）
  功能：对每个对手（来自 wm.opponentsFromSelf()）估算其到达接球点所需的步数，
        若任意对手能在"本机到达步数"之前或同时到达，则该自传不可行。
  参数：wm —— 本地世界模型；n_turn/n_dash —— 本机转身/冲刺步数；
        ball_pos —— 当前球位置；receive_pos —— 目标接球点。
  关键步骤：
    - 利用对手惯性点（inertiaPoint）与可踢区估计其到达步数；
    - 根据对手是否抢断中、是否朝球前方等因素给予步进奖励/惩罚（bonus_step）；
    - 若某对手 reach_step - bonus <= 本机步数，则该候选被否决。
  返回：所有对手都不会抢先则返回 true。
 */
bool
SelfPassGenerator::checkOpponent( const WorldModel & wm,
                                  const int n_turn,
                                  const int n_dash,
                                  const Vector2D & ball_pos,
                                  const Vector2D & receive_pos )
{
    const ServerParam & SP = ServerParam::i();

    const int self_step = 1 + n_turn + n_dash;

    const AngleDeg target_angle = ( receive_pos - ball_pos ).th();

    const bool in_penalty_area = ( receive_pos.x > SP.theirPenaltyAreaLineX()
                                   && receive_pos.absY() < SP.penaltyAreaHalfWidth() );


#ifdef DEBUG_PRINT_OPPONENT
    dlog.addText( Logger::DRIBBLE,
                  "%d: (checkOpponent) selfStep=%d(t:%d,d:%d) recvPos(%.2f %.2f)",
                  M_total_count,
                  self_step, n_turn, n_dash,
                  receive_pos.x, receive_pos.y );
#endif

    int min_step = 1000;

    const PlayerPtrCont::const_iterator o_end = wm.opponentsFromSelf().end();
    for ( PlayerPtrCont::const_iterator o = wm.opponentsFromSelf().begin();
          o != o_end;
          ++o )
    {
        const Vector2D & opos = ( (*o)->seenPosCount() <= (*o)->posCount()
                                  ? (*o)->seenPos()
                                  : (*o)->pos() );
        const Vector2D ball_to_opp_rel = ( opos - ball_pos ).rotatedVector( -target_angle );

        if ( ball_to_opp_rel.x < -4.0 )
        {
#ifdef DEBUG_PRINT_OPPONENT_LEVEL2
            dlog.addText( Logger::DRIBBLE,
                          "__ opponent[%d](%.2f %.2f) relx=%.2f",
                          (*o)->unum(),
                          (*o)->pos().x, (*o)->pos().y,
                          ball_to_opp_rel.x );
#endif
            continue;
        }

        const Vector2D & ovel = ( (*o)->seenVelCount() <= (*o)->velCount()
                                  ? (*o)->seenVel()
                                  : (*o)->vel() );

        const PlayerType * ptype = (*o)->playerTypePtr();

        const bool goalie = ( (*o)->goalie() && in_penalty_area );
        const double control_area ( goalie
                                    ? SP.catchableArea()
                                    : ptype->kickableArea() );

        Vector2D opp_pos = ptype->inertiaPoint( opos, ovel, self_step );
        double target_dist = opp_pos.dist( receive_pos );

        if ( target_dist
             > ptype->realSpeedMax() * ( self_step + (*o)->posCount() ) + control_area )
        {
#ifdef DEBUG_PRINT_OPPONENT_LEVEL2
            dlog.addText( Logger::DRIBBLE,
                          "__ opponent[%d](%.2f %.2f) too far. ignore. dist=%.1f",
                          (*o)->unum(),
                          (*o)->pos().x, (*o)->pos().y,
                          target_dist );
#endif
            continue;
        }


        if ( target_dist - control_area < 0.001 )
        {
#ifdef DEBUG_PRINT_FAILED_COURSE
            dlog.addText( Logger::DRIBBLE,
                          "%d: xxx SelfPass (checkOpponent) step=%d(t:%d,d=%d) pos=(%.1f %.1f)"
                          " opponent %d(%.1f %.1f) is already at receive point",
                          M_total_count,
                          self_step, n_turn, n_dash,
                          receive_pos.x, receive_pos.y,
                          (*o)->unum(),
                          (*o)->pos().x, (*o)->pos().y );
            debug_paint_failed( M_total_count, receive_pos );
#endif
            return false;
        }

        double dash_dist = target_dist;
        dash_dist -= control_area;
        dash_dist -= 0.2;
        dash_dist -= (*o)->distFromSelf() * 0.01;

        int opp_n_dash = ptype->cyclesToReachDistance( dash_dist );

        int opp_n_turn = ( (*o)->bodyCount() > 1
                           ? 0
                           : FieldAnalyzer::predict_player_turn_cycle( ptype,
                                                                       (*o)->body(),
                                                                       ovel.r(),
                                                                       target_dist,
                                                                       ( receive_pos - opp_pos ).th(),
                                                                       control_area,
                                                                       false ) );

        int opp_n_step = ( opp_n_turn == 0
                           ? opp_n_turn + opp_n_dash
                           : opp_n_turn + opp_n_dash + 1 );
        int bonus_step = 0;

        if ( receive_pos.x < 27.0 )
        {
            bonus_step += 1;
        }

        if ( (*o)->isTackling() )
        {
            bonus_step = -5;
        }

        if ( ball_to_opp_rel.x > 0.8 )
        {
            bonus_step += 1;
            bonus_step += bound( 0, (*o)->posCount() - 1, 8 );
#ifdef DEBUG_PRINT_OPPONENT_LEVEL2
            dlog.addText( Logger::DRIBBLE,
                          "__ opponent[%d](%.2f %.2f) forward bonus = %d",
                          (*o)->unum(),
                          (*o)->pos().x, (*o)->pos().y,
                          bonus_step );
#endif
        }
        else
        {
            int penalty_step = ( ( receive_pos.x > wm.offsideLineX()
                                   || receive_pos.x > 35.0 )
                                 ? 1
                                 : 0 );
            bonus_step =  bound( 0, (*o)->posCount() - penalty_step, 3 );
#ifdef DEBUG_PRINT_OPPONENT_LEVEL2
            dlog.addText( Logger::DRIBBLE,
                          "__ opponent[%d](%.2f %.2f) backward bonus = %d",
                          (*o)->unum(),
                          (*o)->pos().x, (*o)->pos().y,
                          bonus_step );
#endif
        }



        // if ( goalie )
        // {
        //     opp_n_step -= 1;
        // }

#ifdef DEBUG_PRINT_OPPONENT
        dlog.addText( Logger::DRIBBLE,
                      "__ opponent[%d](%.2f %.2f) oppStep=%d(t:%d,d:%d) selfStep=%d rel.x=%.2f",
                      (*o)->unum(),
                      (*o)->pos().x, (*o)->pos().y,
                      opp_n_step, opp_n_turn, opp_n_dash,
                      self_step,
                      ball_to_opp_rel.x );
#endif

        if ( opp_n_step - bonus_step <= self_step )
        {
#ifdef DEBUG_PRINT_FAILED_COURSE
            dlog.addText( Logger::DRIBBLE,
                          "%d: xxx SelfPass step=%d(t:%d,d:%d) pos=(%.1f %.1f)"
                          " opponent %d(%.1f %.1f) can reach."
                          " oppStep=%d(turn=%d,bonus=%d)",
                          M_total_count,
                          1 + n_turn + n_dash, n_turn, n_dash,
                          receive_pos.x, receive_pos.y,
                          (*o)->unum(),
                          (*o)->pos().x, (*o)->pos().y,
                          opp_n_step, opp_n_turn, bonus_step );
            debug_paint_failed( M_total_count, receive_pos );
#endif
            return false;
        }

        if ( min_step > opp_n_step )
        {
            min_step = opp_n_step;
        }
    }

#ifdef DEBUG_PRINT_OPPONENT
    dlog.addText( Logger::DRIBBLE,
                  "%d: (checkOpponent) selfStep=%d(t:%d,d:%d) oppStep=%d",
                  M_total_count,
                  self_step, n_turn, n_dash,
                  min_step );
#endif

    return true;
}
