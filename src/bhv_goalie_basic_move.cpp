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
 * 文件：bhv_goalie_basic_move.cpp
 * 作用：实现 Bhv_GoalieBasicMove 门将基础移动行为：依序尝试“抢断 → 准备传中
 *       → 到点停止 → 危险状态处理 → 校正 X → 校正身体朝向 → 走向目标点 →
 *       最终校正朝向”，均不满足时仅转身看球。
 * 所属子系统：行为层（门将专用行为 bhv_goalie*）。
 * 关键函数：execute() 主入口；getTargetPoint() 计算站位目标（含危险角、
 *           贴门线、按预测球线求 y）；getBasicDashPower() 选择冲刺功率；
 *           doPrepareDeepCross()/doStopAtMovePoint()/doMoveForDangerousState()
 *           /doCorrectX()/doCorrectBodyDir()/doGoToMovePoint()/doGoToPointLookBall()
 *           各负责一种移动修正。
 * 关键设计点：纯本地 wm/拦截表决策；以“占位防守 + 持续看球”为核心，按危险
 *            程度逐层升级移动策略。
 */

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "bhv_goalie_basic_move.h"

#include "bhv_basic_tackle.h"
#include "neck_goalie_turn_neck.h"

#include <rcsc/action/basic_actions.h>
#include <rcsc/action/body_go_to_point.h>
#include <rcsc/action/body_stop_dash.h>
#include <rcsc/action/bhv_go_to_point_look_ball.h>

#include <rcsc/player/player_agent.h>
#include <rcsc/player/intercept_table.h>
#include <rcsc/player/debug_client.h>

#include <rcsc/common/logger.h>
#include <rcsc/common/server_param.h>
#include <rcsc/geom/line_2d.h>
#include <rcsc/soccer_math.h>

using namespace rcsc;

/*-------------------------------------------------------------------*/
/*!
  \brief 门将基础移动主入口：依危险程度逐层选择移动修正动作。
  依次尝试：抢断 → 准备传中 → 到点停止 → 危险状态封堵 → 校正 X →
  校正身体朝向 → 走向目标点 → 最终校正朝向；均不满足时仅转身看球。
 */
bool
Bhv_GoalieBasicMove::execute( PlayerAgent * agent )
{
    const Vector2D move_point = getTargetPoint( agent );

    dlog.addText( Logger::TEAM,
                  __FILE__": Bhv_GoalieBasicMove. move_point(%.2f %.2f)",
                  move_point.x, move_point.y );

    //////////////////////////////////////////////////////////////////
    // Tackle
    // 中文：抢断
    if ( Bhv_BasicTackle( 0.8, 90.0 ).execute( agent ) )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": tackle" );
        return true;
    }

    /////////////////////////////////////////////////////////////
    //----------------------------------------------------------
    if ( doPrepareDeepCross( agent, move_point ) )
    {
        // Face opponent half; await opponent's final cross.
        // 中文：面向对方半场，等待对方最后一脚传中
        return true;
    }
    //----------------------------------------------------------
    // Check distance to moving target point
    // 中文：检查到移动目标点的距离
    // if already in position, try to stop dashing
    // 中文：若已到位，尝试停冲
    if ( doStopAtMovePoint( agent, move_point ) )
    {
        // Execute stop-dash action
        // 中文：执行停冲动作
        return true;
    }
    //----------------------------------------------------------
    // Check if ball is in extremely dangerous state
    // 中文：检查球是否处于极危险状态
    if ( doMoveForDangerousState( agent, move_point ) )
    {
        // Execute emergency action
        // 中文：执行紧急动作
        return true;
    }
    //----------------------------------------------------------
    // Check and correct X-direction deviation
    // 中文：检查并校正 X 方向偏差
    if ( doCorrectX( agent, move_point ) )
    {
        // Execute X-position correction action
        // 中文：执行 X 位置修正动作
        return true;
    }

    //----------------------------------------------------------
    if ( doCorrectBodyDir( agent, move_point, true ) )
    // consider opponent
    // 中文：考虑对方
    {
        // Execute turn
        // 中文：执行转身
        return true;
    }

    //----------------------------------------------------------
    if ( doGoToMovePoint( agent, move_point ) )
    {
        // if body facing good, mainly correct Y: dash only
        // 中文：若身体朝向良好则主要修正 Y：仅冲刺
        // if body facing poor, do normal move-toward action
        // 中文：若身体朝向不佳，则执行普通走向动作
        return true;
    }

    //----------------------------------------------------------
    // Adjust body angle to desired angle
    // 中文：将身体角度调整到期望角度
    if ( doCorrectBodyDir( agent, move_point, false ) )
    // Does not consider the opponent
    // 中文：不考虑对方
    {
        return true;
    }

    dlog.addText( Logger::TEAM,
                  __FILE__": only look ball" );
    agent->debugClient().addMessage( "OnlyTurnNeck" );

    agent->doTurn( 0.0 );
    agent->setNeckAction( new Neck_GoalieTurnNeck() );

    return true;
}

