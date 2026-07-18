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
 * 文件：bhv_basic_move.cpp
 * 作用：实现基础移动行为类 Bhv_BasicMove，该类实现了球员的基本移动逻辑，包括
 * 球员的站位、跑位和冲刺功率计算等功能。
 */

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "bhv_basic_move.h"

#include "strategy.h"
#include "formation_coverage.h"

#include "bhv_basic_tackle.h"
#include "fm_params.h"

#include <rcsc/action/basic_actions.h>
#include <rcsc/action/body_go_to_point.h>
#include <rcsc/action/body_intercept.h>
#include <rcsc/action/neck_turn_to_ball_or_scan.h>
#include <rcsc/action/neck_turn_to_low_conf_teammate.h>

#include <rcsc/player/player_agent.h>
#include <rcsc/player/debug_client.h>
#include <rcsc/player/intercept_table.h>

#include <rcsc/common/logger.h>
#include <rcsc/common/server_param.h>

#include "neck_offensive_intercept_neck.h"

using namespace rcsc;

/*-------------------------------------------------------------------*/
/*!
  \brief Bhv_BasicMove 每周期执行：抢断、追球拦截或回阵位跑位
 */
bool
Bhv_BasicMove::execute( PlayerAgent * agent )
{
    dlog.addText( Logger::TEAM,
                  __FILE__": Bhv_BasicMove" );

    const WorldModel & wm = agent->world();
    const int pos_cat = static_cast<int>( fm::posCategory( wm.self().unum() ) );

    //-----------------------------------------------
    // Tackle based on FM-derived probability
    // 中文：基于 FM 派生概率的抢断
    if ( Bhv_BasicTackle( fm::tackleProb( pos_cat ), 80.0 ).execute( agent ) )
    {
        return true;
    }

    /*--------------------------------------------------------*/
    // Chase ball
    // 中文：追球
    const int self_min = wm.interceptTable()->selfReachCycle();
    const int mate_min = wm.interceptTable()->teammateReachCycle();

    // Max ball-chase distance from home position, by position
    // 中文：按位置区分的、距本阵位可追球的最大距离
    double max_chase = 35.0;
    // Default value for forward (attacker)
    // 中文：前锋（攻击者）的默认值
    if ( pos_cat == fm::POS_CB ) max_chase = 20.0;
    else if ( pos_cat == fm::POS_SB || pos_cat == fm::POS_DM ) max_chase = 25.0;

    const Vector2D home_pos = Strategy::i().getPosition( wm.self().unum() );

    if ( ! wm.existKickableTeammate()
         && ( self_min <= 5
              || ( self_min <= mate_min && wm.ball().distFromSelf() < 20.0 )
              || ( self_min <= mate_min + 2 && wm.ball().distFromSelf() < 15.0 )
              )
         )
    {
        // Intercept only when within max chase range of own formation position
        // 中文：仅当在距本阵位最大追球范围内时才拦截
        const Vector2D ball_pos = wm.ball().pos();
        const double chase_dist = ball_pos.dist( home_pos );

        if ( chase_dist < max_chase || self_min <= 1 )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": intercept (chase=%.1f max=%.1f)",
                          chase_dist, max_chase );
            Body_Intercept().execute( agent );
            agent->setNeckAction( new Neck_OffensiveInterceptNeck() );
            return true;
        }
    }

    // Smart target positioning: coverage analysis + coordinated covering + Voronoi spacing
    // 中文：智能目标站位：覆盖分析 + 协调补位 + Voronoi 间距
    // Give default off-ball movement the ability to know when to reposition and how to coordinate,
    // 中文：让默认无球移动也具备"明确何时整型、如何配合"的能力，
    // No longer blindly recomputed formation base glued to the ball (avoids mixed / being dragged by the ball).
    // 中文：不再只是盲目贴着球位重算的阵型基点（避免混杂式 / 被球带跑）。
    Vector2D target_point = FormationCoverage::decidePosition(
        wm, wm.self().unum() );
    const double dash_power = Strategy::get_normal_dash_power( wm );

    // Reduce self fine-tuning: arrival threshold changed to a small constant weakly correlated with ball distance
    // 中文：减少自身微调：到达阈值改为与球距弱相关的小常数，
    // No longer scales linearly with ball distance (orig. dist_thr = ball_dist*0.1 caused players to keep shifting slightly).
    // 中文：不再随球距线性放大（原 dist_thr = ball_dist*0.1 会让球员持续小幅挪动）。
    double dist_thr = 1.2;
    const double ball_dist = wm.ball().distFromSelf();
    if ( ball_dist < 5.0 ) dist_thr = 0.6;
    // Need precise positioning when ball is close
    // 中文：球近时需精确到位

    dlog.addText( Logger::TEAM,
                  __FILE__": Bhv_BasicMove target=(%.1f %.1f) dist_thr=%.2f",
                  target_point.x, target_point.y,
                  dist_thr );

    agent->debugClient().addMessage( "BasicMove%.0f", dash_power );
    agent->debugClient().setTarget( target_point );
    agent->debugClient().addCircle( target_point, dist_thr );

    // Clamp to field boundary (field range: x=[-52.5,52.5] y=[-34,34])
    // 中文：场地边界钳制（球场范围：x=[-52.5,52.5] y=[-34,34]）
    if ( target_point.x < -51.5 ) target_point.x = -51.5;
    if ( target_point.x >  51.5 ) target_point.x =  51.5;
    if ( target_point.y < -33.5 ) target_point.y = -33.5;
    if ( target_point.y >  33.5 ) target_point.y =  33.5;

    if ( ! Body_GoToPoint( target_point, dist_thr, dash_power
                           ).execute( agent ) )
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

    return true;

}
