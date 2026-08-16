// -*-c++-*-

/*
 * 文件：intention_receive.cpp
 * 作用：实现“接球”意图（Intention），集成 ReceiverIntelligence 智能定位、
 *   体力策略与行动链预规划，决定每周期如何跑位接球。
 * 所属子系统：意图系统（intention_*），位于 角色/chain_action → Body_* 的决策协调层。
 * 关键类/函数：IntentionReceive（继承 rcsc::SoccerIntention）。
 *   - computeSmartPlan()：首次执行时计算智能规划（最优位置/冲刺力/是否截球等）。
 *   - finished()：判断本意图是否已结束。
 *   - execute()：每周期执行的具体动作，分截球/卡位/普通移动三种模式。
 *   - doIntercept()/doShieldMove()/doNormalMove()：三种子模式。
 * 关键设计点：去中心化，所有信息来自本地 WorldModel（agent->world()）；
 *   通过与 ReceiverIntelligence（允许使用的智能模块）协作生成接球规划。
 */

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
/*!
  \brief 构造函数：初始化接球目标、球速、冲刺力度、缓冲距离、最大步数与起始时间。
  \param target_point 原始传球目标点（全局坐标）。
  \param ball_vel 预判的球速度（用于到达时间估算）。
  \param dash_power 基准冲刺力度（智能模块不可用时的回退值）。
  \param buf 到达缓冲距离。
  \param max_step 最大执行步数。
  \param start_time 意图开始时间。
 */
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
    , M_plan_age_( 0 )
{
}

/*-------------------------------------------------------------------*/
/*!
  \brief 计算智能规划（首个 execute 周期计算，之后每 5 周期刷新）。
  \param agent 指向球员 Agent 自身的指针。
 */
void
IntentionReceive::computeSmartPlan( const PlayerAgent * agent )
{
    // Fix: the plan used to be computed exactly once, so the shield point and
    // dash power were frozen on a first-cycle world model — opponents moving
    // after the kick were never reacted to. Refresh every 5 cycles.
    // 中文：修复：原规划只算一次，卡位点和功率冻结在第一周期的世界模型上，
    // 出球后移动的对手永远得不到响应。现在每 5 周期刷新一次。
    if ( M_plan_computed_ && M_plan_age_ < 5 )
    {
        ++M_plan_age_;
        return;
    }

    const WorldModel & wm = agent->world();

    // Build context and run smart planning
    // 中文：构建上下文并执行智能规划
    ReceiveContext ctx = ReceiverIntelligence::buildContext( wm,
                                                             M_target_point,
                                                             M_ball_vel );
    M_plan = ReceiverIntelligence::plan( ctx );
    M_plan_computed_ = true;
    M_plan_age_ = 0;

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
/*!
  \brief 判断本接球意图是否已结束。
  \param agent 指向球员 Agent 自身的指针。
  \return 当剩余步数耗尽、自身已可踢球、存在可踢球队友、球极近、
          或时间异常时返回 true；否则返回 false。
 */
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

    // Fix: was < 3.0 — a rolling ball 3m out still counts as "incoming", and
    // aborting there made the receiver stop running to the interception
    // point and miss passes. 1.5 is just outside kickable range.
    // 中文：修复：原为 3.0 —— 球还在 3m 外滚来时就算"结束"，接球者会提前
    // 停止跑向截球点而漏球。1.5 只比可踢范围略大。
    if ( agent->world().ball().distFromSelf() < 1.5 )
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

    // Use smart-plan optimal position to judge arrival
    // 中文：使用智能规划中的最优位置来判断是否到达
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
/*!
  \brief 每周期执行的具体接球动作。
  \param agent 指向球员 Agent 自身的指针。
  \return 成功执行返回 true；若步数耗尽返回 false。
 */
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

    // Compute/refresh the intelligent plan (first cycle computes, then it
    // self-refreshes every few cycles inside computeSmartPlan).
    // 中文：计算/刷新智能规划（首周期计算，之后由 computeSmartPlan 内部定期刷新）
    computeSmartPlan( agent );

    M_step -= 1;
    M_last_execute_time = wm.time();

    agent->debugClient().setTarget( M_plan.optimal_position_ );
    agent->debugClient().addMessage( "IntentionRecv%.1f", M_plan.urgency_ );

    // If the smart planner suggests interception
    // 中文：如果智能规划建议截球
    if ( M_plan.should_intercept_ )
    {
        return doIntercept( agent );
    }

    // If the blocking strategy is enabled
    // 中文：如果启用了卡位策略
    if ( M_plan.use_shield_position_ )
    {
        return doShieldMove( agent );
    }

    // Otherwise use the optimized movement
    // 中文：否则使用优化后的移动
    return doNormalMove( agent );
}

/*-------------------------------------------------------------------*/
/*!
  \brief 接球意图的“截球”子模式：直接去截球并安排视线。
  \param agent 指向球员 Agent 自身的指针。
  \return 恒返回 true（已执行动作）。
 */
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

    // If first-touch direction is pre-planned, it can be used in body turning
    // 中文：如果有第一触方向预规划,可以在身体转向中使用
    if ( M_plan.first_touch_dir_.r() > 0.01 )
    {
        agent->debugClient().addLine( wm.self().pos(),
                                      wm.self().pos() + M_plan.first_touch_dir_ * 5.0 );
    }

    return true;
}

/*-------------------------------------------------------------------*/
/*!
  \brief 接球意图的“卡位”子模式：移动到卡位点挡在球与对手之间。
  \param agent 指向球员 Agent 自身的指针。
  \return 恒返回 true（已执行动作）。
 */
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

    // Use smart-plan dash power and positioning spot
    // 中文：使用智能规划的冲刺力度和卡位位置
    Body_GoToPoint( M_plan.optimal_position_,
                    M_buffer,
                    M_plan.optimal_dash_power_,
                    100,
                    // cycle
                    // 中文：周期
                    false,
                    // no back dash
                    // 中文：不可向后冲刺
                    true,
                    // save recovery
                    // 中文：保存恢复
                    20.0
                    // dir thr (loose direction threshold, allow mid-course adjustment)
                    // 中文：dir thr (宽松的方向阈值,允许途中调整)
                    ).execute( agent );

    // Neck faces ball to keep ball awareness.
    // 中文：颈部面向球方向,保持对球的感知
    agent->setNeckAction( new Neck_TurnToBallOrScan() );

    return true;
}

/*-------------------------------------------------------------------*/
/*!
  \brief 接球意图的“普通移动”子模式：按智能规划的最优位置移动。
  \param agent 指向球员 Agent 自身的指针。
  \return 恒返回 true（已执行动作）。
 */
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

    // Use smart-plan dash power
    // 中文：使用智能规划的冲刺力度
    Body_GoToPoint( M_plan.optimal_position_,
                    M_buffer,
                    M_plan.optimal_dash_power_,
                    100,
                    // cycle
                    // 中文：周期
                    false,
                    // no back dash
                    // 中文：不可向后冲刺
                    true,
                    // save recovery
                    // 中文：保存恢复
                    15.0
                    // dir thr
                    // 中文：方向阈值
                    ).execute( agent );

    agent->setNeckAction( new Neck_TurnToBallOrScan() );

    return true;
}