/*-------------------------------------------------------------------*/
/*!
  \brief 计算门将站位目标点。
  考虑危险角（贴门柱）、球接近门线（贴门线站位）、以及按预测球线
  在基准 X 处求 y 三种情况，返回最终站位坐标。
 */
Vector2D
Bhv_GoalieBasicMove::getTargetPoint( PlayerAgent * agent )
{
    const double base_move_x = -48.0;
    // v5.1: was -49.8, move 1.8m forward for better angle coverage
    // 中文：v5.1：原为 -49.8，向前移动 1.8m 以获得更好的角度覆盖
    const double danger_move_x = -51.5;
    const WorldModel & wm = agent->world();

    int ball_reach_step = 0;
    if ( ! wm.existKickableTeammate()
         && ! wm.existKickableOpponent() )
    {
        ball_reach_step
            = std::min( wm.interceptTable()->teammateReachCycle(),
                        wm.interceptTable()->opponentReachCycle() );
    }
    const Vector2D base_pos = wm.ball().inertiaPoint( ball_reach_step );


    //---------------------------------------------------------//
    // angle very dangerous
    // 中文：角度非常危险
    if ( base_pos.y > ServerParam::i().goalHalfWidth() + 3.0 )
    {
        Vector2D right_pole( - ServerParam::i().pitchHalfLength(),
                             ServerParam::i().goalHalfWidth() );
        AngleDeg angle_to_pole = ( right_pole - base_pos ).th();

        if ( -140.0 < angle_to_pole.degree()
             && angle_to_pole.degree() < -90.0 )
        {
            agent->debugClient().addMessage( "RPole" );
            return Vector2D( danger_move_x, ServerParam::i().goalHalfWidth() + 0.001 );
        }
    }
    else if ( base_pos.y < -ServerParam::i().goalHalfWidth() - 3.0 )
    {
        Vector2D left_pole( - ServerParam::i().pitchHalfLength(),
                            - ServerParam::i().goalHalfWidth() );
        AngleDeg angle_to_pole = ( left_pole - base_pos ).th();

        if ( 90.0 < angle_to_pole.degree()
             && angle_to_pole.degree() < 140.0 )
        {
            agent->debugClient().addMessage( "LPole" );
            return Vector2D( danger_move_x, - ServerParam::i().goalHalfWidth() - 0.001 );
        }
    }

    //---------------------------------------------------------//
    // Ball near goal line
    // 中文：球接近门线
    if ( base_pos.x < -ServerParam::i().pitchHalfLength() + 8.0
         && base_pos.absY() > ServerParam::i().goalHalfWidth() + 2.0 )
    {
        Vector2D target_point( base_move_x, ServerParam::i().goalHalfWidth() - 0.1 );
        if ( base_pos.y < 0.0 )
        {
            target_point.y *= -1.0;
        }

        dlog.addText( Logger::TEAM,
                      __FILE__": getTarget. target is goal pole" );
        agent->debugClient().addMessage( "Pos(1)" );

        return target_point;
    }

//---------------------------------------------------------//
    {
        const double x_back = 7.0;
        // Needs tuning!!
        // 中文：需调参！！
        int ball_pred_cycle = 5;
        // Needs tuning!!
        // 中文：需调参！！
        const double y_buf = 0.5;
        // Needs tuning!!
        // 中文：需调参！！
        const Vector2D base_point( - ServerParam::i().pitchHalfLength() - x_back,
                                   0.0 );
        Vector2D ball_point;
        if ( wm.existKickableOpponent() )
        {
            ball_point = base_pos;
            agent->debugClient().addMessage( "Pos(2)" );
        }
        else
        {
            int opp_min = wm.interceptTable()->opponentReachCycle();
            if ( opp_min < ball_pred_cycle )
            {
                ball_pred_cycle = opp_min;
                dlog.addText( Logger::TEAM,
                              __FILE__": opp may reach near future. cycle = %d",
                              opp_min );
            }

            ball_point
                = inertia_n_step_point( base_pos,
                                        wm.ball().vel(),
                                        ball_pred_cycle,
                                        ServerParam::i().ballDecay() );
            agent->debugClient().addMessage( "Pos(3)" );
        }

        if ( ball_point.x < base_point.x + 0.1 )
        {
            ball_point.x = base_point.x + 0.1;
        }

        Line2D ball_line( ball_point, base_point );
        double move_y = ball_line.getY( base_move_x );

#ifdef FM_ENABLE_MOVE_FIX
        // S10-B5: diagonal-shot-aware positioning. Measured (B1b batch):
        // the keeper's y tracked the ball's current y up to the ±6.8 clamp
        // (only 3.0m off the ball), while 76% of opponent shots CROSS the
        // goal face (start-y vs crossing-y correlation -0.5) — so the keeper
        // stood on the wrong half, 12.3m off the actual crossing point, and
        // only 11% of shots ever came within the 2.2m catchable range even
        // though the dive-save trigger fires on 95% of shots.
        // Two-stage fix, ONE variable (positioning geometry):
        //  1) ball owned by an opponent (shot not yet taken): shade toward
        //     the goal CENTER — the crossing-point prior is 90% within
        //     |y|<8 with |median| 4, so a center-biased keeper minimizes
        //     the expected distance to ANY shot;
        //  2) ball in flight (nobody kickable): extrapolate the ball's
        //     inertia ALL the way to our goal line — the old code capped
        //     extrapolation at 5 cycles, only half of the real 9-13 cycle
        //     flight, so the estimate always lagged the ball by half a
        //     flight. Standing at the true crossing point the moment a
        //     shot is struck is what makes the dive save physically
        //     reachable.
        // 中文：B5 斜射感知站位。实测(B1b 批):门将 y 跟随球当前 y 直到
        // ±6.8 钳制(与球仅差 3m),而 76% 对手射门穿门(起点/落点相关
        // -0.5)——门将站在错误半边、距真实落点 12.3m;尽管飞扑触发率
        // 95%,仅 11% 射门球进入 2.2m 可接范围。两段修复,同一个变量
        // (站位几何):
        //  1) 对手持球(射门未发生):向门中心收缩——落点先验 90% 在
        //     |y|<8、|中位|=4,中心偏置站位对任何射门的期望距离最小;
        //  2) 球在飞行(双方均不可触):沿球惯性完整外推到我方门线——
        //     旧代码外推上限 5 周期,只有真实 9-13 周期飞行的一半,预测
        //     永远落后球半程。射门瞬间即站到真实穿越点,飞扑才物理可达。
        if ( wm.existKickableOpponent() )
        {
            move_y *= 0.4;    // 保留 40% 封角倾向,其余让给落点先验(中心)
        }
        else if ( wm.ball().vel().x < -0.1 )
        {
            const double goal_x = ServerParam::i().ourTeamGoalLineX();
            Vector2D p = wm.ball().pos();
            Vector2D v = wm.ball().vel();
            for ( int i = 0; i < 60 && p.x > goal_x; ++i )
            {
                p += v;
                v *= ServerParam::i().ballDecay();
            }
            if ( p.x <= goal_x + 0.5 )
            {
                move_y = p.y; // 球的惯性将到达门线:站在穿越点上
            }
            else
            {
                move_y *= 0.4; // 惯性到不了门线:维持中心偏置
            }
        }
        else
        {
            move_y *= 0.4;
        }
#endif

        if ( move_y > ServerParam::i().goalHalfWidth() - y_buf )
        {
            move_y = ServerParam::i().goalHalfWidth() - y_buf;
        }
        if ( move_y < - ServerParam::i().goalHalfWidth() + y_buf )
        {
            move_y = - ServerParam::i().goalHalfWidth() + y_buf;
        }

        return Vector2D( base_move_x, move_y );
    }
}

