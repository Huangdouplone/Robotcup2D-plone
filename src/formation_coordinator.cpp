// -*-c++-*-

/*!
  \file formation_coordinator.cpp
  \brief 阵型协调器实现
*/

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "formation_coordinator.h"
#include "strategy.h"
#include "tactical_context.h"

#include <rcsc/player/world_model.h>
#include <rcsc/player/player_object.h>
#include <rcsc/player/abstract_player_object.h>
#include <rcsc/player/self_object.h>
#include <rcsc/geom/vector_2d.h>
#include <rcsc/common/audio_memory.h>

#include <cmath>
#include <algorithm>
#include <cstring>
#include <cstdint>

using namespace rcsc;

/*-------------------------------------------------------------------*/
/*!
  \brief constructor: reset all 11 slots to invalid defaults
  中文：构造函数：把全部 11 个槽位重置为无效默认值
*/
FormationCoordinator::FormationCoordinator()
    : M_current_cycle( 0 )
{
    for ( int i = 0; i <= 11; ++i )
    {
        M_slots[i].unum = i;
        M_slots[i].role = TACTICAL_NONE;
        M_slots[i].formation_pos = Vector2D::INVALIDATED;
        M_slots[i].actual_pos = Vector2D::INVALIDATED;
        M_slots[i].deviation = Vector2D( 0.0, 0.0 );
        M_slots[i].last_update_cycle = -1;
        M_slots[i].is_valid = false;
    }
}

/*-------------------------------------------------------------------*/
/*!
  \brief singleton accessor
  中文：单例访问
*/
FormationCoordinator &
FormationCoordinator::instance()
{
    static FormationCoordinator s_instance;
    return s_instance;
}

/*-------------------------------------------------------------------*/
/*!
  \brief per-cycle refresh: formation baseline + comm status + local-perception fallback
  中文：每周期刷新：阵型基准 + 通信角色状态 + 本地感知回退

  五步流水线：取阵型基准位 → 解码队友通信状态 → 写入自身实际位 →
  对未通信槽位回退本地感知（不可见则偏差衰减回拉）→ 统一计算偏差。
*/
void
FormationCoordinator::beginCycle( const WorldModel & wm )
{
    M_current_cycle = wm.cycle();

    // 1. initialize formation baseline for all slots
    // 中文：─── 1. 初始化所有槽位的阵型基准位 ───
    for ( int unum = 1; unum <= 11; ++unum )
    {
        M_slots[unum].formation_pos = Strategy::i().getPosition( unum );
    }

    // 2. phase B — process role-state messages received via comms
    // 中文：─── 2. 阶段 B — 处理通信收到的角色状态消息 ───
    processReceivedStatus( wm );

    // 3. update self (no local perception needed, use self().pos() directly)
    // 中文：─── 3. 更新自己（无需本地感知，直接用 self().pos()） ───
    int self_unum = wm.self().unum();
    Slot & self_s = M_slots[self_unum];
    self_s.actual_pos = wm.self().pos();
    self_s.is_valid = true;
    self_s.last_update_cycle = M_current_cycle;
    // deviation computed uniformly in Step 5 below
    // 中文：deviation 在下方的 Step 5 统一计算

    // 4. fall back to local perception for slots not updated via comms
    // 中文：─── 4. 对未被通信更新的槽位，回退到本地感知 ───
    for ( int unum = 1; unum <= 11; ++unum )
    {
        if ( unum == self_unum ) continue;

        Slot & s = M_slots[unum];

        // Skip those already updated by processReceivedStatus
        // 中文：已被 processReceivedStatus 更新过的跳过
        if ( s.last_update_cycle == M_current_cycle ) continue;

        // Look up from local perception
        // 中文：从本地感知中查找
        bool found = false;
        for ( PlayerCont::const_iterator it = wm.teammates().begin();
              it != wm.teammates().end();
              ++it )
        {
            if ( it->unum() == unum )
            {
                s.actual_pos = it->pos();
                s.is_valid = true;
                s.last_update_cycle = M_current_cycle;
                found = true;
                break;
            }
        }

        // Invisible teammate: decay offset, pull back toward formation position
        // 中文：看不见的队友：衰减偏移向阵型位回拉
        if ( ! found && s.is_valid )
        {
            s.deviation *= 0.8;
            s.actual_pos = s.formation_pos + s.deviation;
        }
    }

    // 5. compute deviations for all valid slots uniformly
    // 中文：─── 5. 统一计算所有有效槽位的偏差 ───
    for ( int unum = 1; unum <= 11; ++unum )
    {
        Slot & s = M_slots[unum];
        if ( s.is_valid && s.formation_pos.isValid() )
        {
            s.deviation = s.actual_pos - s.formation_pos;
        }
    }
}

