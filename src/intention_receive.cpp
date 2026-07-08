// -*-c++-*-

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "intention_receive.h"
#include "receiver_intelligence.h"

#include <rcsc/action/body_intercept.h>

#include <rcsc/action/basic_actions.h>
#include <rcsc/action/body_go_to_point.h>
#include <rcsc/action/neck_turn_to_ball_or_scan.h>
#include <rcsc/action/neck_turn_to_low_conf_teammate.h>
#include <rcsc/action/body_turn_to_point.h>
#include <rcsc/action/body_turn_to_angle.h>

#include <rcsc/player/player_agent.h>
#include <rcsc/player/intercept_table.h>
#include <rcsc/player/debug_client.h>

#include <rcsc/common/logger.h>
#include <rcsc/common/server_param.h>

#include "neck_default_intercept_neck.h"
#include "neck_offensive_intercept_neck.h"

using namespace rcsc;

/*-------------------------------------------------------------------*/
IntentionReceive::IntentionReceive( const Vector2D & target_point,
                                    const Vector2D & ball_vel,
                                    const double & dash_power,
                                    const double & buf,
                                    const int max_step,
                                    const GameTime & start_time )
    : M_target_point( target_point )
    , M_ball_vel( ball_vel )
    , M_dash_power( dash_power )
    , M_buffer( buf )
    , M_step( max_step )
    , M_last_execute_time( start_time )
    , M_plan_computed_( false )
{
}

/*-------------------------------------------------------------------*/
void
IntentionReceive::computeSmartPlan( const PlayerAgent * agent )
{
    if ( M_plan_computed_ )
    {
        return;
    }

    const WorldModel & wm = agent->world();

    // 构建上下文并执行智能规划
    ReceiveContext ctx = ReceiverIntelligence::buildContext( wm,
                                                             M_target_point,
                                                             M_ball_vel );
    M_plan = ReceiverIntelligence::plan( ctx );
    M_plan_computed_ = true;

    dlog.addText( Logger::TEAM,
                  "IntentionReceive: smart plan computed."
                  " target=(%.1f,%.1f) shield=%d optimal=(%.1f,%.1f)"
                  " dash=%.1f urgency=%.2f",
                  M_target_point.x, M_target_point.y,
                  M_plan.use_shield_position_ ? 1 : 0,
                  M_plan.optimal_position_.x, M_plan.optimal_position_.y,
                  M_plan.optimal_dash_power_,
                  M_plan.urgency_ );
}

/*-------------------------------------------------------------------*/
bool
IntentionReceive::finished( const PlayerAgent * agent )
{
    if ( M_step <= 0 )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": finished. time 0" );
        return true;
    }

    if ( agent->world().self().isKickable() )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": already kickable" );
        return true;
    }

    if ( agent->world().existKickableTeammate() )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": exist kickable teammate" );
        return true;
    }

    if ( agent->world().ball().distFromSelf() < 3.0 )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": finished. ball very near" );
        return true;
    }

    if ( M_last_execute_time.cycle() < agent->world().time().cycle() - 1 )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": finished. strange time." );
        return true;
    }

    // 使用智能规划中的最优位置来判断是否到达
    const Vector2D & target = M_plan_computed_ ? M_plan.optimal_position_ : M_target_point;
    if ( agent->world().self().pos().dist( target ) < M_buffer )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": finished. already there." );
        return true;
    }

    return false;
}

/*-------------------------------------------------------------------*/
bool
IntentionReceive::execute( PlayerAgent * agent )
{
    if ( M_step <= 0 )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": execute. empty intention." );
        return false;
    }

    const WorldModel & wm = agent->world();

    // 首次执行时计算智能规划
    if ( ! M_plan_computed_ )
    {
        computeSmartPlan( agent );
    }

    M_step -= 1;
    M_last_execute_time = wm.time();

    agent->debugClient().setTarget( M_plan.optimal_position_ );
    agent->debugClient().addMessage( "IntentionRecv%.1f", M_plan.urgency_ );

    // 如果智能规划建议截球
    if ( M_plan.should_intercept_ )
    {
        return doIntercept( agent );
    }

    // 如果启用了卡位策略
    if ( M_plan.use_shield_position_ )
    {
        return doShieldMove( agent );
    }

    // 否则使用优化后的移动
    return doNormalMove( agent );
}

/*-------------------------------------------------------------------*/
bool
IntentionReceive::doIntercept( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();

    dlog.addText( Logger::TEAM,
                  __FILE__": execute. intercept mode" );

    agent->debugClient().addMessage( "IntentionRecv:Intercept" );

    int self_min = wm.interceptTable()->selfReachCycle();
    int opp_min = wm.interceptTable()->opponentReachCycle();

    Body_Intercept().execute( agent );

    if ( opp_min >= self_min + 3 )
    {
        agent->setNeckAction( new Neck_OffensiveInterceptNeck() );
    }
    else
    {
        agent->setNeckAction( new Neck_DefaultInterceptNeck
                              ( new Neck_TurnToBallOrScan() ) );
    }

    // 如果有第一触方向预规划,可以在身体转向中使用
    if ( M_plan.first_touch_dir_.r() > 0.01 )
    {
        agent->debugClient().addLine( wm.self().pos(),
                                      wm.self().pos() + M_plan.first_touch_dir_ * 5.0 );
    }

    return true;
}

/*-------------------------------------------------------------------*/
bool
IntentionReceive::doShieldMove( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();

    dlog.addText( Logger::TEAM,
                  __FILE__": execute. shield mode."
                  " optimal=(%.1f,%.1f) dash=%.1f",
                  M_plan.optimal_position_.x, M_plan.optimal_position_.y,
                  M_plan.optimal_dash_power_ );

    agent->debugClient().addMessage( "IntentionRecv:Shield" );
    agent->debugClient().setTarget( M_plan.optimal_position_ );
    agent->debugClient().addCircle( M_plan.optimal_position_, M_buffer );

    // 使用智能规划的冲刺力度和卡位位置
    Body_GoToPoint( M_plan.optimal_position_,
                    M_buffer,
                    M_plan.optimal_dash_power_,
                    100,      // cycle
                    false,    // no back dash
                    true,     // save recovery
                    20.0      // dir thr (宽松的方向阈值,允许途中调整)
                    ).execute( agent );

    // 颈部面向球方向,保持对球的感知
    agent->setNeckAction( new Neck_TurnToBallOrScan() );

    return true;
}

/*-------------------------------------------------------------------*/
bool
IntentionReceive::doNormalMove( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();

    dlog.addText( Logger::TEAM,
                  __FILE__": execute. normal move."
                  " target=(%.1f,%.1f) dash=%.1f",
                  M_plan.optimal_position_.x, M_plan.optimal_position_.y,
                  M_plan.optimal_dash_power_ );

    agent->debugClient().addMessage( "IntentionRecv:Normal" );
    agent->debugClient().setTarget( M_plan.optimal_position_ );
    agent->debugClient().addCircle( M_plan.optimal_position_, M_buffer );

    // 使用智能规划的冲刺力度
    Body_GoToPoint( M_plan.optimal_position_,
                    M_buffer,
                    M_plan.optimal_dash_power_,
                    100,      // cycle
                    false,    // no back dash
                    true,     // save recovery
                    15.0      // dir thr
                    ).execute( agent );

    agent->setNeckAction( new Neck_TurnToBallOrScan() );

    return true;
}