/*-------------------------------------------------------------------*/
/*!
  \brief 选择门将移动所用的冲刺功率。
  依据到目标点的 X 距离、球的位置与对方拦截周期，在最大功率与
  体力恢复增量之间权衡，必要时全力冲刺。
 */
double
Bhv_GoalieBasicMove::getBasicDashPower( PlayerAgent * agent,
                                        const Vector2D & move_point )
{
    const WorldModel & wm = agent->world();
    const PlayerType & mytype = wm.self().playerType();

    const double my_inc = mytype.staminaIncMax() * wm.self().recovery();

    if ( std::fabs( wm.self().pos().x - move_point.x ) > 3.0 )
    {
        return ServerParam::i().maxDashPower();
    }

    if ( wm.ball().pos().x > -30.0 )
    {
        if ( wm.self().stamina() < ServerParam::i().staminaMax() * 0.9 )
        {
            return my_inc * 0.5;
        }
        agent->debugClient().addMessage( "P1" );
        return my_inc;
    }
    else if ( wm.ball().pos().x > ServerParam::i().ourPenaltyAreaLineX() )
    {
        if ( wm.ball().pos().absY() > ServerParam::i().penaltyAreaHalfWidth() ) // ≈20m，去裸数字
        {
            // Inside penalty area
            // 中文：禁区内（球横向超出禁区半宽 ≈20m，用物理量替代硬编码）
            agent->debugClient().addMessage( "P2" );
            return my_inc;
        }
        if ( wm.ball().vel().x > 1.0 )
        {
            // Ball moving toward opponent half
            // 中文：球正向对方半场移动
            agent->debugClient().addMessage( "P2.5" );
            return my_inc * 0.5;
        }

        int opp_min = wm.interceptTable()->opponentReachCycle();
        if ( opp_min <= 3 )
        {
            agent->debugClient().addMessage( "P2.3" );
            return ServerParam::i().maxDashPower();
        }

        if ( wm.self().stamina() < ServerParam::i().staminaMax() * 0.7 )
        {
            agent->debugClient().addMessage( "P2.6" );
            return my_inc * 0.7;
        }
        agent->debugClient().addMessage( "P3" );
        return ServerParam::i().maxDashPower() * 0.6;
    }
    else
    {
        if ( wm.ball().pos().absY() < ServerParam::i().pitchHalfWidth() * 0.44 // ≈15m，去裸数字
             || wm.ball().pos().y * wm.self().pos().y < 0.0 )
             // Opposite side
             // 中文：异侧（球接近中路 |y|≲场地半宽×0.44≈15m，用比例替代硬编码）
        {
            agent->debugClient().addMessage( "P4" );
            return ServerParam::i().maxDashPower();
        }
        else
        {
            agent->debugClient().addMessage( "P5" );
            return my_inc;
        }
    }
}

