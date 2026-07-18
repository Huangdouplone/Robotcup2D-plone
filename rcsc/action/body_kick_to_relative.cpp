// -*-c++-*-

/*!
  \file body_kick_to_relative.cpp
  \brief kick the ball to the position relative to player agent.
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

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "body_kick_to_relative.h"

#include "body_stop_ball.h"

#include <rcsc/player/player_agent.h>
#include <rcsc/common/logger.h>
#include <rcsc/common/server_param.h>
#include <rcsc/soccer_math.h>
#include <rcsc/math_util.h>

namespace rcsc {

const size_t Body_KickToRelative::DEFAULT_KICK_QUEUE_MAX = 5;

/*-------------------------------------------------------------------*/
/*!

*/
bool
Body_KickToRelative::execute( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();

    dlog.addText( Logger::ACTION,
                  "%s:%d: Body_KickToRelative dist=%.2f  rel_angle=%.1f"
                  ,__FILE__, __LINE__,
                  M_target_dist, M_target_angle_relative.degree() );

    if ( ! wm.self().isKickable() )
    {
        std::cerr << __FILE__ << ": " << __LINE__
                  << " not ball kickable!"
                  << std::endl;
        dlog.addText( Logger::ACTION,
                      "%s:%d:  not kickable"
                      ,__FILE__, __LINE__ );
        return false;
    }

    if ( M_stop_ball )
    {
        if ( std::fabs( M_target_dist - wm.ball().distFromSelf() )
             <= 0.1 )
        {
            AngleDeg ball_rang
                = wm.ball().angleFromSelf()
                - wm.self().body();
            if ( ( M_target_angle_relative - ball_rang ).abs() < 4.0 )
            {
                dlog.addText( Logger::ACTION,
                              "%s:%d: already there. stop ball"
                              ,__FILE__, __LINE__ );
                return Body_StopBall().execute( agent );
            }
        }
    }

    Vector2D required_accel( 0.0, 0.0 );

    // simulate kick queue
    // 中文：模拟踢球队列
    if ( ! simulate( wm, false, &required_accel ) // simulate near side rotation
    // 中文：模拟近侧旋转
         && ! simulate( wm, true, &required_accel ) ) // simulate far side rotation
         // 中文：模拟远侧旋转
    {
        dlog.addText( Logger::ACTION,
                      "%s:%d: failed. stop."
                      ,__FILE__, __LINE__ );
        return Body_StopBall().execute( agent );
    }

    const double accel_radius = required_accel.r();
    const AngleDeg accel_angle = required_accel.th();
    dlog.addText( Logger::ACTION,
                  "%s:%d: accel=(%.2f, %.2f)polar(%.2f %.1f)"
                  " ball-dist= %f, enable-acc-r=%f"
                  ,__FILE__, __LINE__,
                  required_accel.x, required_accel.y,
                  accel_radius, accel_angle.degree(),
                  wm.ball().distFromSelf(),
                  wm.self().kickRate() * ServerParam::i().maxPower() );
    if ( accel_radius < 0.02 )
    {
        dlog.addText( Logger::ACTION,
                      "%s:%d: accell is very small. not needed to kick."
                      ,__FILE__, __LINE__ );
        agent->doTurn( 0.0 );
        return false;
    }

    return agent->doKick( accel_radius / wm.self().kickRate(),
                          accel_angle - wm.self().body() );
}

