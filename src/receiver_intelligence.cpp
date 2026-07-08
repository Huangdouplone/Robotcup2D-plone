// -*-c++-*-

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "receiver_intelligence.h"

#include <rcsc/common/server_param.h>
#include <rcsc/common/logger.h>
#include <rcsc/player/world_model.h>
#include <rcsc/player/player_agent.h>
#include <rcsc/player/intercept_table.h>
#include <rcsc/player/abstract_player_object.h>
#include <rcsc/geom/line_2d.h>

#include "stamina_manager.h"
#include "fm_params.h"

#include <algorithm>
#include <cmath>

using namespace rcsc;

// 常量定义
namespace {
const double SHIELD_DISTANCE = 1.5;       // 卡位时与对手保持的最小距离（米）
const double BALL_ETA_URGENT_THRESH = 6;   // 小于此周期数则视为急迫
const double BALL_ETA_COMFORT_THRESH = 15; // 大于此周期数则可以节省体力
const double PRESSURE_DIST_THRESH = 5.0;   // 对手在此距离内视为压力
const double PRESSURE_DIST_CRITICAL = 3.0; // 对手在此距离内视为严重威胁
const double SCORING_ZONE_X = 30.0;        // 得分区域的 X 阈值
const double SCORING_ZONE_Y = 20.0;        // 得分区域的 Y 阈值
}

/*-------------------------------------------------------------------*/
ReceiveContext
ReceiverIntelligence::buildContext( const WorldModel & wm,
                                    const Vector2D & heard_pos,
                                    const Vector2D & ball_vel )
{
    ReceiveContext ctx;

    const SelfObject & self = wm.self();
    const BallObject & ball = wm.ball();

    ctx.heard_pos_ = heard_pos;

    // 球信息
    ctx.ball_pos_ = ball.pos();
    ctx.ball_vel_ = ball_vel;

    // 自身信息
    ctx.self_pos_ = self.pos();
    ctx.self_vel_ = self.vel();
    ctx.self_stamina_ = self.stamina();
    ctx.self_recovery_ = self.playerType().staminaIncMax();
    ctx.max_dash_power_ = ServerParam::i().maxDashPower();
    ctx.kickable_area_ = self.playerType().kickableArea();
    ctx.self_unum_ = self.unum();

    // 截球表
    ctx.self_min_ = wm.interceptTable()->selfReachCycle();
    ctx.opp_min_ = wm.interceptTable()->opponentReachCycle();

    // 球到达时间估算
    ctx.ball_eta_ = estimateBallETA( ctx.ball_pos_, ctx.ball_vel_, heard_pos );

    // 收集附近对手 — 最近的 5 个
    ctx.near_opp_positions_.clear();
    const PlayerPtrCont & opps = wm.opponentsFromSelf();
    int count = 0;
    for ( PlayerPtrCont::const_iterator it = opps.begin();
          it != opps.end() && count < 5;
          ++it, ++count )
    {
        ctx.near_opp_positions_.push_back( (*it)->pos() + (*it)->vel() );
    }
    ctx.near_opp_count_ = count;

    // 得分机会判断
    ctx.is_scoring_chance_ = ( heard_pos.x > SCORING_ZONE_X
                               && heard_pos.absY() < SCORING_ZONE_Y );

    return ctx;
}