/*-------------------------------------------------------------------*/
/*!
  \brief record self slot and encode role state into a FreeMessage payload
  中文：更新自身槽位，并把角色状态编码为 FreeMessage 荷载

  荷载 5 字节：[role(1)][dev_x_int16(2)][dev_y_int16(2)]，
  偏差按 0.1m 分辨率取整，供 say 消息广播给队友。
*/
void
FormationCoordinator::updateSelf( const WorldModel & wm,
                                   int self_unum,
                                   TacticalRole role,
                                   const Vector2D & formation_pos )
{
    if ( self_unum < 1 || self_unum > 11 ) return;

    Slot & s = M_slots[self_unum];
    s.role = role;
    s.formation_pos = formation_pos;
    s.actual_pos = wm.self().pos();
    s.deviation = s.actual_pos - formation_pos;
    s.last_update_cycle = M_current_cycle;
    s.is_valid = true;

    // --- Phase B: encode role state into FreeMessage<5> payload ---
    // 中文：─── 阶段 B：编码角色状态为 FreeMessage<5> 荷载 ───
    // Format: [role(1)] [dev_x_int16(2)] [dev_y_int16(2)] = 5 bytes
    // 中文：格式: [role(1)] [dev_x_int16(2)] [dev_y_int16(2)] = 5 bytes
    // dev encoded as int16 at 0.1m resolution, range +/-3276.7m (far larger than pitch)
    // 中文：dev 以 0.1m 分辨率编码为 int16，范围 ±3276.7m（远大于球场尺寸）
    char buf[5];
    buf[0] = static_cast< char >( role );
    int16_t dx = static_cast< int16_t >(
        std::max( -3276.0, std::min( 3276.0, s.deviation.x * 10.0 ) ) );
    int16_t dy = static_cast< int16_t >(
        std::max( -3276.0, std::min( 3276.0, s.deviation.y * 10.0 ) ) );
    std::memcpy( buf + 1, &dx, 2 );
    std::memcpy( buf + 3, &dy, 2 );
    M_self_role_status.assign( buf, 5 );
}

/*-------------------------------------------------------------------*/
/*!
  \brief decode teammates' role-state FreeMessages into slot table
  中文：解码队友的 FreeMessage 角色状态并写入槽位表

  过滤非法长度/号码/自己的消息；由偏差反推队友实际位
  （formation_pos + deviation），槽位立即视为有效。
*/
void
FormationCoordinator::processReceivedStatus( const WorldModel & wm )
{
    const std::vector< AudioMemory::FreeMessage > & msgs
        = wm.audioMemory().freeMessage();

    for ( std::vector< AudioMemory::FreeMessage >::const_iterator it = msgs.begin();
          it != msgs.end();
          ++it )
    {
        int sender_unum = it->sender_;
        const std::string & payload = it->message_;

        if ( payload.size() != 5 ) continue;
        if ( sender_unum < 1 || sender_unum > 11 ) continue;
        if ( sender_unum == wm.self().unum() ) continue;
        // Skip own messages
        // 中文：跳过自己的消息

        // Decode: [role(1)] [dev_x_int16(2)] [dev_y_int16(2)]
        // 中文：解码: [role(1)] [dev_x_int16(2)] [dev_y_int16(2)]
        TacticalRole role = static_cast< TacticalRole >( payload[0] );
        int16_t dx_raw, dy_raw;
        std::memcpy( &dx_raw, payload.data() + 1, 2 );
        std::memcpy( &dy_raw, payload.data() + 3, 2 );

        double dev_x = static_cast< double >( dx_raw ) / 10.0;
        double dev_y = static_cast< double >( dy_raw ) / 10.0;

        Slot & s = M_slots[sender_unum];
        s.role = role;
        s.deviation = Vector2D( dev_x, dev_y );
        s.actual_pos = s.formation_pos + s.deviation;
        s.last_update_cycle = M_current_cycle;
        s.is_valid = true;
    }
}