/*-------------------------------------------------------------------*/
/*!

*/
bool
Body_KickToRelative::simulate( const WorldModel & wm,
                               const bool reverse,
                               Vector2D * required_accel )
{
    /*----------------------------------------------------------*/
    // now, we do NOT consider about opponent players
    // 中文：此刻，我们不考虑对方球员
    // it may be necessary to check opponents in high level decisions.
    // 中文：在高层决策中可能有必要检查对手。

    const double ROTATE_DIST
        = wm.self().playerType().playerSize()
        + wm.self().playerType().kickableMargin() * 0.5;

    /*-------------------------------------------------------------------*/
    std::list< Vector2D > subtarget_rpos;

    // subtarget_rpos.front() must be current ball relative pos (angle is global)
    // 中文：subtarget_rpos.front() 必须为当前球的相对位置（角度为全局）
    // subtarget_rpos.back()  must be always target relative pos (angle is global)
    // 中文：subtarget_rpos.back() 必须始终为目标相对位置（角度为全局）

    subtarget_rpos.push_back( ( wm.ball().rposCount() == 0
                                ? wm.ball().rpos()
                                : wm.ball().pos() - wm.self().pos() ) );
    subtarget_rpos.push_back( Vector2D::polar2vector( M_target_dist,
                                                      M_target_angle_relative
                                                      + wm.self().body() ) );


    /*-------------------------------------------------------------------*/
    // main loop
    // 中文：主循环
    bool success = false;
    do
    {
        /////////////////////////////////////////////////////////////
        // kick simulateion
        // 中文：踢球模拟
        // consider relative environment. set my current pos to (0, 0)
        // 中文：考虑相对环境。将我的当前位置设为 (0, 0)
        Vector2D ball_rpos = subtarget_rpos.front();
        Vector2D ball_vel = wm.ball().vel();
        Vector2D my_pos( 0.0, 0.0 ); // relative to current position
        // 中文：相对于当前位置
        Vector2D my_vel = wm.self().vel();

        std::list< Vector2D >::iterator it = subtarget_rpos.begin();
        ++it;
        while ( it != subtarget_rpos.end() )
        {
            // current iterator's value is next sub-target.
            // 中文：当前迭代器的值即为下一个子目标。

            // TODO: opponent check
            // 中文：待办：对手检测

            Vector2D ball_rel_pos = ball_rpos + my_pos;

            my_pos += my_vel;
            my_vel *= wm.self().playerType().playerDecay();

            Vector2D next_ball_rel_pos = *it + my_pos;

            Vector2D accel = ( next_ball_rel_pos
                               - ball_rel_pos
                               - ball_vel );
            double ball_rel_dir = ( ball_rpos.th() - wm.self().body() ).degree();
            double krate
                = kick_rate( ball_rpos.r(),
                             ball_rel_dir,
                             wm.self().playerType().kickPowerRate(), //ServerParam::i().kickPowerRate(),
                             ServerParam::i().ballSize(),
                             wm.self().playerType().playerSize(),
                             wm.self().playerType().kickableMargin() );
            // cannot reach to sub-target
            // 中文：无法到达子目标
            if ( accel.r() > ServerParam::i().maxPower() * krate )
            {
                break;
            }

            ball_vel += accel;
            ball_vel *= ServerParam::i().ballDecay();
            ball_rpos = *it;
            ++it;
        }

        /////////////////////////////////////////////////////////////
        // can reach the final target point
        // 中文：能够到达最终目标点
        if ( it == subtarget_rpos.end() )
        {
            if ( M_stop_ball )
            {
                // check if I can stop the ball.
                // 中文：检查我是否能停住球。
                double krate
                    = kick_rate( M_target_dist,
                                 M_target_angle_relative.degree(),
                                 wm.self().playerType().kickPowerRate(), //ServerParam::i().kickPowerRate(),
                                 ServerParam::i().ballSize(),
                                 wm.self().playerType().playerSize(),
                                 wm.self().playerType().kickableMargin() );
                double ball_speed = ball_vel.r();
                if ( ball_speed < ServerParam::i().maxPower() * krate )
                {
                    dlog.addText( Logger::ACTION,
                                  "%s:%d: success to search the stop kick."
                                  " subtarget size =%d"
                                  ,__FILE__, __LINE__,
                                  subtarget_rpos.size() - 2 );
                    success = true;
                    break;
                }
            }
            else
            {
                dlog.addText( Logger::ACTION,
                              "%s:%d: success to search rotate kick."
                              " subtarget size = %d"
                              ,__FILE__, __LINE__,
                              subtarget_rpos.size() - 2 );
                success = true;
                break;
            }
        }

        /////////////////////////////////////////////////////////////
        // generate intermediate sub-target
        // 中文：生成中间子目标
        // iterator "it" points the failed sub-target.
        // 中文：迭代器 "it" 指向失败的子目标。
        {
            std::list< Vector2D >::iterator prev_it = it;
            --prev_it;
            AngleDeg new_target_rel_angle = prev_it->th();
            double dir_diff = ( it->th() - new_target_rel_angle ).degree();
            if ( std::fabs( dir_diff ) < 2.0 )
            {
                // failure
                // 中文：失败
                break;
            }
            new_target_rel_angle += dir_diff * 0.5;
            if ( reverse // this is reverse side search
            // 中文：这是反向搜索
                 && subtarget_rpos.size() == 2 ) // this is first search
                 // 中文：这是首次搜索
            {
                new_target_rel_angle += 180.0;
            }

            subtarget_rpos.insert( it,
                                   Vector2D::polar2vector( ROTATE_DIST,
                                                           new_target_rel_angle ) );
        }

    }
    while ( static_cast< size_t >( subtarget_rpos.size() )
            < DEFAULT_KICK_QUEUE_MAX );


    if ( success )
    {
        if ( required_accel )
        {
            std::list< Vector2D >::iterator second_it = subtarget_rpos.begin();
            ++second_it;
            *required_accel = ( (*second_it + wm.self().vel()) // rel to current
            // 中文：相对于当前
                                - subtarget_rpos.front()
                                - wm.ball().vel() ); // rel to current
                                // 中文：相对于当前
        }
        return true;
    }
    return false;
}

}
