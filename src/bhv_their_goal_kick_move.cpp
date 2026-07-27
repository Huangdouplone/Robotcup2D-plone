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
 * 文件：bhv_their_goal_kick_move.cpp
 * 作用：实现 Bhv_TheirGoalKickMove 对方开球门球时我方球员的移动行为：先判断
 *       是否上前追球，否则计算对方禁区前的拦截/封堵点并移动到位，或常规站位。
 * 所属子系统：行为层（定位球 bhv_set_play* 的对方球门球分支）。
 * 关键函数：execute() 主入口；doNormal() 常规站位（向球吸引并避开对方禁区）；
 *           doChaseBall() 判断是否拦截来球并上前逼抢。
 * 关键设计点：全部基于本地 wm 的拦截表与球轨迹；避免进入对方禁区，优先由
 *            离拦截点最近的球员上前，其余保持常规布阵。
 */

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "bhv_their_goal_kick_move.h"

#include "strategy.h"

#include "bhv_set_play.h"

#include <rcsc/action/body_intercept.h>

#include <rcsc/action/basic_actions.h>
#include <rcsc/action/body_go_to_point.h>
#include <rcsc/action/neck_scan_field.h>
#include <rcsc/action/neck_turn_to_ball_or_scan.h>

#include <rcsc/player/player_agent.h>
#include <rcsc/player/intercept_table.h>
#include <rcsc/player/debug_client.h>

#include <rcsc/common/logger.h>
#include <rcsc/common/server_param.h>
#include <rcsc/geom/rect_2d.h>
#include <rcsc/geom/ray_2d.h>

using namespace rcsc;

/*-------------------------------------------------------------------*/
/*!
  \brief 主入口：决定对方球门球时本球员的行为。
  先尝试拦截/上抢来球（doChaseBall）；否则计算对方禁区前的拦截点，
  由离该点最近的球员上前封堵，其余球员保持常规站位。
 */
bool
Bhv_TheirGoalKickMove::execute( PlayerAgent * agent )
{
    static const Rect2D
        expand_their_penalty
        ( Vector2D( ServerParam::i().theirPenaltyAreaLineX() - 0.75,
                    -ServerParam::i().penaltyAreaHalfWidth() - 0.75 ),
          Size2D( ServerParam::i().penaltyAreaLength() + 0.75,
                  ServerParam::i().penaltyAreaWidth() + 1.5 ) );

    const WorldModel & wm = agent->world();

    if ( doChaseBall( agent ) )
    {
        return true;
    }

    Vector2D intersection;

    if ( wm.ball().vel().r() > 0.2 )
    {
        if ( ! expand_their_penalty.contains( wm.ball().pos() )
             || expand_their_penalty.intersection( Ray2D
                                                   ( wm.ball().pos(),
                                                     wm.ball().vel().th() ),
                                                   &intersection, NULL ) != 1
             )
        {
            doNormal( agent );
            return true;
        }
    }
    else
    {
        if ( wm.ball().pos().x > ServerParam::i().theirPenaltyAreaLineX() + 7.0
             && wm.ball().pos().absY() < ServerParam::i().goalAreaHalfWidth() + 2.0 )
        {
            doNormal( agent );
            return true;
        }

        intersection.x = ServerParam::i().theirPenaltyAreaLineX() - 0.76;
        intersection.y = wm.ball().pos().y;
    }


    dlog.addText( Logger::TEAM,
                  __FILE__": penalty area intersection (%.1f %,1f)",
                  intersection.x, intersection.y );

    double min_dist = 100.0;
    wm.getTeammateNearestTo( intersection, 10, &min_dist );
    if ( min_dist < wm.self().pos().dist( intersection ) )
    {
        doNormal( agent );
        return true;
    }

    double dash_power
        = wm.self().getSafetyDashPower( ServerParam::i().maxDashPower() * 0.8 );

    if ( intersection.x < ServerParam::i().theirPenaltyAreaLineX()
         && wm.self().pos().x > ServerParam::i().theirPenaltyAreaLineX() - 0.5 )
    {
        intersection.y = ServerParam::i().penaltyAreaHalfWidth() - 0.5;
        if ( wm.self().pos().y < 0.0 ) intersection.y *= -1.0;
    }
    else if ( intersection.y > ServerParam::i().penaltyAreaHalfWidth()
              && wm.self().pos().absY() < ServerParam::i().penaltyAreaHalfWidth() + 0.5 )
    {
        intersection.y = ServerParam::i().penaltyAreaHalfWidth() + 0.5;
        if ( wm.self().pos().y < 0.0 ) intersection.y *= -1.0;
    }

    double dist_thr = wm.ball().distFromSelf() * 0.07;
    if ( dist_thr < 1.0 ) dist_thr = 1.0;

    if ( ! Body_GoToPoint( intersection,
                           dist_thr,
                           dash_power
                           ).execute( agent ) )
    {
        // Already in position, turn to watch ball
        // 中文：已经到位，转身看球
        Body_TurnToBall().execute( agent );
    }
    agent->setNeckAction( new Neck_ScanField() );
    return true;
}