/*-------------------------------------------------------------------*/
/*!
  \brief detect a vacated formation slot and return the fill offset for self
  中文：检测被腾空的阵型槽位，返回自身的填补偏移

  自身无效或自身偏差超阈值（正在执行追球/逼抢等大幅偏移任务）时
  不填补。对每个偏差超阈值的空槽：附近 10m 内已有队友则跳过，
  否则按 (1/dist) × (0.6 + 0.4×相邻性) 打分，取最优空槽朝其
  阵型位方向产生填补向量，强度随距离衰减且上限 MAX_FILL_OFFSET。
*/
Vector2D
FormationCoordinator::getCoordinationOffset( int self_unum,
                                              const WorldModel & wm ) const
{
    // only fill gap when self not in key offset role
    // 中文：自身不在关键偏移角色时才能填补
    const Slot & self_slot = M_slots[self_unum];
    if ( ! self_slot.is_valid )
    {
        return Vector2D( 0.0, 0.0 );
    }

    // self in large offset (BALL_CHASER/PRESSER/FINISH/RUNNER)
    // 中文：自身正处于大幅偏移时（BALL_CHASER/PRESSER/FINISH/RUNNER）
    // Should no longer fill others' positions
    // 中文：不应再填补他人位置
    if ( self_slot.deviation.r() > GAP_THRESHOLD )
    {
        return Vector2D( 0.0, 0.0 );
    }

    // Detect open space (gap)
    // 中文：检测空位
    int best_vacant = 0;
    double best_score = -1.0;

    for ( int unum = 1; unum <= 11; ++unum )
    {
        if ( unum == self_unum ) continue;

        const Slot & s = M_slots[unum];
        if ( ! s.is_valid ) continue;

        const double dev = s.deviation.r();
        if ( dev <= GAP_THRESHOLD ) continue;

        // Check if a teammate is already within 10m of this gap
        // 中文：检查此空位附近 10m 内是否已有队友
        bool has_neighbor = false;
        for ( int j = 1; j <= 11; ++j )
        {
            if ( j == unum || j == self_unum ) continue;
            const Slot & ns = M_slots[j];
            if ( ! ns.is_valid ) continue;

            if ( ns.actual_pos.dist( s.formation_pos ) < 10.0 )
            {
                has_neighbor = true;
                break;
            }
        }

        if ( has_neighbor ) continue;
        // Someone already nearby, no need to fill
        // 中文：已有人在附近，不需填补

        // Compute our score for filling this gap
        // 中文：计算我填补这个空位的得分
        const double dist = self_slot.actual_pos.dist( s.formation_pos );
        const double adj = formationAdjacency( self_unum, unum );
        const double score = ( 1.0 / ( dist + 1.0 ) ) * ( 0.6 + 0.4 * adj );

        // Too far to fill (> 20m)
        // 中文：太远了就不填了（> 20m）
        if ( dist > 20.0 ) continue;

        if ( score > best_score )
        {
            best_score = score;
            best_vacant = unum;
        }
    }

    if ( best_vacant == 0 )
    {
        return Vector2D( 0.0, 0.0 );
    }

    // Compute fill offset
    // 中文：计算填补偏移
    const Slot & vacant = M_slots[best_vacant];
    Vector2D toward_vacant = vacant.formation_pos - self_slot.formation_pos;

    const double dist_to_vacant = toward_vacant.r();
    if ( dist_to_vacant < 1.0 )
    {
        return Vector2D( 0.0, 0.0 );
    }

    // Fill strength = min(max_offset / dist, 1.0); closer -> stronger fill
    // 中文：填补强度 = min(max_offset / dist, 1.0)，越近填补越强
    double fill_strength = std::min( MAX_FILL_OFFSET / dist_to_vacant, 1.0 );
    toward_vacant *= fill_strength;

    // Bounded: does not exceed MAX_FILL_OFFSET
    // 中文：有界：不超过 MAX_FILL_OFFSET
    if ( toward_vacant.r() > MAX_FILL_OFFSET )
    {
        toward_vacant.normalize();
        toward_vacant *= MAX_FILL_OFFSET;
    }

    return toward_vacant;
}