/*-------------------------------------------------------------------*/
/*!
  \brief 处理深度传中：当来球为边路深传时，移动到位并面向来球方等待。
 */
bool
Bhv_GoalieBasicMove::doPrepareDeepCross( PlayerAgent * agent,
                                         const Vector2D & move_point )
{
    if ( move_point.absY() < ServerParam::i().goalHalfWidth() - 0.8 )
    {
        // Consider only deep crosses
        // 中文：仅考虑很深的传中
        dlog.addText( Logger::TEAM,
                      __FILE__": doPrepareDeepCross no deep cross" );
        return false;
    }

    const WorldModel & wm = agent->world();

    const Vector2D goal_c( - ServerParam::i().pitchHalfLength(), 0.0 );

    Vector2D goal_to_ball = wm.ball().pos() - goal_c;

    if ( goal_to_ball.th().abs() < 60.0 )
    {
        // Ball not in flank cross area
        // 中文：球不在边路传中区域
        dlog.addText( Logger::TEAM,
                      __FILE__": doPrepareDeepCross.ball is not in side cross area" );
        return false;
    }

    Vector2D my_inertia = wm.self().inertiaFinalPoint();
    double dist_thr = wm.ball().distFromSelf() * 0.1;
    if ( dist_thr < 0.5 ) dist_thr = 0.5;
    //double dist_thr = 0.5;

    if ( my_inertia.dist( move_point ) > dist_thr )
    {
        // Need to move to target point.
        // 中文：需要移动到目标点
        double dash_power = getBasicDashPower( agent, move_point );
        dlog.addText( Logger::TEAM,
                      __FILE__": doPrepareDeepCross. need to move. power=%.1f",
                      dash_power );
        agent->debugClient().addMessage( "DeepCrossMove%.0f", dash_power );
        agent->debugClient().setTarget( move_point );
        agent->debugClient().addCircle( move_point, dist_thr );

        doGoToPointLookBall( agent,
                             move_point,
                             wm.ball().angleFromSelf(),
                             dist_thr,
                             dash_power );
        return true;
    }

    AngleDeg body_angle = ( wm.ball().pos().y < 0.0
                            ? 10.0
                            : -10.0 );
    agent->debugClient().addMessage( "PrepareCross" );
    dlog.addText( Logger::TEAM,
                  __FILE__": doPrepareDeepCross  body angle = %.1f  move_point(%.1f %.1f)",
                  body_angle.degree(),
                  move_point.x, move_point.y );
    agent->debugClient().setTarget( move_point );

    Body_TurnToAngle( body_angle ).execute( agent );
    agent->setNeckAction( new Neck_GoalieTurnNeck() );
    return true;
}