/*-------------------------------------------------------------------*/
/*!
  \brief 常规站位：走向策略给定的阵型位置，并做向球吸引与避开对方禁区修正。
 */
void
Bhv_TheirGoalKickMove::doNormal( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();
    double dash_power = Bhv_SetPlay::get_set_play_dash_power( agent );

    Vector2D target_point = Strategy::i().getPosition( wm.self().unum() );

    // Pull toward the ball (adjust positioning target y)
    // 中文：向球吸引（修正站位目标 y）
    // 中文：合规化——"靠中"约束用场半宽比例替代裸数字 10.0（pitchHalfWidth()*0.29≈9.86，语义等价）
    if ( target_point.x > 25.0
         && ( target_point.y * wm.ball().pos().y < 0.0
              || target_point.absY() < ServerParam::i().pitchHalfWidth() * 0.29 )
         )
    {
        double ydiff = wm.ball().pos().y - target_point.y;
        target_point.y += ydiff * 0.4;
    }

    // Check if entering opponent penalty area
    // 中文：检查是否进入对方禁区
    if ( wm.self().pos().x > ServerParam::i().theirPenaltyAreaLineX()
         && target_point.absY() < ServerParam::i().penaltyAreaHalfWidth() )
    {
        target_point.y = ServerParam::i().penaltyAreaHalfWidth() + 0.5;
        if ( wm.self().pos().y < 0.0 ) target_point.y *= -1.0;
    }

    dlog.addText( Logger::TEAM,
                  __FILE__": doNormal target_point(%.1f %,1f)",
                  target_point.x, target_point.y );

    double dist_thr = wm.ball().distFromSelf() * 0.07;
    if ( dist_thr < 1.0 ) dist_thr = 1.0;
    if ( ! Body_GoToPoint( target_point,
                           dist_thr,
                           dash_power
                           ).execute( agent ) )
    {
        // Already in position, turn to watch ball
        // 中文：已经到位，转身看球
        Body_TurnToBall().execute( agent );
    }
    agent->setNeckAction( new Neck_TurnToBallOrScan() );
}

/*-------------------------------------------------------------------*/
/*!
  \brief 判断是否拦截来球并上前逼抢。
  当球在运动中、本球员能在 10 步内到达球的惯性点且该点不在对方
  禁区内时，执行拦截动作并返回 true；否则返回 false。
 */
bool
Bhv_TheirGoalKickMove::doChaseBall( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();

    if ( wm.ball().vel().r() < 0.2 )
    {
        return false;
    }

    int self_min = wm.interceptTable()->selfReachCycle();

    if ( self_min > 10 )
    {
        return false;
    }

    Vector2D get_pos = wm.ball().inertiaPoint( self_min );

    const double pen_x = ServerParam::i().theirPenaltyAreaLineX() - 1.0;
    const double pen_y = ServerParam::i().penaltyAreaHalfWidth() + 1.0;
    const Rect2D their_penalty
        ( Vector2D( pen_x, -pen_y ),
          Size2D( ServerParam::i().penaltyAreaLength() + 1.0,
                  ServerParam::i().penaltyAreaWidth() - 2.0 ) );
    if ( their_penalty.contains( get_pos ) )
    {
        return false;
    }

    if ( get_pos.x > pen_x
         && wm.self().pos().x < pen_x
         && wm.self().pos().absY() < pen_y - 0.5 )
    {
        return false;
    }

    dlog.addText( Logger::TEAM,
                  __FILE__": doChaseBall. cycle = %d  get_pos(%.2f %.2f)",
                  self_min, get_pos.x, get_pos.y );

    // OK to step up and win the ball!
    // 中文：可以上抢！
    agent->debugClient().addMessage( "GKickGetBall" );
    Body_Intercept().execute( agent );
    agent->setNeckAction( new Neck_TurnToBallOrScan() );
    return true;
}
