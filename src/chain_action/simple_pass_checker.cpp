// -*-c++-*-

/*
 *Copyright:

 Copyright (C) Hiroki SHIMORA, Hidehisa AKIYAMA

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
 * 文件：simple_pass_checker.cpp
 * 所属子系统：chain_action（动作链决策系统）中的传球可行性检查
 * 作用：实现 SimplePassChecker，作为函数对象(operator())判断"从某球员往某接球点
 *       的直线传球是否可行"。它综合距离、越位、出界、门前禁区、对手拦截角度等
 *       多个维度给出 yes/no 判定，是 actgen_direct_pass 等生成器筛除坏传球的核心。
 * 关键类/函数：SimplePassChecker::operator()
 * 关键设计点：
 *   1) 用一组静态阈值（近端/远端距离、越位、禁区、对手精度等）做快速否决。
 *   2) 遍历本地 state 中的对手(opponentsFromSelf)，检查接球点附近是否有对手、
 *      对手能否抢先到达，并计算"传球走廊夹角"(pass_course_cone)。
 *   3) 根据传球方向（回传/进攻三区/门将持球）动态调整角度阈值 eval_threshold；
 *      球速越高，可容忍的走廊夹角越小（阈值按参考速度/实际球速缩放）。
 *   4) 最终当 pass_course_cone 大于阈值时才判定传球可行。
 *   （注：进攻三区阈值已对本队策略做了放宽，鼓励直塞与越位线前威胁传球。）
 */

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "simple_pass_checker.h"

#include "predict_state.h"

#include <rcsc/player/world_model.h>
#include <rcsc/common/server_param.h>
#include <rcsc/common/logger.h>

using namespace rcsc;

static const double GOALIE_PASS_EVAL_THRESHOLD = 17.5;
static const double BACK_PASS_EVAL_THRESHOLD = 15.0;
static const double PASS_EVAL_THRESHOLD = 14.5;
static const double CHANCE_PASS_EVAL_THRESHOLD = 14.5;
static const double PASS_RECEIVER_PREDICT_STEP = 2.5;

static const double PASS_REFERENCE_SPEED = 2.5;

static const double PASS_SPEED_THRESHOLD = 1.5;

static const double NEAR_PASS_DIST_THR = 4.0;
static const double FAR_PASS_DIST_THR = 35.0;

static const long VALID_TEAMMATE_ACCURACY = 8;
static const long VALID_OPPONENT_ACCURACY = 20;
static const double OPPONENT_DIST_THR2 = std::pow( 5.0, 2 );

/*-------------------------------------------------------------------*/
/*!
 * 功能：判断从 from 向 receive_point 的直线传球是否可行（不会被轻易拦截/否决）。
 * 参数：
 *   state             - 当前预测比赛状态（PredictState）
 *   from              - 传球者（AbstractPlayerObject）
 *   to                - 预期接球者（AbstractPlayerObject）
 *   receive_point     - 目标接球点
 *   first_ball_speed  - 出球速度
 * 返回：true 表示传球可行，false 表示被某项检查否决。
 * 关键步骤：依次检查自传、球速、感知精度、距离上下限、越位、禁区、出界、
 *           门将可扑、对手能否抢先到达及传球走廊夹角，最后用动态角度阈值裁决。
 */
