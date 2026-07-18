// -*-c++-*-

/*!
  \file bhv_strict_check_shoot.cpp
  \brief strict checked shoot behavior using ShootGenerator
*/

/*
 *Copyright:

 Copyright (C) Hidehisa AKIYAMA

 This code is free software; you can redistribute it and/or
 modify it under the terms of the GNU Lesser General Public
 License as published by the Free Software Foundation; either
 version 3 of the License, or (at your option) any later version.

 This library is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 Lesser General Public License for more details.

 You should have received a copy of the GNU Lesser General Public
 License along with this library; if not, write to the Free Software
 Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA

 *EndCopyright:
 */

/*
 * 文件：bhv_strict_check_shoot.cpp
 * 所属子系统：chain_action（动作链决策系统）中的具体行为入口
 * 作用：实现 Bhv_StrictCheckShoot，即"严格检查后的射门行为"。它调用
 *       ShootGenerator 单例，基于本地 wm 计算所有可行射门路线，选出评分最高的
 *       一条，并用智能踢(Body_SmartKick)实际执行，同时安排颈部动作观察球门/
 *       射门点。
 * 关键类：Bhv_StrictCheckShoot（行为体，提供 execute 与 doTurnNeckToShootPoint）
 * 关键设计点：
 *   - 仅在自身可踢球(isKickable)时执行；否则报错返回 false。
 *   - 用 ShootGenerator 的 ScoreCmp 选出最优射门，优先尝试一步踢(Force1Step)。
 *   - 射门后颈部转向射门点（或球门方向扫描），确保观察结果。
 */

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "bhv_strict_check_shoot.h"

#include "shoot_generator.h"

#include <rcsc/action/neck_turn_to_goalie_or_scan.h>
#include <rcsc/action/neck_turn_to_point.h>
#include <rcsc/action/body_smart_kick.h>
#include <rcsc/player/player_agent.h>
#include <rcsc/player/debug_client.h>
#include <rcsc/common/logger.h>

using namespace rcsc;

/*-------------------------------------------------------------------*/
/*!
 * 功能：执行严格检查后的射门行为。
 * 参数：agent - 球员智能体
 * 返回：true 表示已成功发起射门动作。
 * 关键步骤：
 *   1) 检查自身是否可踢球，不可则报错返回 false。
 *   2) 用 ShootGenerator 取得基于本地 wm 计算的射门路线，空则放弃。
 *   3) 用 ScoreCmp 选评分最高的射门路线。
 *   4) 优先尝试一步踢(Force1Step)；否则用 Body_SmartKick 多步踢，并安排颈部动作。
 */
bool
Bhv_StrictCheckShoot::execute( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();

    if ( ! wm.self().isKickable() )
    {
        std::cerr << __FILE__ << ": " << __LINE__
                  << " not ball kickable!"
                  << std::endl;
        dlog.addText( Logger::ACTION,
                      __FILE__":  not kickable" );
        return false;
    }

    const ShootGenerator::Container & cont = ShootGenerator::instance().courses( wm );

    // Update: shooting routes computed from local wm
    // 中文：更新：基于本地 wm 计算的射门路线集合
    if ( cont.empty() )
    {
        dlog.addText( Logger::SHOOT,
                      __FILE__": no shoot course" );
        return false;
    }

    ShootGenerator::Container::const_iterator best_shoot
        = std::min_element( cont.begin(),
                            cont.end(),
                            ShootGenerator::ScoreCmp() );

    if ( best_shoot == cont.end() )
    {
        dlog.addText( Logger::SHOOT,
                      __FILE__": no best shoot" );
        return false;
    }

    // Must actually evaluate shoot routes (pick best then execute)
    // 中文：必须实际评估射门路线（选出最优后执行）

    agent->debugClient().addMessage( "Shoot" );
    agent->debugClient().setTarget( best_shoot->target_point_ );

    Vector2D one_step_vel
        = KickTable::calc_max_velocity( ( best_shoot->target_point_ - wm.ball().pos() ).th(),
                                        wm.self().kickRate(),
                                        wm.ball().vel() );
    double one_step_speed = one_step_vel.r();

    dlog.addText( Logger::SHOOT,
                  __FILE__": shoot[%d] target=(%.2f, %.2f) first_speed=%f one_kick_max_speed=%f",
                  best_shoot->index_,
                  best_shoot->target_point_.x,
                  best_shoot->target_point_.y,
                  best_shoot->first_ball_speed_,
                  one_step_speed );

    if ( one_step_speed > best_shoot->first_ball_speed_ * 0.99 )
    {
        if ( Body_SmartKick( best_shoot->target_point_,
                             one_step_speed,
                             one_step_speed * 0.99 - 0.0001,
                             1 ).execute( agent ) )
        {
             agent->setNeckAction( new Neck_TurnToGoalieOrScan( -1 ) );
             agent->debugClient().addMessage( "Force1Step" );
             return true;
        }
    }

    if ( Body_SmartKick( best_shoot->target_point_,
                         best_shoot->first_ball_speed_,
                         best_shoot->first_ball_speed_ * 0.99,
                         3 ).execute( agent ) )
    {
        if ( ! doTurnNeckToShootPoint( agent, best_shoot->target_point_ ) )
        {
            agent->setNeckAction( new Neck_TurnToGoalieOrScan( -1 ) );
        }
        return true;
    }

    dlog.addText( Logger::SHOOT,
                  __FILE__": failed" );
    return false;
}


/*-------------------------------------------------------------------*/
/*!
 * 功能：安排颈部动作，使射门点落在视野内。
 * 参数：
 *   agent       - 球员智能体
 *   shoot_point - 射门目标点
 * 返回：true 表示已成功设置看向射门点的颈部动作；若无法看见则返回 false。
 * 关键步骤：检查下一步转颈后能否以 angle_buf 缓冲看到射门点，能则设置
 *           Neck_TurnToPoint(shoot_point)，否则返回 false（由调用方改为看门将/扫描）。
 */
bool
Bhv_StrictCheckShoot::doTurnNeckToShootPoint( PlayerAgent * agent,
                                              const Vector2D & shoot_point )
{
    const double angle_buf = 10.0;
    // Magic number: neck view-angle buffer (deg).
    // 中文：魔法数字：颈部可见角度缓冲（度）

    if ( ! agent->effector().queuedNextCanSeeWithTurnNeck( shoot_point, angle_buf ) )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": cannot look the shoot point(%.2f %.2f)",
                      shoot_point.x,
                      shoot_point.y );
        return false;
    }

#if 0
    const WorldModel & wm = agent->world();
    if ( wm.seeTime() == wm.time() )
    {
        double current_width = wm.self().viewWidth().width();
        AngleDeg target_angle = ( shoot_point - wm.self().pos() ).th();
        double angle_diff = ( target_angle - wm.self().face() ).abs();

        if ( angle_diff < current_width*0.5 - angle_buf )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": already seen. width=%.1f, diff=%.1f. shoot point(%.2f %.2f)",
                          current_width,
                          angle_diff,
                          shoot_point.x,
                          shoot_point.y );
            return false;
        }
    }
#endif

    dlog.addText( Logger::TEAM,
                  __FILE__": turn_neck to the shoot point(%.2f %.2f)",
                  shoot_point.x,
                  shoot_point.y );
    agent->debugClient().addMessage( "Shoot:NeckToTarget" );

    agent->setNeckAction( new Neck_TurnToPoint( shoot_point ) );

    return true;
}