/*-------------------------------------------------------------------*/
/*!
  \brief 已接近目标点但惯性较大时，执行停冲动作以稳定站位。
 */
bool
Bhv_GoalieBasicMove::doStopAtMovePoint( PlayerAgent * agent,
                                        const Vector2D & move_point )
{
    //----------------------------------------------------------
    // Already at target point
    // 中文：已位于目标点
    // But inertia velocity is large
    // 中文：但惯性速度较大
    // Stop dashing
    // 中文：停止冲刺

    const WorldModel & wm = agent->world();
    double dist_thr = wm.ball().distFromSelf() * 0.1;
    if ( dist_thr < 0.5 ) dist_thr = 0.5;

    // Already in target area
    // 中文：当前已在目标区域
    if ( wm.self().pos().dist( move_point ) < dist_thr )
    {
        const Vector2D my_final
            = inertia_final_point( wm.self().pos(),
                                   wm.self().vel(),
                                   wm.self().playerType().playerDecay() );
        // Can still stay in target area after inertia movement
        // 中文：惯性移动后仍可停留在目标区域
        if ( my_final.dist( move_point ) < dist_thr )
        {
            agent->debugClient().addMessage( "InertiaStay" );
            dlog.addText( Logger::TEAM,
                          __FILE__": doStopAtMovePoint. inertia stay" );
            return false;
        }

        // Try to stop at current point
        // 中文：尝试在当前点停下
        dlog.addText( Logger::TEAM,
                      __FILE__": doStopAtMovePoint. stop dash" );
        agent->debugClient().addMessage( "Stop" );
        agent->debugClient().setTarget( move_point );

        Body_StopDash( true ).execute( agent );
        // Save stamina recovery
        // 中文：保存体力恢复
        agent->setNeckAction( new Neck_GoalieTurnNeck() );
        return true;
    }

    return false;
}