bool
SimplePassChecker::operator()( const PredictState & state,
                               const AbstractPlayerObject & from,
                               const AbstractPlayerObject & to,
                               const Vector2D & receive_point,
                               const double & first_ball_speed ) const
{
    //
    // disallow self-pass (passer != receiver)
    // 中文：禁止自传（传球者与接球者不能是同一人）
    //
    if ( from.unum() == to.unum() )
    {
        return false;
    }

    if ( first_ball_speed < PASS_SPEED_THRESHOLD )
    {
        return false;
    }

    if ( from.isGhost()
         || to.isGhost()
         || from.posCount() > VALID_TEAMMATE_ACCURACY
         || to.posCount() > VALID_TEAMMATE_ACCURACY )
    {
        return false;
    }

    const Vector2D from_pos = ( from.isSelf()
                                ? state.ball().pos()
                                : from.pos() );
    const double pass_dist = from_pos.dist( receive_point );

    if ( pass_dist <= NEAR_PASS_DIST_THR )
    {
#ifdef DEBUG_PRINT
        dlog.addText( Logger::PASS,
                      "(SimplePassChecker) %d to %d: (%.2f %.2f)->(%.2f %.2f) too near. dist=%.2f",
                      from.unum(), to.unum(),
                      from_pos.x, from_pos.y,
                      receive_point.x, receive_point.y,
                      pass_dist );
#endif
        return false;
    }

    if ( pass_dist >= FAR_PASS_DIST_THR )
    {
#ifdef DEBUG_PRINT
        dlog.addText( Logger::PASS,
                      "(SimplePassChecker) %d to %d: (%.2f %.2f)->(%.2f %.2f) too far. dist=%.2f",
                      from.unum(), to.unum(),
                      from_pos.x, from_pos.y,
                      receive_point.x, receive_point.y,
                      pass_dist );
#endif
        return false;
    }

    if ( to.pos().x >= state.offsideLineX() )
    {
#ifdef DEBUG_PRINT
        dlog.addText( Logger::PASS,
                      "(SimplePassChecker) %d to %d: (%.2f %.2f)->(%.2f %.2f) offsideX=%.2f",
                      from.unum(), to.unum(),
                      from_pos.x, from_pos.y,
                      receive_point.x, receive_point.y,
                      state.offsideLineX() );
#endif
        return false;
    }

    if ( receive_point.x <= ServerParam::i().ourPenaltyAreaLineX() + 0.5
         && receive_point.absY() <= ServerParam::i().penaltyAreaHalfWidth() + 0.5 )
    {
#ifdef DEBUG_PRINT
        dlog.addText( Logger::PASS,
                      "(SimplePassChecker) %d to %d: (%.2f %.2f)->(%.2f %.2f) in penalty area",
                      from.unum(), to.unum(),
                      from_pos.x, from_pos.y,
                      receive_point.x, receive_point.y );
#endif
        return false;
    }

    if ( receive_point.absX() >= ServerParam::i().pitchHalfLength()
         || receive_point.absY() >= ServerParam::i().pitchHalfWidth() )
    {
#ifdef DEBUG_PRINT
        dlog.addText( Logger::PASS,
                      "(SimplePassChecker) %d to %d: (%.2f %.2f)->(%.2f %.2f) out of field",
                      from.unum(), to.unum(),
                      from_pos.x, from_pos.y,
                      receive_point.x, receive_point.y );
#endif
        return false;
    }

    if ( to.goalie()
         && receive_point.x < ServerParam::i().ourPenaltyAreaLineX() + 1.0
         && receive_point.absY() < ServerParam::i().penaltyAreaHalfWidth() + 1.0 )
    {
#ifdef DEBUG_PRINT
        dlog.addText( Logger::PASS,
                      "(SimplePassChecker) %d to %d: (%.2f %.2f)->(%.2f %.2f) our goalie can catch",
                      from.unum(), to.unum(),
                      from_pos.x, from_pos.y,
                      receive_point.x, receive_point.y );
#endif
        return false;
    }

    if ( to.goalie()
         && receive_point.x > state.ourDefenseLineX() - 3.0 )
    {
#ifdef DEBUG_PRINT
        dlog.addText( Logger::PASS,
                      "(SimplePassChecker) %d to %d: (%.2f %.2f)->(%.2f %.2f) our goalie over defense line",
                      from.unum(), to.unum(),
                      from_pos.x, from_pos.y,
                      receive_point.x, receive_point.y );
#endif
        return false;
    }

    const double receiver_move_dist = to.pos().dist( receive_point );

    const AngleDeg pass_angle = ( receive_point - from_pos ).th();
    const double OVER_TEAMMATE_IGNORE_DISTANCE2
        = std::pow( pass_dist + ( receive_point.x >= +25.0 ? 2.0 : 6.0 ), 2 );

    double pass_course_cone = + 360.0;

    const PlayerPtrCont::const_iterator o_end = state.opponentsFromSelf().end();
    for ( PlayerPtrCont::const_iterator opp = state.opponentsFromSelf().begin();
          opp != o_end;
          ++opp )
    {
        if ( (*opp)->posCount() > VALID_OPPONENT_ACCURACY )
        {
            continue;
        }

        if ( ( (*opp)->pos() - receive_point ).r2() < OPPONENT_DIST_THR2 )
        {
            return false;
        }

        Vector2D opp_pos = (*opp)->inertiaFinalPoint();

        const double opp_dist2 = from_pos.dist2( opp_pos );

        if ( opp_dist2 > OVER_TEAMMATE_IGNORE_DISTANCE2 )
        {
            continue;
        }

        const double opp_move_dist = opp_pos.dist( receive_point );

        if ( opp_move_dist < receiver_move_dist * 0.85 )
        {
            return false;
        }

        double angle_diff = ( ( opp_pos - from_pos ).th() - pass_angle ).abs();

        if ( from.isSelf() )
        {
            const double control_area = (*opp)->playerTypePtr()->kickableArea();
            const double hide_radian = std::asin( std::min( control_area / std::sqrt( opp_dist2 ),
                                                      1.0 ) );
            angle_diff = std::max( angle_diff - AngleDeg::rad2deg( hide_radian ), 0.0 );
        }

        if ( pass_course_cone > angle_diff )
        {
            pass_course_cone = angle_diff;
        }
    }


    double eval_threshold = PASS_EVAL_THRESHOLD;

    if ( to.pos().x - 2.0 <= from.pos().x )
    {
        eval_threshold = BACK_PASS_EVAL_THRESHOLD;
    }

    if ( from.pos().x >= +25.0
         && to.pos().x >= +25.0 )
    {
        // Loosen pass conditions further in attacking third
        // 中文：进攻三区再放宽传球条件
        eval_threshold = CHANCE_PASS_EVAL_THRESHOLD * 0.55;
        // Original 0.7->0.55, another 30% drop, to encourage through pass
        // 中文：原0.7→0.55，再降30%，鼓励直塞
        // Allow threat pass 1m before offside line (vs. high-line test teams)
        // 中文：允许越位线前1米的威胁传球（针对测试球队防线压上）
        if ( receive_point.x > state.offsideLineX() - 1.0 )
        {
            eval_threshold *= 0.8;
        }
    }

    if ( from.goalie() )
    {
        eval_threshold = GOALIE_PASS_EVAL_THRESHOLD;
    }


    // Adjust angle threshold by ball speed: faster ball -> smaller tolerated corridor angle
    // 中文：按出球速度调整角度阈值：球速越快，可容忍的走廊夹角越小
    eval_threshold *= ( PASS_REFERENCE_SPEED / first_ball_speed );

    if ( pass_course_cone <= eval_threshold )
    {
#ifdef DEBUG_PRINT
        dlog.addText( Logger::PASS,
                      "(SimplePassChecker) %d to %d: (%.2f %.2f)->(%.2f %.2f) too narrow. angleWidth=%.3f",
                      from.unum(), to.unum(),
                      from_pos.x, from_pos.y,
                      receive_point.x, receive_point.y,
                      pass_course_cone );
#endif
        return false;
    }

#ifdef DEBUG_PRINT
    dlog.addText( Logger::PASS,
                  "ok (SimplePassChecker) %d to %d: (%.2f %.2f)->(%.2f %.2f) angleWidth=%.3f",
                  from.unum(), to.unum(),
                  from_pos.x, from_pos.y,
                  receive_point.x, receive_point.y,
                  pass_course_cone );
#endif
    return true;
}