/*-------------------------------------------------------------------*/
/*!
  \brief formation integrity in [0,1]: 1 - avg deviation / 20m
  中文：阵型完整度 [0,1]：1 - 平均偏差 / 20m

  对全部有效槽位的偏差取均值归一化；无有效样本时返回 1.0。
*/
double
FormationCoordinator::formationIntegrity() const
{
    double total_dev = 0.0;
    int count = 0;

    for ( int unum = 1; unum <= 11; ++unum )
    {
        if ( M_slots[unum].is_valid )
        {
            total_dev += M_slots[unum].deviation.r();
            ++count;
        }
    }

    if ( count == 0 ) return 1.0;

    double avg_dev = total_dev / count;
    // 20m avg offset = completeness 0, 0m = completeness 1
    // 中文：20m 平均偏移 = 完整度 0，0m = 完整度 1
    double integrity = 1.0 - avg_dev / 20.0;
    if ( integrity < 0.0 ) integrity = 0.0;
    if ( integrity > 1.0 ) integrity = 1.0;

    return integrity;
}

/*-------------------------------------------------------------------*/
/*!
  \brief query the tactical role currently assigned to a slot
  中文：查询某槽位当前分配的战术角色
*/
TacticalRole
FormationCoordinator::getPlayerRole( int unum ) const
{
    if ( unum < 1 || unum > 11 ) return TACTICAL_NONE;
    return M_slots[unum].role;
}

/*-------------------------------------------------------------------*/
/*!
  \brief query the deviation vector of a slot (zero if invalid)
  中文：查询某槽位的偏差向量（无效时返回零向量）
*/
Vector2D
FormationCoordinator::getPlayerDeviation( int unum ) const
{
    if ( unum < 1 || unum > 11 || ! M_slots[unum].is_valid )
        return Vector2D( 0.0, 0.0 );
    return M_slots[unum].deviation;
}

/*-------------------------------------------------------------------*/
/*!
  \brief estimate a teammate's deviation from local perception only
  中文：仅凭本地感知估算队友的偏差

  无通信数据时的回退路径：在可见队友列表中找到该号码，
  用其观测位置减去阵型基准位；不可见或基准无效时返回零向量。
*/
Vector2D
FormationCoordinator::estimateTeammateDeviation( int unum,
                                                  const WorldModel & wm ) const
{
    if ( unum < 1 || unum > 11 || unum == wm.self().unum() )
        return Vector2D( 0.0, 0.0 );

    // Find the player from the teammate list
    // 中文：从队友列表中找该球员
    for ( PlayerCont::const_iterator it = wm.teammates().begin();
          it != wm.teammates().end();
          ++it )
    {
        if ( it->unum() == unum )
        {
            Vector2D formation_pos = Strategy::i().getPosition( unum );
            if ( formation_pos.isValid() )
            {
                return it->pos() - formation_pos;
            }
            break;
        }
    }

    return Vector2D( 0.0, 0.0 );
}

/*-------------------------------------------------------------------*/
/*!
  \brief how long a player has held his current tactical role
  中文：查询某球员当前战术角色已持续的周期数
*/
int
FormationCoordinator::getRoleDuration( int unum ) const
{
    // Delegate to TacticalContext
    // 中文：委托给 TacticalContext
    return TacticalContext::instance().getRoleDuration( unum );
}

