// -*-c++-*-

/*!
  \file tactical_helpers.cpp
  \brief 防守战术辅助函数实现 — 全部基于 WorldModel 局部感知

  所有计算仅使用:
  - wm.ball().pos() — 球的可见位置
  - wm.teammates() / wm.opponents() — 可见球员
  - wm.interceptTable() — 拦截表
  - Strategy::i().getPosition() — 阵型位置
  - ServerParam — 场地参数

  无任何"全知"数据源。
*/

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "tactical_helpers.h"

#include "strategy.h"

#include <rcsc/player/world_model.h>
#include <rcsc/player/intercept_table.h>
#include <rcsc/player/player_object.h>
#include <rcsc/common/server_param.h>
#include <rcsc/common/logger.h>
#include <rcsc/geom/vector_2d.h>
#include <rcsc/geom/angle_deg.h>

#include <cmath>
#include <algorithm>

using namespace rcsc;

namespace tactical {

/*-------------------------------------------------------------------*/
/*!
  1. getDefensiveLineX — 统一防线 X 坐标

  所有后卫/DM 使用同一公式，保证防线水平对齐。
  新公式 (07-18): 70% 球门 + 30% 阵型锚点，确保 CB 始终在禁区前沿，
  与门将保持 ≤25m 距离（消除 39m 真空带）。
  越位陷阱: 球在中前场 → 前推
  深度防守: 球在我方极深位 → 收缩
*/
double
getDefensiveLineX( const WorldModel & wm,
                   double ball_x )
{
    const ServerParam & SP = ServerParam::i();
    const double goal_x = -SP.pitchHalfLength();
    // our goal line
    // 中文：我方球门线
    const double pen_len = SP.penaltyAreaLength();
    // 16.5m
    // 中文：16.5 米

    // Use mean formation X of all defenders (unum 2-5) as anchor
    // 中文：取所有后卫 (unum 2-5) 的阵型 X 均值作为锚点
    double anchor_x = 0.0;
    int cb_count = 0;
    for ( int unum = 2; unum <= 5; ++unum )
    {
        Vector2D pos = Strategy::i().getPosition( unum );
        anchor_x += pos.x;
        ++cb_count;
    }
    if ( cb_count > 0 )
    {
        anchor_x /= cb_count;
    }

    // Base formula: 80% formation anchor + 20% goal + forward offset
    // 中文：基础公式: 80% 阵型锚点 + 20% 球门 + 前推偏移
    // v12.9 FIX-1: REVERT P2-3. High line (anchor*0.70+goal*0.30+8) caused CB at x=-15,
    // 中文：v12.9 FIX-1: 回退 P2-3。高防线导致 CB 在 x=-15，
    // opponent through passes exploited 35m gap behind. Restore safe depth.
    // 中文：对手直塞打穿身后 35m 空间。恢复安全深度。
    double line_x = anchor_x * 0.80 + goal_x * 0.20 + 5.0;
    // v12.9 FIX-1: restored from v5.1 (was anchor*0.70+goal*0.30+8 in v12.7)
    // 中文：v12.9 FIX-1: 恢复 v5.1 值（v12.7 为 anchor*0.70+goal*0.30+8）

    // Ball influence: pull line slightly toward ball, but capped
    // 中文：球位影响: 轻微拉向球方向，但有上限
    // v13 FIX-5: Reduced from 0.20 to 0.10 (less forward drift)
    // 中文：v13 FIX-5: 从 0.20 降到 0.10（减少前移漂移）
    const double ball_influence = std::max( -pen_len, std::min( pen_len, ball_x ) );
    line_x += ball_influence * 0.10;

    // v13 FIX-5: REMOVED offside trap logic. 23 through passes in 0-32 match prove
    // 中文：v13 FIX-5: 移除越位陷阱逻辑。0-32 比赛中 23 次直塞证明
    // the trap is completely ineffective against YuShan's pace. CBs stay deep.
    // 中文：越位陷阱对 YuShan 的速度完全无效。CB 保持深度。
    // (was: ball_x>10 → +8.25m, ball_x>-5 → +4.125m — pushed CB to x=-17!)
    // 中文：（原：ball_x>10 → +8.25m，ball_x>-5 → +4.125m — 把 CB 推到 x=-17！）

    // v13 FIX-5: HARD CAP — defensive line never higher than x=-25
    // 中文：v13 FIX-5: 硬封顶 — 防线绝不超过 x=-25
    // P0-A (07-23): 封顶 -25→-27，防线整体压深 2m，闭合 CB-GK 真空（实测 27.9m）、
    //               压缩身后可被 YuShan 直塞/速度利用的空间。丢球瞬间最近外场防守 12.1m，
    //               本改动使 CB 静息位从 ~-20.6 沉向 ~-27，减小真空至 ~20m。
    if ( line_x > -27.0 )
    {
        line_x = -27.0;
    }

    // Deep defense: ball deep in our half → contract toward goal
    // 中文：深度防守: 球在我方深处 → 向球门收缩
    if ( ball_x < -SP.pitchHalfLength() * 0.6 )
    {
        line_x = anchor_x * 0.90 + goal_x * 0.10 + 2.0;
    }

    // Clamp: line must be behind ball, within reasonable range
    // 中文：钳制: 防线必须在球后方，且在合理范围内
    line_x = std::min( line_x, ball_x - 5.0 );
    // at least 5m behind ball
    // 中文：至少在球后方 5 米
    line_x = std::max( line_x, goal_x + 5.0 );
    // never on goal line
    // 中文：绝不在球门线上
    line_x = std::min( line_x, SP.pitchHalfLength() * 0.3 );
    // cap at ~15m
    // 中文：上限约 15 米

    return line_x;
}

/*-------------------------------------------------------------------*/
/*!
  2. getDefensiveShiftY — 防线横向平移量

  防线整体向球侧平移，压缩有球侧空间。
  平移量 = ball_y * 0.3, clamp [-8, 8]
*/
double
getDefensiveShiftY( const WorldModel & wm )
{
    const double ball_y = wm.ball().pos().y;

    // Shift amount: 30% of ball Y, max 8m
    // 中文：平移量: 球 Y 的 30%, 最大 8m
    double shift = ball_y * 0.3;
    shift = std::max( -8.0, std::min( 8.0, shift ) );

    return shift;
}

/*-------------------------------------------------------------------*/
/*!
  3. getWeakSideTuckOffset — 弱侧内收偏移

  远离球的后卫向中路收缩。
  收缩量 = (球到该侧距离 / 场地半宽) * 最大内收量
  球在同侧 → 不内收; 球在对侧 → 最大内收 6m
*/
double
getWeakSideTuckOffset( const WorldModel & wm,
                       int self_unum,
                       double home_y )
{
    const double ball_y = wm.ball().pos().y;

    // Decide which side this defender is on
    // 中文：判断该后卫在哪一侧
    // unum 4 = left back (home_y < 0), unum 5 = right back (home_y > 0)
    // 中文：unum 4 = 左后卫 (home_y < 0), unum 5 = 右后卫 (home_y > 0)
    // unum 2,3 = CB, no need to tuck in (already central)
    // 中文：unum 2,3 = CB, 不需要内收 (在中路)
    if ( self_unum == 2 || self_unum == 3 )
    {
        return 0.0;
        // CB does not tuck in
        // 中文：CB 不内收
    }

    // Decide whether ball is on the same side as this defender
    // 中文：判断球是否在该后卫的同侧
    const bool is_left_sb = ( self_unum == 4 );
    const bool ball_on_my_side = is_left_sb ? ( ball_y < 0.0 ) : ( ball_y > 0.0 );

    if ( ball_on_my_side )
    {
        return 0.0;
        // Ball on same side, no need to tuck in
        // 中文：球在同侧，不需要内收
    }

    // Ball on weak side -> tuck in toward center
    // 中文：球在弱侧 → 向中路内收
    // Inward shift proportional to ball distance to that side
    // 中文：内收量与球到该侧的距离成正比
    const double ball_dist_to_my_side = std::abs( ball_y - home_y );
    const double max_tuck = 6.0;
    // Max inward shift 6m
    // 中文：最大内收 6m
    const double pitch_half_width = ServerParam::i().pitchHalfWidth();
    // 34m
    // 中文：34 米

    // Normalize: max tuck-in when ball at farthest point on other side
    // 中文：归一化: 球在场地另一侧最远处时内收最大
    double tuck_ratio = std::min( 1.0, ball_dist_to_my_side / pitch_half_width );
    double tuck_offset = tuck_ratio * max_tuck;

    // Direction: toward ball side (i.e. toward center)
    // 中文：方向: 向球侧 (即向中路方向)
    // Left back (home_y < 0): tuck in = positive direction (+y)
    // 中文：左后卫 (home_y < 0): 内收 = 正方向 (+y)
    // Right side back (home_y > 0): tuck in = negative direction (-y)
    // 中文：右后卫 (home_y > 0): 内收 = 负方向 (-y)
    if ( is_left_sb )
    {
        tuck_offset = std::min( tuck_offset, -home_y );
        // Do not exceed the center lane
        // 中文：不超过中路
    }
    else
    {
        tuck_offset = -std::min( tuck_offset, home_y );
        // Do not exceed the center lane
        // 中文：不超过中路
    }

    return tuck_offset;
}

/*-------------------------------------------------------------------*/
/*!
  4. getDefensiveSpacing — 后卫间距

  计算指定后卫到最近的后卫队友 (unum 2-5, 排除自己) 的距离。
  用于检测防线是否出现过大空隙。
*/
double
getDefensiveSpacing( const WorldModel & wm,
                     int self_unum )
{
    const Vector2D self_pos = wm.self().pos();
    double min_dist = 999.0;

    // Iterate visible teammates
    // 中文：遍历可见队友
    for ( auto & mate : wm.teammates() )
    {
        const int mate_unum = mate.unum();
        // Consider only defenders (unum 2-5), excluding self
        // 中文：只看后卫 (unum 2-5), 排除自己
        if ( mate_unum < 2 || mate_unum > 5 ) continue;
        if ( mate_unum == self_unum ) continue;
        if ( mate.posCount() > 10 ) continue;
        // Position info too old
        // 中文：位置信息太旧

        double dist = self_pos.dist( mate.pos() );
        if ( dist < min_dist )
        {
            min_dist = dist;
        }
    }

    return min_dist;
}

/*-------------------------------------------------------------------*/
/*!
  5. countOpponentsInZone — 区域对手计数

  统计可见范围内距 center 在 radius 以内的对手数量。
*/
int
countOpponentsInZone( const WorldModel & wm,
                      const Vector2D & center,
                      double radius )
{
    int count = 0;
    const double r2 = radius * radius;

    for ( auto & opp : wm.opponents() )
    {
        if ( opp.posCount() > 10 ) continue;
        // Position too old
        // 中文：位置太旧
        const double dx = opp.pos().x - center.x;
        const double dy = opp.pos().y - center.y;
        if ( dx * dx + dy * dy <= r2 )
        {
            ++count;
        }
    }

    return count;
}

/*-------------------------------------------------------------------*/
/*!
  6. countTeammatesInZone — 区域队友计数

  统计可见范围内距 center 在 radius 以内的队友数量 (含自己)。
*/
int
countTeammatesInZone( const WorldModel & wm,
                      const Vector2D & center,
                      double radius )
{
    int count = 0;
    const double r2 = radius * radius;

    // Include self
    // 中文：包含自己
    {
        const double dx = wm.self().pos().x - center.x;
        const double dy = wm.self().pos().y - center.y;
        if ( dx * dx + dy * dy <= r2 )
        {
            ++count;
        }
    }

    for ( auto & mate : wm.teammates() )
    {
        if ( mate.posCount() > 10 ) continue;
        const double dx = mate.pos().x - center.x;
        const double dy = mate.pos().y - center.y;
        if ( dx * dx + dy * dy <= r2 )
        {
            ++count;
        }
    }

    return count;
}

/*-------------------------------------------------------------------*/
/*!
  7. isDefensiveOverload — 区域过载检测

  区域内对手比队友多 >= 2 人视为过载。
*/
bool
isDefensiveOverload( const WorldModel & wm,
                     const Vector2D & center,
                     double radius )
{
    int opps = countOpponentsInZone( wm, center, radius );
    int mates = countTeammatesInZone( wm, center, radius );

    return ( opps - mates ) >= 2;
}

/*-------------------------------------------------------------------*/
/*!
  8. getCounterAttackTarget — 反击目标位置

  断球后寻找反击方向:
  - 找对手防线最薄弱的区域 (对手密度最低的前场区域)
  - 目标在对方半场, 偏向对手防守空当

  方法: 将对方半场分为 3 条通道 (左/中/右),
  找对手最少的通道, 在该通道内选择前插目标点。
*/
Vector2D
getCounterAttackTarget( const WorldModel & wm,
                        const Vector2D & ball_pos )
{
    const double pitch_half_length = ServerParam::i().pitchHalfLength(); // 52.5
    const Vector2D their_goal( pitch_half_length, 0.0 );

    // Three lanes: left (y<-11), center (-11~11), right (y>11)
    // 中文：三条通道: 左(y<-11), 中(-11~11), 右(y>11)
    const double channel_half_width = 11.0;
    Vector2D channel_centers[3] = {
        Vector2D( 30.0, -20.0 ),
        // Left channel
        // 中文：左通道
        Vector2D( 35.0,   0.0 ),
        // Central corridor
        // 中文：中通道
        Vector2D( 30.0,  20.0 )
        // Right channel
        // 中文：右通道
    };

    int channel_opps[3] = { 0, 0, 0 };

    // count opponents in each channel
    // 中文：统计每条通道内的对手数量
    for ( auto & opp : wm.opponents() )
    {
        if ( opp.posCount() > 10 ) continue;
        if ( opp.pos().x < 0.0 ) continue;
        // Consider only opponents in the opponent's half
        // 中文：只看对方半场的对手

        const double oy = opp.pos().y;
        if ( oy < -channel_half_width )
            ++channel_opps[0];
        else if ( oy > channel_half_width )
            ++channel_opps[2];
        else
            ++channel_opps[1];
    }

    // Find path with fewest opponents
    // 中文：找对手最少的通道
    int best_channel = 1;
    // Default central channel.
    // 中文：默认中通道
    int min_opps = channel_opps[1];
    for ( int c = 0; c < 3; ++c )
    {
        if ( channel_opps[c] < min_opps )
        {
            min_opps = channel_opps[c];
            best_channel = c;
        }
    }

    // Target point: within best corridor, 15-25m ahead of ball, biased toward opponent goal
    // 中文：目标点: 在最佳通道内, 球前方 15-25m, 偏向对方球门
    Vector2D target = channel_centers[best_channel];

    // X: ~20m ahead of the ball, but not within 15m of opponent goal
    // 中文：X: 球前方约 20m, 但不超过对方球门前 15m
    // Fix: removed a dead std::max(target, ball_x+10) — the first operand was
    // always ball_x+20, so the max never changed anything.
    // 中文：修复：删除无意义的 std::max —— 前一操作数恒为 ball_x+20，max 永不生效
    double target_x = ball_pos.x + 20.0;
    target_x = std::min( target_x, pitch_half_length - 15.0 );
    target.x = target_x;

    // Y: lane center, slightly pulled by ball Y
    // 中文：Y: 通道中心, 但受球 Y 位置轻微吸引
    double target_y = target.y * 0.7 + ball_pos.y * 0.3;
    target.y = target_y;

    return target;
}

/*-------------------------------------------------------------------*/
/*!
  9. getCounterPressUrgency — 反抢紧迫度

  丢球后判断是否需要立即反抢。
  紧迫度基于:
  - 球附近对手数量 (对手少 → 反抢成功率高)
  - 球附近队友数量 (队友多 → 反抢更有价值)
  - 距球距离 (近 → 更紧迫)
  - 球的位置 (在前场丢球 → 更紧迫, 因为离对方球门近)
  - 比赛局势 (落后 → 更紧迫)

  返回 0.0~1.0:
    0.0 = 不反抢, 回防落位
    0.5 = 适度反抢
    1.0 = 全力反抢
*/
double
getCounterPressUrgency( const WorldModel & wm,
                        int self_unum )
{
    const Vector2D ball_pos = wm.ball().pos();
    const Vector2D self_pos = wm.self().pos();
    const double self_ball_dist = self_pos.dist( ball_pos );

    // Condition 1: too far from ball (> 22m) -> not worth counter-pressing
    // 中文：条件 1: 距球太远 (> 22m) → 不值得反抢（v5.1: 从 15m 扩到 22m，覆盖 13m 真空）
    if ( self_ball_dist > 22.0 )
    {
        return 0.0;
    }

    // Condition 2: opponent has possession and ball moving away fast -> fall back
    // 中文：条件 2: 对手已经控球且球在快速远离 → 回防
    if ( wm.existKickableOpponent() )
    {
        const double ball_speed = wm.ball().vel().r();
        if ( ball_speed > 2.0 && self_ball_dist > 8.0 )
        {
            return 0.0;
            // Opponent has possession and ball is fast -> give up the counter-press
            // 中文：对手已控球且球速快, 放弃反抢
        }
    }

    // Base urgency: closer to the ball -> more urgent
    // 中文：基础紧迫度: 距球越近越紧迫
    double urgency = 1.0 - ( self_ball_dist / 15.0 );

    // Factor 1: opponents near ball (fewer -> higher win-back chance)
    // 中文：修正 1: 球附近对手数量 (对手少 → 反抢成功率高)
    int nearby_opps = countOpponentsInZone( wm, ball_pos, 10.0 );
    if ( nearby_opps == 0 ) urgency += 0.2;
    else if ( nearby_opps == 1 ) urgency += 0.1;
    else if ( nearby_opps >= 3 ) urgency -= 0.2;

    // Factor 2: teammates near ball (more -> win-back more valuable)
    // 中文：修正 2: 球附近队友数量 (队友多 → 反抢更有价值)
    int nearby_mates = countTeammatesInZone( wm, ball_pos, 10.0 );
    if ( nearby_mates >= 3 ) urgency += 0.15;
    else if ( nearby_mates >= 2 ) urgency += 0.1;
    else if ( nearby_mates <= 1 ) urgency -= 0.1;

    // Factor 3: ball in attacking third -> win-back more valuable (closer to opp goal)
    // 中文：修正 3: 球在前场 → 反抢更有价值 (离对方球门近)
    if ( ball_pos.x > 20.0 )
    {
        urgency += 0.15;
    }
    else if ( ball_pos.x > 0.0 )
    {
        urgency += 0.05;
    }

    // Factor 4: game situation (behind -> more urgent)
    // 中文：修正 4: 比赛局势 (落后 → 更紧迫)
    int our_score = wm.ourSide() == LEFT
        ? wm.gameMode().scoreLeft() : wm.gameMode().scoreRight();
    int opp_score = wm.ourSide() == LEFT
        ? wm.gameMode().scoreRight() : wm.gameMode().scoreLeft();
    int score_diff = our_score - opp_score;

    if ( score_diff < 0 )
    {
        urgency += 0.1 * std::abs( score_diff );
    }

    // clamp [0.0, 1.0]
    // 中文：限制在 [0.0, 1.0]
    return std::max( 0.0, std::min( 1.0, urgency ) );
}

/*-------------------------------------------------------------------*/
// v14 D2 LightHouse: Intelligent shot-lane blocking (WrightEagle-inspired)
// 中文：v14 D2 灯塔: 智能射门线路封堵（借鉴 WrightEagle）
// Considers opponent facing, GK position, and predicted shot trajectory
// 中文：考虑对手朝向、GK 位置、预测射门轨迹
rcsc::Vector2D
getShotBlockTarget( const rcsc::WorldModel & wm,
                    int self_unum )
{
    const ServerParam & SP = ServerParam::i();
    const Vector2D our_goal = SP.ourTeamGoalPos();
    const Vector2D ball_pos = wm.ball().pos();

    // Only relevant when opponent has ball in shooting range
    // 中文：仅在对手持球且在射门范围内时相关
    if ( ! wm.existKickableOpponent() )
        return Vector2D::INVALIDATED;

    const double dist_ball_goal = ball_pos.dist( our_goal );
    if ( dist_ball_goal > 28.0 || dist_ball_goal < 3.0 )
        return Vector2D::INVALIDATED;

    // Ball must be in our half
    // 中文：球必须在我方半场
    if ( ball_pos.x > 0.0 )
        return Vector2D::INVALIDATED;

    // Uniqueness: only the closest defender (unum 2-6) to ball executes
    // 中文：唯一性：仅 unum 2-6 中距球最近的防守者执行
    const double self_dist = wm.self().pos().dist( ball_pos );
    for ( const auto & mate : wm.teammates() )
    {
        if ( mate.unum() < 2 || mate.unum() > 6 ) continue;
        if ( mate.unum() == self_unum ) continue;
        if ( mate.pos().dist( ball_pos ) < self_dist )
            return Vector2D::INVALIDATED;
    }

    // Must be within 12m of ball to execute block
    // 中文：必须在球 12m 内才执行封堵
    if ( self_dist > 12.0 )
        return Vector2D::INVALIDATED;

    // --- LightHouse: predict shot direction from opponent's body facing ---
    // 中文：--- 灯塔: 从对手身体朝向预测射门方向 ---
    const AbstractPlayerObject * opp = wm.interceptTable()->fastestOpponent();
    if ( ! opp || ! opp->pos().isValid() )
        return Vector2D::INVALIDATED;

    // Determine shot target: blend of goal center and facing direction
    // 中文：确定射门目标：球门中心与朝向的混合
    const double opp_body = opp->body().degree();
    const Vector2D opp_to_goal = our_goal - opp->pos();
    const double goal_dir = opp_to_goal.th().degree();
    const double angle_diff = std::fabs( rcsc::AngleDeg::normalize_angle( opp_body - goal_dir ) );

    // Shot target: if opponent faces goal, aim at the post GK doesn't cover
    // 中文：射门目标：对手面向球门时，瞄准 GK 无法覆盖的门柱
    Vector2D shot_target = our_goal;  // default: center
    const double ghw = SP.goalHalfWidth();

    // Find GK y-position
    double gk_y = 0.0;
    for ( const auto & mate : wm.teammates() )
    {
        if ( mate.unum() == 1 ) { gk_y = mate.pos().y; break; }
    }

    if ( angle_diff < 60.0 )
    {
        // Opponent facing goal: block the far post from GK
        // 中文：对手面向球门：封堵 GK 远侧门柱
        const double far_post_y = ( gk_y >= 0.0 ) ? -ghw * 0.7 : ghw * 0.7;
        shot_target = our_goal + Vector2D( 0.0, far_post_y );
    }
    else
    {
        // Opponent not facing goal: block the direct goal-center lane
        // 中文：对手未面向球门：封堵直通球门中心的线路
        shot_target = our_goal;
    }

    // Block position: on ball→shot_target line, 2.5m from ball
    // 中文：封堵位置：在 ball→shot_target 连线上，距球 2.5m
    const Vector2D ball_to_target = shot_target - ball_pos;
    const double len = ball_to_target.r();
    if ( len < 0.1 )
        return Vector2D::INVALIDATED;

    const Vector2D block_pos = ball_pos + ( ball_to_target / len ) * 2.5;
    return block_pos;
}

/*-------------------------------------------------------------------*/
/*!
  10. getFormationIntegrity — 阵型完整度指标（提炼自 formation_coordinator）

  纯本地计算：self + 可见队友（posCount ≤ 3 视为可信）逐一求
  "实际位置 − 阵型基准位" 偏差距离，均值后
  integrity = clamp( 1 − avg_dev / 20m, 0, 1 )。
*/
double
getFormationIntegrity( const WorldModel & wm )
{
    double total_dev = 0.0;
    int count = 0;

    // self
    // 中文：自己
    if ( wm.self().pos().isValid() )
    {
        const Vector2D home = Strategy::i().getPosition( wm.self().unum() );
        if ( home.isValid() )
        {
            total_dev += wm.self().pos().dist( home );
            ++count;
        }
    }

    // visible teammates
    // 中文：可见队友
    for ( const auto & mate : wm.teammates() )
    {
        if ( ! mate.pos().isValid() ) continue;
        if ( mate.posCount() > 3 ) continue; // 只信较新的感知
        if ( mate.unum() < 1 || mate.unum() > 11 ) continue;

        const Vector2D home = Strategy::i().getPosition( mate.unum() );
        if ( home.isValid() )
        {
            total_dev += mate.pos().dist( home );
            ++count;
        }
    }

    if ( count == 0 ) return 1.0;

    const double avg_dev = total_dev / count;
    // 20m avg offset = completeness 0, 0m = completeness 1
    // 中文：20m 平均偏移 = 完整度 0，0m = 完整度 1
    double integrity = 1.0 - avg_dev / 20.0;
    if ( integrity < 0.0 ) integrity = 0.0;
    if ( integrity > 1.0 ) integrity = 1.0;

    return integrity;
}

}
// namespace tactical
// 中文：tactical 命名空间