/*-------------------------------------------------------------------*/
/*!
  \brief 危险状态处理：当球逼近门前且附近有对方球员时，移动到封堵点拦截。
 */
bool
Bhv_GoalieBasicMove::doMoveForDangerousState( PlayerAgent * agent,
                                              const Vector2D & move_point )
{
    const WorldModel& wm = agent->world();

    const double x_buf = 0.5;

    const Vector2D ball_next = wm.ball().pos() + wm.ball().vel();

    dlog.addText( Logger::TEAM,
                  __FILE__": doMoveForDangerousState" );

    if ( std::fabs( move_point.x - wm.self().pos().x ) > x_buf
         && ball_next.x < -ServerParam::i().pitchHalfLength() + 11.0
         && ball_next.absY() < ServerParam::i().goalHalfWidth() + 1.0 )
    {
        // X deviation to move target exceeds threshold
        // 中文：到移动点的 X 偏差超过阈值
        // But ball is in a very dangerous zone (right in front of our goal)
        // 中文：但球处于极危险区域（就在我方球门前）

        // and there is an opponent player close to the ball nearby
        // 中文：且附近存在贴近球的对方球员
        if ( ! wm.opponentsFromBall().empty()
             && wm.opponentsFromBall().front()->distFromBall() < 2.0 )
        {
            Vector2D block_point
                = wm.opponentsFromBall().front()->pos();
            block_point.x -= 2.5;
            block_point.y = move_point.y;

            if ( wm.self().pos().x < block_point.x )
            {
                block_point.x = wm.self().pos().x;
            }

            dlog.addText( Logger::TEAM,
                          __FILE__": block opponent kickaer" );
            agent->debugClient().addMessage( "BlockOpp" );

            if ( doGoToMovePoint( agent, block_point ) )
            {
                return true;
            }

            double dist_thr = wm.ball().distFromSelf() * 0.1;
            if ( dist_thr < 0.5 ) dist_thr = 0.5;

            agent->debugClient().setTarget( block_point );
            agent->debugClient().addCircle( block_point, dist_thr );

            doGoToPointLookBall( agent,
                                 move_point,
                                 wm.ball().angleFromSelf(),
                                 dist_thr,
                                 ServerParam::i().maxDashPower() );
            return true;
        }
    }

    return false;
}

/*-------------------------------------------------------------------*/
/*!
  \brief 校正与站位目标点在 X 方向上的偏差。
  当 X 差超过阈值且对方威胁不大（或球较远）时，走向目标点修正 X。
 */
bool
Bhv_GoalieBasicMove::doCorrectX( PlayerAgent * agent,
                                 const Vector2D & move_point )
{
    const WorldModel & wm = agent->world();

    const double x_buf = 0.5;

    dlog.addText( Logger::TEAM,
                  __FILE__": doCorrectX" );
    if ( std::fabs( move_point.x - wm.self().pos().x ) < x_buf )
    {
        // X deviation already small
        // 中文：X 偏差已很小
        dlog.addText( Logger::TEAM,
                      __FILE__": doCorrectX. x diff is small" );
        return false;
    }

    int opp_min_cyc = wm.interceptTable()->opponentReachCycle();
    if ( ( ! wm.existKickableOpponent() && opp_min_cyc >= 4 )
         || wm.ball().distFromSelf() > 18.0 )
    {
        double dash_power = getBasicDashPower( agent, move_point );

        dlog.addText( Logger::TEAM,
                      __FILE__": doCorrectX. power=%.1f",
                      dash_power );
        agent->debugClient().addMessage( "CorrectX%.0f", dash_power );
        agent->debugClient().setTarget( move_point );
        agent->debugClient().addCircle( move_point, x_buf );

        if ( ! wm.existKickableOpponent()
             && wm.ball().distFromSelf() > 30.0 )
        {
            if ( ! Body_GoToPoint( move_point, x_buf, dash_power
                                   ).execute( agent ) )
            {
                AngleDeg body_angle = ( wm.self().body().degree() > 0.0
                                        ? 90.0
                                        : -90.0 );
                Body_TurnToAngle( body_angle ).execute( agent );

            }
            agent->setNeckAction( new Neck_TurnToBall() );
            return true;
        }

        doGoToPointLookBall( agent,
                             move_point,
                             wm.ball().angleFromSelf(),
                             x_buf,
                             dash_power );
        return true;
    }

    return false;
}

