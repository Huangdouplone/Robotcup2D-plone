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
#include <utility>
#include <vector>

using namespace rcsc;

// Constant definitions
// 中文：常量定义
namespace {
const double SHIELD_DISTANCE = 1.5;
// Minimum distance to opponent while blocking (meters)
// 中文：卡位时与对手保持的最小距离（米）
const double BALL_ETA_URGENT_THRESH = 6;
// Considered urgent if below this cycle count
// 中文：小于此周期数则视为急迫
const double BALL_ETA_COMFORT_THRESH = 15;
// Above this many cycles, stamina can be conserved
// 中文：大于此周期数则可以节省体力
const double PRESSURE_DIST_THRESH = 5.0;
// Opponent within this distance is treated as pressure
// 中文：对手在此距离内视为压力
const double PRESSURE_DIST_CRITICAL = 3.0;
// Opponent within this distance is treated as a serious threat
// 中文：对手在此距离内视为严重威胁
const double SCORING_ZONE_X = 30.0;
// X threshold of scoring zone
// 中文：得分区域的 X 阈值
const double SCORING_ZONE_Y = 20.0;
// Y threshold of scoring zone
// 中文：得分区域的 Y 阈值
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

    // Ball info
    // 中文：球信息
    ctx.ball_pos_ = ball.pos();
    ctx.ball_vel_ = ball_vel;

    // own info
    // 中文：自身信息
    ctx.self_pos_ = self.pos();
    ctx.self_vel_ = self.vel();
    ctx.self_stamina_ = self.stamina();
    ctx.max_dash_power_ = ServerParam::i().maxDashPower();
    ctx.kickable_area_ = self.playerType().kickableArea();
    ctx.self_unum_ = self.unum();

    // Interception table
    // 中文：截球表
    ctx.self_min_ = wm.interceptTable()->selfReachCycle();
    ctx.opp_min_ = wm.interceptTable()->opponentReachCycle();

    // Ball arrival time estimate
    // 中文：球到达时间估算
    ctx.ball_eta_ = estimateBallETA( ctx.ball_pos_, ctx.ball_vel_, heard_pos );

    // Collect nearby opponents - nearest 5 TO THE RECEIVE POINT
    // 中文：收集附近对手 — 距接球点最近的 5 个
    // Fix: was opponentsFromSelf() (nearest to SELF). When the receive point
    // is far from the current position, the opponents who actually threaten
    // the reception were often not in this set at all, so shielding blocked
    // the wrong players. Anchor the set to the receive point.
    // 中文：修复：原为 opponentsFromSelf()（距自身最近）。接球点离自身较远时，
    // 真正威胁接球的对手根本不集合里，卡位挡错了人。改为以接球点为锚。
    {
        ctx.near_opp_positions_.clear();
        std::vector< std::pair< double, Vector2D > > opps_near_target;
        opps_near_target.reserve( wm.opponents().size() );
        const PlayerCont & opps = wm.opponents();
        for ( PlayerCont::const_iterator it = opps.begin();
              it != opps.end();
              ++it )
        {
            const double d = it->pos().dist( heard_pos );
            if ( d < 20.0 )
            {
                opps_near_target.push_back( std::make_pair( d, it->pos() + it->vel() ) );
            }
        }
        std::sort( opps_near_target.begin(), opps_near_target.end(),
                   []( const std::pair< double, Vector2D > & a,
                       const std::pair< double, Vector2D > & b )
                   { return a.first < b.first; } );
        const int count = static_cast< int >( std::min( size_t( 5 ),
                                                        opps_near_target.size() ) );
        for ( int i = 0; i < count; ++i )
        {
            ctx.near_opp_positions_.push_back( opps_near_target[i].second );
        }
        ctx.near_opp_count_ = count;
    }

    // Scoring chance check
    // 中文：得分机会判断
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

    // 1. urgency assessment
    // 中文：─── 1. 急迫度评估 ───
    plan.urgency_ = computeUrgency( ctx );