/*-------------------------------------------------------------------*/
ReceivePlan
ReceiverIntelligence::plan( const ReceiveContext & ctx )
{
    ReceivePlan plan;
    plan.original_target_ = ctx.heard_pos_;

    // ─── 1. 急迫度评估 ───
    plan.urgency_ = computeUrgency( ctx );

    // ─── 2. 判断是否需要截球 ───
    // 如果球已经很近,直接截球
    if ( ctx.self_min_ < 6 && ctx.ball_pos_.dist( ctx.self_pos_ ) < 10.0 )
    {
        plan.should_intercept_ = true;
        plan.optimal_position_ = ctx.ball_pos_;  // 截球不需要optimal位置
        plan.optimal_dash_power_ = ctx.max_dash_power_;
        plan.use_shield_position_ = false;
        return plan;
    }

    // 如果我们在对手之前能到达球,直接截球
    if ( ctx.self_min_ < ctx.opp_min_ && ctx.self_min_ < 10 )
    {
        plan.should_intercept_ = true;
        plan.optimal_position_ = ctx.ball_pos_;
        plan.optimal_dash_power_ = computeOptimalDashPower( ctx );
        plan.use_shield_position_ = false;
        return plan;
    }

    // ─── 3. 卡位防截定位 ───
    // 只有当有对手在接球点附近,且不在直接截球模式下,才启用卡位
    Vector2D shield_pos = computeShieldPosition( ctx );

    // 判断是否需要卡位：如果卡位位置与原始目标偏差超过 0.3 米
    if ( shield_pos.dist( ctx.heard_pos_ ) > 0.3
         && ctx.near_opp_count_ > 0 )
    {
        plan.optimal_position_ = shield_pos;
        plan.use_shield_position_ = true;
        plan.shield_offset_ = shield_pos - ctx.heard_pos_;
        dlog.addText( Logger::TEAM,
                      "ReceiverIntel: shield enabled. offset=(%.2f %.2f)",
                      plan.shield_offset_.x, plan.shield_offset_.y );
    }
    else
    {
        plan.optimal_position_ = ctx.heard_pos_;
        plan.use_shield_position_ = false;
    }

    // ─── 4. 体力策略 ───
    plan.optimal_dash_power_ = computeOptimalDashPower( ctx );

    // ─── 5. 面向角度 ───
    plan.face_angle_ = computeFaceAngle( ctx, plan.optimal_position_ );

    // ─── 6. 第一触方向预规划 ───
    plan.first_touch_dir_ = computeFirstTouchDirection( ctx );

    dlog.addText( Logger::TEAM,
                  "ReceiverIntel: plan urgency=%.2f dash=%.1f shield=%d"
                  " face=%.1f eta=%.1f",
                  plan.urgency_,
                  plan.optimal_dash_power_,
                  plan.use_shield_position_ ? 1 : 0,
                  plan.face_angle_.degree(),
                  ctx.ball_eta_ );

    return plan;
}

/*-------------------------------------------------------------------*/
Vector2D
ReceiverIntelligence::computeShieldPosition( const ReceiveContext & ctx )
{
    if ( ctx.near_opp_count_ == 0 )
    {
        return ctx.heard_pos_;  // 没有附近对手,无需卡位
    }

    const Vector2D & target = ctx.heard_pos_;

    // 找到距离接球点最近的对手
    double min_opp_dist = 1000.0;
    Vector2D nearest_opp( 0, 0 );
    for ( int i = 0; i < ctx.near_opp_count_; ++i )
    {
        double d = ctx.near_opp_positions_[i].dist( target );
        if ( d < min_opp_dist )
        {
            min_opp_dist = d;
            nearest_opp = ctx.near_opp_positions_[i];
        }
    }

    // 如果最近的对手也较远,不需要卡位
    if ( min_opp_dist > PRESSURE_DIST_THRESH + 2.0 )
    {
        return target;
    }

    // 计算卡位位置：站在 target 和 nearest_opp 的连线上,偏向 target 一侧
    // 这样可以阻挡对手直接到达接球点
    Vector2D opp_to_target = target - nearest_opp;
    double opp_to_target_dist = opp_to_target.r();

    if ( opp_to_target_dist < 0.01 )
    {
        // 对手已经在接球点上,向球的方向偏移
        Vector2D ball_to_target = target - ctx.ball_pos_;
        double shift_dist = ball_to_target.r() > 0.01 ? SHIELD_DISTANCE : SHIELD_DISTANCE;
        return target + ball_to_target.setLengthVector( shift_dist );
    }

    // 向对手方向偏移一段距离（站在球到达点和对手之间）
    double shift_amount = std::min( SHIELD_DISTANCE, opp_to_target_dist * 0.3 );
    Vector2D shield_pos = target - opp_to_target.setLengthVector( shift_amount );

    // 边界检查
    const double pitch_half_len = ServerParam::i().pitchHalfLength();
    const double pitch_half_wid = ServerParam::i().pitchHalfWidth();
    shield_pos.x = std::max( -pitch_half_len + 0.5, std::min( pitch_half_len - 0.5, shield_pos.x ) );
    shield_pos.y = std::max( -pitch_half_wid + 0.5, std::min( pitch_half_wid - 0.5, shield_pos.y ) );

    dlog.addText( Logger::TEAM,
                  "ReceiverIntel: shield from opp[dist=%.2f] shift=%.2f pos(%.2f,%.2f)",
                  min_opp_dist, shift_amount,
                  shield_pos.x, shield_pos.y );

    return shield_pos;
}