/*-------------------------------------------------------------------*/
/*!
  \brief 校正身体朝向，使其面向球所在半场（±90°）。
  consider_opp 为真时仅在对方威胁较小时才转身，避免暴露后背。
 */
bool
Bhv_GoalieBasicMove::doCorrectBodyDir( PlayerAgent * agent,
                                       const Vector2D & move_point,
                                       const bool consider_opp )
{
    // Adjust body orientation only
    // 中文：仅调整身体朝向

    const WorldModel & wm = agent->world();

    const Vector2D ball_next = wm.ball().pos() + wm.ball().vel();

    const AngleDeg target_angle = ( ball_next.y < 0.0 ? -90.0 : 90.0 );
    const double angle_diff = ( wm.self().body() - target_angle ).abs();

    dlog.addText( Logger::TEAM,
                  __FILE__": doCorrectBodyDir" );

    if ( angle_diff < 5.0 )
    {
        return false;
    }

#if 1
    {
        const Vector2D goal_c( - ServerParam::i().pitchHalfLength(), 0.0 );
        Vector2D goal_to_ball = wm.ball().pos() - goal_c;
        if ( goal_to_ball.th().abs() >= 60.0 )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": doCorrectBodyDir. danger area" );
            return false;
        }
    }
#else
    if ( wm.ball().pos().x < -36.0
         && wm.ball().pos().absY() < 15.0
         && wm.self().pos().dist( move_point ) > 1.5 )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": doCorrectBodyDir. danger area" );
        return false;
    }
#endif

    double opp_ball_dist
        = ( wm.opponentsFromBall().empty()
            ? 100.0
            : wm.opponentsFromBall().front()->distFromBall() );
    if ( ! consider_opp
         || opp_ball_dist > 7.0
         || wm.ball().distFromSelf() > 20.0
         || ( std::fabs( move_point.y - wm.self().pos().y ) < 1.0
         // Y deviation
         // 中文：Y 偏差
              && ! wm.existKickableOpponent() ) )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": body face to %.1f.  angle_diff=%.1f %s",
                      target_angle.degree(), angle_diff,
                      consider_opp ? "consider_opp" : "" );
        agent->debugClient().addMessage( "CorrectBody%s",
                                         consider_opp ? "WithOpp" : "" );
        Body_TurnToAngle( target_angle ).execute( agent );
        agent->setNeckAction( new Neck_GoalieTurnNeck() );
        return true;
    }

    return false;
}

/*-------------------------------------------------------------------*/
/*!
  \brief 走向站位目标点，主要修正 Y 方向偏差。
  若身体朝向良好则仅沿身体方向冲刺微调 Y；否则调用看球移动。
 */