    // 2. determine whether to intercept
    // 中文：─── 2. 判断是否需要截球 ───
    // If the ball is already very close, intercept directly
    // 中文：如果球已经很近,直接截球
    if ( ctx.self_min_ < 6 && ctx.ball_pos_.dist( ctx.self_pos_ ) < 10.0 )
    {
        plan.should_intercept_ = true;
        plan.optimal_position_ = ctx.ball_pos_;
        // Interception does not require optimal position
        // 中文：截球不需要optimal位置
        plan.optimal_dash_power_ = ctx.max_dash_power_;
        plan.use_shield_position_ = false;
        return plan;
    }

    // If we can reach the ball before the opponent, intercept directly
    // 中文：如果我们在对手之前能到达球,直接截球
    // Ball-speed fix (2026-08-16 logs): a fast incoming ball (2+ speed) is
    // only kickable for 1-2 cycles and blows past a receiver waiting at the
    // final target. Meet fast balls EARLY on their path, and allow a small
    // margin even when the opponent is nominally quicker — fast balls are
    // hard for them to control too, so the second ball falls to us.
    // 中文：球速修复（2026-08-16 日志）：高球速来球可踢窗口仅 1-2 周期，
    // 在终点等球必然被穿。快球要早上球路拦截；对手名义上先到也允许
    // 小余量 —— 他们同样难停快球，二点球归我们。
    {
        const double incoming_speed = ctx.ball_vel_.r();
        const int fast_margin = ( incoming_speed > 1.8 ) ? 2 : 0;
        if ( ctx.self_min_ < ctx.opp_min_ + fast_margin
             && ctx.self_min_ < 12 )
        {
            plan.should_intercept_ = true;
            // Predicted ball position at our arrival (geometric decay),
            // NOT the ball's current position — for fast balls the two are
            // far apart, and the old code anchored everything to "now".
            // 中文：用到达时刻的预测球位（几何衰减），而非球当前位置 ——
            // 快球的两者相距甚远，旧代码锚在"现在"。
            const double decay = ServerParam::i().ballDecay();
            const int n = std::max( 1, ctx.self_min_ );
            const double travel = incoming_speed
                * ( 1.0 - std::pow( decay, n ) ) / ( 1.0 - decay );
            if ( incoming_speed > 1e-6 )
            {
                const Vector2D dir = ctx.ball_vel_ / incoming_speed;
                plan.optimal_position_ = ctx.ball_pos_ + dir * travel;
            }
            else
            {
                plan.optimal_position_ = ctx.ball_pos_;
            }
            plan.optimal_dash_power_ = computeOptimalDashPower( ctx );
            plan.use_shield_position_ = false;
            return plan;
        }
    }

    // 3. position to block interception
    // 中文：─── 3. 卡位防截定位 ───
    // Only enable blocking when an opponent is near the receive point and not in direct intercept mode
    // 中文：只有当有对手在接球点附近,且不在直接截球模式下,才启用卡位
    // v5.1: Scoring chance bypass — go directly to ball landing point
    // 中文：v5.1: 得分机会短路 — 直冲接球落点，不计算卡位
    if ( ctx.is_scoring_chance_ )
    {
        plan.optimal_position_ = ctx.heard_pos_;
        plan.use_shield_position_ = false;
    }
    else
    {
        Vector2D shield_pos = computeShieldPosition( ctx );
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
    }

    // 4. stamina strategy
    // 中文：─── 4. 体力策略 ───
    plan.optimal_dash_power_ = computeOptimalDashPower( ctx );

    // 5. face angle
    // 中文：─── 5. 面向角度 ───
    plan.face_angle_ = computeFaceAngle( ctx, plan.optimal_position_ );