/*-------------------------------------------------------------------*/
double
ReceiverIntelligence::computeOptimalDashPower( const ReceiveContext & ctx )
{
    // ─── 位置类别 ───
    int pos_cat;
    if ( ctx.self_unum_ == 1 ) pos_cat = fm::POS_GK;
    else if ( ctx.self_unum_ <= 3 ) pos_cat = fm::POS_CB;
    else if ( ctx.self_unum_ <= 5 ) pos_cat = fm::POS_SB;
    else if ( ctx.self_unum_ == 6 ) pos_cat = fm::POS_DM;
    else if ( ctx.self_unum_ <= 8 ) pos_cat = fm::POS_OH;
    else if ( ctx.self_unum_ <= 10 ) pos_cat = fm::POS_SF;
    else pos_cat = fm::POS_CF;

    const double stamina_rate = ctx.self_stamina_ / ServerParam::i().staminaMax();
    const double dist_to_target = ctx.self_pos_.dist( ctx.heard_pos_ );

    // ─── 委托 StaminaManager v4.0 ───
    double optimal = StaminaManager::getReceiverDashPower(
        ctx.self_unum_,
        pos_cat,
        stamina_rate,
        dist_to_target,
        ctx.ball_eta_,
        ctx.near_opp_count_,
        ctx.is_scoring_chance_
    );

    dlog.addText( Logger::TEAM,
                  "ReceiverIntel: dash pos=%d stamina=%.2f dist=%.1f eta=%.1f"
                  " opp=%d score=%d → %.1f",
                  pos_cat, stamina_rate, dist_to_target, ctx.ball_eta_,
                  ctx.near_opp_count_, ctx.is_scoring_chance_ ? 1 : 0,
                  optimal );

    return optimal;
}

/*-------------------------------------------------------------------*/
AngleDeg
ReceiverIntelligence::computeFaceAngle( const ReceiveContext & ctx,
                                         const Vector2D & target_point )
{
    // 优先面向进攻方向
    // 如果接球点在进攻半场,面向对方球门
    // 否则面向接球点方向和有防守压力的反方向之间

    if ( ctx.is_scoring_chance_ )
    {
        // 得分机会:面向对方球门
        return AngleDeg( 0.0 );  // 面向对方半场 (X 轴正方向)
    }

    // 有压力时:背对最近对手,面对接球方向
    if ( ctx.near_opp_count_ > 0 )
    {
        Vector2D to_target = target_point - ctx.self_pos_;
        double dist = to_target.r();
        if ( dist < 0.01 )
        {
            return AngleDeg( 0.0 );
        }

        Vector2D nearest_opp = ctx.near_opp_positions_[0];
        double opp_dist = nearest_opp.dist( ctx.self_pos_ );

        if ( opp_dist < PRESSURE_DIST_CRITICAL + 1.0 )
        {
            // 对方很近:面朝接球方向但偏向远离对手
            Vector2D away_from_opp = ctx.self_pos_ - nearest_opp;
            Vector2D face_dir = to_target.setLengthVector( 0.7 ) + away_from_opp.setLengthVector( 0.3 );
            return face_dir.th();
        }
    }

    // 默认:面朝接球方向
    Vector2D to_target = target_point - ctx.self_pos_;
    if ( to_target.r() < 0.01 )
    {
        return AngleDeg( 0.0 );
    }
    return to_target.th();
}