bool
Bhv_GoalieBasicMove::doGoToMovePoint( PlayerAgent * agent,
                                      const Vector2D & move_point )
{
    // move to target point
    // 中文：移动到目标点
    // Check Y-coordinate deviation
    // 中文：检查 Y 坐标偏差

    const WorldModel & wm = agent->world();

    double dist_thr = wm.ball().distFromSelf() * 0.08;
    if ( dist_thr < 0.5 ) dist_thr = 0.5;

    const double y_diff = std::fabs( move_point.y - wm.self().pos().y );
    if ( y_diff < dist_thr )
    {
        // Already in position
        // 中文：已经到位
        dlog.addText( Logger::TEAM,
                      __FILE__": doGoToMovePoint. y_diff=%.2f < thr=%.2f",
                      y_diff, dist_thr );
        return false;
    }

    //----------------------------------------------------------//
    // Dash along body direction
    // 中文：沿身体方向冲刺

    double dash_power = getBasicDashPower( agent, move_point );

    // Body facing good
    // 中文：身体朝向良好
    if ( std::fabs( wm.self().body().abs() - 90.0 ) < 7.0 )
    {
        // Compute only the dash power needed to reach the target point
        // 中文：仅计算到达目标点所需的冲刺功率
        double dash_rate = wm.self().dashRate();
        if ( dash_rate < 1.0e-4 ) dash_rate = 1.0e-4;
        double required_power = y_diff / dash_rate;
        if ( dash_power > required_power )
        {
            dash_power = required_power;
        }

        if ( move_point.y > wm.self().pos().y )
        {
            if ( wm.self().body().degree() < 0.0 )
            {
                dash_power *= -1.0;
            }
        }
        else
        {
            if ( wm.self().body().degree() > 0.0 )
            {
                dash_power *= -1.0;
            }
        }

        dash_power = ServerParam::i().normalizeDashPower( dash_power );

        dlog.addText( Logger::TEAM,
                      __FILE__": doGoToMovePoint. CorrectY(1) power= %.1f",
                      dash_power );
        agent->debugClient().addMessage( "CorrectY(1)%.0f", dash_power );
        agent->debugClient().setTarget( move_point );

        agent->doDash( dash_power );
        agent->setNeckAction( new Neck_GoalieTurnNeck() );
    }
    else
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": doGoToMovePoint. CorrectPos power= %.1f",
                      dash_power );
        agent->debugClient().addMessage( "CorrectPos%.0f", dash_power );
        agent->debugClient().setTarget( move_point );
        agent->debugClient().addCircle( move_point, dist_thr );

        doGoToPointLookBall( agent,
                             move_point,
                             wm.ball().angleFromSelf(),
                             dist_thr,
                             dash_power );
    }
    return true;
}

/*-------------------------------------------------------------------*/
/*!
  \brief 移动到目标点同时看球。
  比赛进行中或点球状态下使用 Bhv_GoToPointLookBall；其余状态下
  用 Body_GoToPoint，到位后转身面向给定角度。
 */
void
Bhv_GoalieBasicMove::doGoToPointLookBall( PlayerAgent * agent,
                                          const Vector2D & target_point,
                                          const AngleDeg & body_angle,
                                          const double & dist_thr,
                                          const double & dash_power,
                                          const double & back_power_rate )
{
    const WorldModel & wm = agent->world();

    if ( wm.gameMode().type() == GameMode::PlayOn
         || wm.gameMode().type() == GameMode::PenaltyTaken_ )
    {
        agent->debugClient().addMessage( "Goalie:GoToLook" );
        dlog.addText( Logger::TEAM,
                      __FILE__": doGoToPointLookBall. use GoToPointLookBall" );
        Bhv_GoToPointLookBall( target_point,
                               dist_thr,
                               dash_power,
                               back_power_rate
                               ).execute( agent );
    }
    else
    {
        agent->debugClient().addMessage( "Goalie:GoTo" );
        dlog.addText( Logger::TEAM,
                      __FILE__": doGoToPointLookBall. use GoToPoint" );
        if ( Body_GoToPoint( target_point, dist_thr, dash_power
                             ).execute( agent ) )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": doGoToPointLookBall. go" );
        }
        else
        {
            Body_TurnToAngle( body_angle ).execute( agent );
            dlog.addText( Logger::TEAM,
                          __FILE__": doGoToPointLookBall. turn to %.1f",
                          body_angle.degree() );
        }

        agent->setNeckAction( new Neck_TurnToBall() );
    }
}