/*-------------------------------------------------------------------*/
/*!
  \brief true when the slot's deviation exceeds the vacated threshold
  中文：槽位偏差超过腾空阈值时返回 true（视为阵型位已被腾空）
*/
bool
FormationCoordinator::isSlotVacated( int unum ) const
{
    if ( unum < 1 || unum > 11 ) return false;
    const Slot & s = M_slots[unum];
    return s.is_valid && s.deviation.r() > GAP_THRESHOLD;
}

/*-------------------------------------------------------------------*/
/*!
  \brief position-group adjacency heuristic in [0.1, 1.0]
  中文：位置组相邻性启发式，取值 [0.1, 1.0]

  同位组 1.0 / 邻组 0.7 / 隔一组 0.4 / 更远 0.1；
  用于填补打分：相邻位置的球员填补彼此空位更自然。
*/
double
FormationCoordinator::formationAdjacency( int unum_a, int unum_b )
{
    // simple heuristic: closer position index -> higher adjacency
    // 中文：简单启发式：位置编号越近 → 相邻性越高
    //
    // Formation position groups:
    // 中文：阵型位置分组:
    //   1: GK
    //   2-3: CB
    //   4-5: SB
    //   6: DM
    //   7-8: SH
    //   9-10: SF
    //   11: CF
    //
    // Adjacency = 1.0 (same group) > 0.7 (neighboring group) > 0.4 (one group apart) > 0.1 (far)
    // 中文：相邻性 = 1.0 (同位组内) > 0.7 (邻组) > 0.4 (隔一组) > 0.1 (远)

    auto group = []( int u ) -> int {
        if ( u == 1 ) return 0;                  // GK
        if ( u == 2 || u == 3 ) return 2;        // CB
        if ( u == 4 || u == 5 ) return 3;        // SB
        if ( u == 6 ) return 4;                  // DM
        if ( u == 7 || u == 8 ) return 5;        // SH
        if ( u == 9 || u == 10 ) return 6;       // SF
        if ( u == 11 ) return 7;                 // CF
        return -1;
    };

    int ga = group( unum_a );
    int gb = group( unum_b );

    if ( ga < 0 || gb < 0 ) return 0.1;

    int diff = std::abs( ga - gb );
    if ( diff == 0 ) return 1.0;
    if ( diff == 1 ) return 0.7;
    if ( diff == 2 ) return 0.4;
    return 0.1;
}

/*-------------------------------------------------------------------*/
/*!
  \brief pick the best filler unum for a vacated slot (internal)
  中文：为被腾空的槽位挑选最佳填补者号码（内部方法）

  与 getCoordinationOffset 同一套打分（距离 × 相邻性），但排除
  追球/逼抢/终结等关键角色与自身大幅偏移者，只返回号码。
*/
int
FormationCoordinator::findBestFiller( int vacated_unum,
                                       const WorldModel & wm ) const
{
    // Internal method, same logic as getCoordinationOffset
    // 中文：这个方法是内部用的，与 getCoordinationOffset 逻辑一致
    // But here only return the best filler's number
    // 中文：但这里只返回最佳填补者号码

    const Slot & vacant = M_slots[vacated_unum];
    int best_unum = 0;
    double best_score = -1.0;

    for ( int unum = 1; unum <= 11; ++unum )
    {
        if ( unum == vacated_unum ) continue;

        const Slot & s = M_slots[unum];
        if ( ! s.is_valid ) continue;

        // Exclude players performing critical offset roles
        // 中文：排除正在执行关键偏移角色的球员
        if ( s.role == TACTICAL_BALL_CHASER
             || s.role == TACTICAL_PRESSER
             || s.role == TACTICAL_FINISH )
        {
            continue;
        }

        // Exclude players making large offsets themselves
        // 中文：排除自己也在大幅偏移的球员
        if ( s.deviation.r() > GAP_THRESHOLD )
        {
            continue;
        }

        const double dist = s.actual_pos.dist( vacant.formation_pos );
        if ( dist > 20.0 ) continue;

        const double adj = formationAdjacency( unum, vacated_unum );
        const double score = ( 1.0 / ( dist + 1.0 ) ) * ( 0.6 + 0.4 * adj );

        if ( score > best_score )
        {
            best_score = score;
            best_unum = unum;
        }
    }

    return best_unum;
}