/*-------------------------------------------------------------------*/
Vector2D
ReceiverIntelligence::computeFirstTouchDirection( const ReceiveContext & ctx )
{
    // 第一触应该将球推向:
    // 1. 远离最近对手的方向
    // 2. 朝向进攻方向

    Vector2D target_dir( 1.0, 0.0 );  // 默认向进攻方向

    if ( ctx.near_opp_count_ > 0 )
    {
        // 找到最近对手
        const Vector2D & nearest_opp = ctx.near_opp_positions_[0];
        Vector2D opp_dir = ctx.heard_pos_ - nearest_opp;
        double opp_dist = opp_dir.r();

        if ( opp_dist < PRESSURE_DIST_THRESH && opp_dist > 0.01 )
        {
            // 远离对手 + 偏向进攻
            Vector2D away_from_opp = opp_dir.setLengthVector( 1.0 );
            target_dir = away_from_opp * 0.6 + Vector2D( 1.0, 0.0 ) * 0.4;
            target_dir.setLength( 1.0 );
        }
    }

    // 得分机会:优先朝球门
    if ( ctx.is_scoring_chance_ )
    {
        Vector2D goal_center( ServerParam::i().pitchHalfLength(), 0.0 );
        Vector2D to_goal = goal_center - ctx.heard_pos_;
        if ( to_goal.r() > 0.01 )
        {
            return to_goal.setLengthVector( 1.0 );
        }
    }

    return target_dir;
}

/*-------------------------------------------------------------------*/
double
ReceiverIntelligence::estimateBallETA( const Vector2D & ball_pos,
                                       const Vector2D & ball_vel,
                                       const Vector2D & target )
{
    // 简化估算:假设球以当前速度做匀减速运动
    // 实际球的衰减系数约为 0.94 每周期

    if ( ball_vel.r() < 0.01 )
    {
        // 没有球速信息,基于距离粗略估算
        double dist = ball_pos.dist( target );
        if ( dist < 1.0 ) return 1.0;
        // 假设典型传球速度约 2.5 m/s, 衰减 0.94
        return dist / 2.5 * 1.5;  // 粗略估算
    }

    const double decay = ServerParam::i().ballDecay(); // 约 0.94
    double dist = ball_pos.dist( target );
    double speed = ball_vel.r();
    double eta = 0.0;

    // 模拟球运动直到到达目标距离
    Vector2D pos = ball_pos;
    Vector2D vel = ball_vel;
    for ( int i = 0; i < 200; ++i )
    {
        if ( pos.dist( target ) < 0.8 )
        {
            eta = static_cast< double >( i );
            break;
        }
        pos += vel;
        vel *= decay;
    }

    if ( eta < 0.01 )
    {
        eta = 100.0;  // 无法到达,设一个大值
    }

    return eta;
}

/*-------------------------------------------------------------------*/
double
ReceiverIntelligence::computeUrgency( const ReceiveContext & ctx )
{
    double urgency = 0.0;

    // 时间紧迫
    if ( ctx.ball_eta_ < BALL_ETA_URGENT_THRESH )
    {
        urgency += 0.5 * ( 1.0 - ctx.ball_eta_ / BALL_ETA_URGENT_THRESH );
    }

    // 对手压力
    double max_pressure = 0.0;
    for ( int i = 0; i < ctx.near_opp_count_; ++i )
    {
        double opp_dist = ctx.near_opp_positions_[i].dist( ctx.heard_pos_ );
        if ( opp_dist < PRESSURE_DIST_THRESH )
        {
            double pressure = 1.0 - opp_dist / PRESSURE_DIST_THRESH;
            max_pressure = std::max( max_pressure, pressure );
        }
    }
    urgency += max_pressure * 0.4;

    // 得分机会
    if ( ctx.is_scoring_chance_ )
    {
        urgency += 0.1;
    }

    // 我们在对手后到达球→非常急迫
    if ( ctx.self_min_ >= ctx.opp_min_ && ctx.opp_min_ < 15 )
    {
        urgency = std::max( urgency, 0.8 );
    }

    return std::min( 1.0, urgency );
}