    // 6. pre-plan first-touch direction
    // 中文：─── 6. 第一触方向预规划 ───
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
        return ctx.heard_pos_;
        // No nearby opponent, no need to position
        // 中文：没有附近对手,无需卡位
    }

    const Vector2D & target = ctx.heard_pos_;

    // Find opponent nearest to receive point
    // 中文：找到距离接球点最近的对手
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

    // If the nearest opponent is also far, no need to block
    // 中文：如果最近的对手也较远,不需要卡位
    if ( min_opp_dist > PRESSURE_DIST_THRESH + 2.0 )
    {
        return target;
    }

    // Compute blocking position: stand on line between target and nearest_opp, biased toward target
    // 中文：计算卡位位置：站在 target 和 nearest_opp 的连线上,偏向 target 一侧
    // This blocks opponents from reaching the receiver point directly
    // 中文：这样可以阻挡对手直接到达接球点
    Vector2D opp_to_target = target - nearest_opp;
    double opp_to_target_dist = opp_to_target.r();

    if ( opp_to_target_dist < 0.01 )
    {
        // Opponent already on the receive point -> shift toward the ball
        // 中文：对手已经在接球点上,向球的方向偏移
        Vector2D ball_to_target = target - ctx.ball_pos_;
        double shift_dist = SHIELD_DISTANCE;
        return target + ball_to_target.setLengthVector( shift_dist );
    }

    // Shift toward the opponent by some distance (stand between the ball arrival point and the opponent)
    // 中文：向对手方向偏移一段距离（站在球到达点和对手之间）
    double shift_amount = std::min( SHIELD_DISTANCE, opp_to_target_dist * 0.3 );
    Vector2D shield_pos = target - opp_to_target.setLengthVector( shift_amount );

    // Boundary check
    // 中文：边界检查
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
    // position category (unified mapping in fm::posCategory)
    // 中文：─── 位置类别 (统一映射见 fm::posCategory) ───
    int pos_cat = static_cast< int >( fm::posCategory( ctx.self_unum_ ) );

    const double stamina_rate = ctx.self_stamina_ / ServerParam::i().staminaMax();
    const double dist_to_target = ctx.self_pos_.dist( ctx.heard_pos_ );

    // --- Delegate to StaminaManager v4.0 ---
    // 中文：─── 委托 StaminaManager v4.0 ───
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
    // Face the attacking direction first
    // 中文：优先面向进攻方向
    // If the receive point is in the attacking half, face the opponent goal
    // 中文：如果接球点在进攻半场,面向对方球门
    // Otherwise face between the receive-point direction and the direction away from defensive pressure
    // 中文：否则面向接球点方向和有防守压力的反方向之间

    if ( ctx.is_scoring_chance_ )
    {
        // Scoring chance: face opponent goal
        // 中文：得分机会:面向对方球门
        return AngleDeg( 0.0 );
        // Face opponent half (positive X).
        // 中文：面向对方半场 (X 轴正方向)
    }

    // Under pressure: back to nearest opponent, facing receiving direction
    // 中文：有压力时:背对最近对手,面对接球方向
    if ( ctx.near_opp_count_ > 0 )
    {
        Vector2D to_target = target_point - ctx.self_pos_;
        double dist = to_target.r();
        if ( dist < 0.01 )
        {
            return AngleDeg( 0.0 );
        }

        // Fix: the set is now sorted by distance to the RECEIVE POINT, so [0]
        // is not necessarily the opponent nearest to SELF. Re-scan for the
        // one nearest to self before using it for facing pressure.
        // 中文：修复：集合现按距接球点排序，[0] 未必是离自身最近的对手。
        // 用于面向压力判断前需重扫距自身最近者。
        Vector2D nearest_opp = ctx.near_opp_positions_[0];
        {
            double best_d = nearest_opp.dist( ctx.self_pos_ );
            for ( int i = 1; i < ctx.near_opp_count_; ++i )
            {
                const double d = ctx.near_opp_positions_[i].dist( ctx.self_pos_ );
                if ( d < best_d )
                {
                    best_d = d;
                    nearest_opp = ctx.near_opp_positions_[i];
                }
            }
        }
        double opp_dist = nearest_opp.dist( ctx.self_pos_ );

        if ( opp_dist < PRESSURE_DIST_CRITICAL + 1.0 )
        {
            // Opponent very close: face receive direction but steer away from opponent
            // 中文：对方很近:面朝接球方向但偏向远离对手
            Vector2D away_from_opp = ctx.self_pos_ - nearest_opp;
            Vector2D face_dir = to_target.setLengthVector( 0.7 ) + away_from_opp.setLengthVector( 0.3 );
            return face_dir.th();
        }
    }

    // Default: face receiver.
    // 中文：默认:面朝接球方向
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
    // first touch should push ball toward:
    // 中文：第一触应该将球推向:
    // 1. away from nearest opponent
    // 中文：1. 远离最近对手的方向
    // 2. face attacking direction
    // 中文：2. 朝向进攻方向

    Vector2D target_dir( 1.0, 0.0 );
    // Default: toward attack direction.
    // 中文：默认向进攻方向

    if ( ctx.near_opp_count_ > 0 )
    {
        // Find nearest opponent
        // 中文：找到最近对手
        const Vector2D & nearest_opp = ctx.near_opp_positions_[0];
        Vector2D opp_dir = ctx.heard_pos_ - nearest_opp;
        double opp_dist = opp_dir.r();

        if ( opp_dist < PRESSURE_DIST_THRESH && opp_dist > 0.01 )
        {
            // Far from opponents + biased toward attack
            // 中文：远离对手 + 偏向进攻
            Vector2D away_from_opp = opp_dir.setLengthVector( 1.0 );
            target_dir = away_from_opp * 0.6 + Vector2D( 1.0, 0.0 ) * 0.4;
            target_dir.setLength( 1.0 );
        }
    }

    // Scoring chance: prefer toward goal
    // 中文：得分机会:优先朝球门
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
    // simplified estimate: assume ball decelerates uniformly at current speed
    // 中文：简化估算:假设球以当前速度做匀减速运动
    // Actual ball decay factor is about 0.94 per cycle
    // 中文：实际球的衰减系数约为 0.94 每周期

    if ( ball_vel.r() < 0.01 )
    {
        // No ball velocity info, rough estimate based on distance
        // 中文：没有球速信息,基于距离粗略估算
        double dist = ball_pos.dist( target );
        if ( dist < 1.0 ) return 1.0;
        // Assume typical pass speed ~2.5 m/s, decay 0.94
        // 中文：假设典型传球速度约 2.5 m/s, 衰减 0.94
        return dist / 2.5 * 1.5;
        // rough estimate
        // 中文：粗略估算
    }

    const double decay = ServerParam::i().ballDecay();
    // approx 0.94
    // 中文：约 0.94
    double dist = ball_pos.dist( target );
    double speed = ball_vel.r();
    // Fix: eta sentinel is now -1 — with the old 0.0 init, a ball ALREADY at
    // the target (loop breaks at i=0, eta=0) fell into the "unreachable"
    // branch and became 100, so the receiver slowed down exactly when the
    // ball arrived.
    // 中文：修复：哨兵值改为 -1 —— 原 0.0 初始化下，球已到位（i=0 即命中，
    // eta=0）会落入"不可达"分支变成 100，接球者恰好在球到时减速。
    double eta = -1.0;

    // Simulate ball motion until target distance reached
    // 中文：模拟球运动直到到达目标距离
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

    if ( eta < 0.0 )
    {
        eta = 100.0;
        // Unreachable, set a large value
        // 中文：无法到达,设一个大值
    }

    return eta;
}

/*-------------------------------------------------------------------*/
double
ReceiverIntelligence::computeUrgency( const ReceiveContext & ctx )
{
    double urgency = 0.0;

    // Time critical
    // 中文：时间紧迫
    if ( ctx.ball_eta_ < BALL_ETA_URGENT_THRESH )
    {
        urgency += 0.5 * ( 1.0 - ctx.ball_eta_ / BALL_ETA_URGENT_THRESH );
    }

    // Opponent pressure
    // 中文：对手压力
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

    // Scoring chance
    // 中文：得分机会
    if ( ctx.is_scoring_chance_ )
    {
        urgency += 0.1;
    }

    // We arrive at ball after opponent -> very urgent
    // 中文：我们在对手后到达球→非常急迫
    if ( ctx.self_min_ >= ctx.opp_min_ && ctx.opp_min_ < 15 )
    {
        urgency = std::max( urgency, 0.8 );
    }

    return std::min( 1.0, urgency );
}
