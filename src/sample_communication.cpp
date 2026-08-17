// -*-c++-*-

/*!
  \file sample_communication.cpp
  \brief 样例通信规划器实现文件（Plone 队“队员间通信”子系统的具体逻辑）
*/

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

/////////////////////////////////////////////////////////////////////
//
// Chinese file header note:
// 中文：中文文件头说明：
// Implementation of Plone's inter-player communication subsystem (SampleCommunication class).
// 中文：本文件是 Plone 球队“队员间通信”子系统的实现（SampleCommunication 类）。
// 【Purpose】implements per-cycle communication planning: decides which field info the local player should broadcast to teammates via say
// 中文：【作用】实现每周期通信规划：决定本地球员应当通过 say 向队友广播哪些场上信息
// (ball, players, GK, stamina, offside line, defense line, intercept steps, etc.), and how visual
// 中文：（球、球员、门将、体力、越位线、防守线、截球步数等），以及如何把视觉
// Attention (attentionto) focused on teammate. Goal: use limited comm bandwidth so whole team based on
// 中文：注意力（attentionto）聚焦到队友。目标是用有限的通信带宽，让全队基于
// Keep local observations of key situations in sync with each other.
// 中文：彼此的本地观测尽量同步关键态势。
// 【Subsystem】communication / perception-communication layer; called by PlayerAgent each cycle
// 中文：【所属子系统】通信（communication）/ 感知-通信层；由 PlayerAgent 每周期调用
// execute(), outside the Strategy/Formation -> TacticalRole -> bhv_* -> Body_* chain.
// 中文：execute()，处于 Strategy/Formation → TacticalRole → bhv_* → Body_* 之外。
// 【Key classes / functions / data structures】
// 中文：【关键类/函数/数据结构】
// - SampleCommunication: main communication planner class (see sample_communication.h).
// 中文：- SampleCommunication：通信规划器主类（见 sample_communication.h）。
// - execute(): per-cycle entry, dispatches say subroutines and attentiontoSomeone().
// 中文：- execute()：每周期入口，调度各 say 子例程与 attentiontoSomeone()。
// - updateCurrentSender(): selects the current round-robin speaker by cycle modulo (decentralized rotation).
// 中文：- updateCurrentSender()：按周期取模选出当前轮值喊话者（去中心化轮值）。
// - shouldSayBall()/sayBallAndPlayers(): whether/how to broadcast the ball and players.
// 中文：- shouldSayBall()/sayBallAndPlayers()：球与球员广播的“是否该说”与“说什么”。
// - sayOpponents()/sayTwoOpponents()/sayThreeOpponents(): opponent info broadcast.
// 中文：- sayOpponents()/sayTwoOpponents()/sayThreeOpponents()：对手信息广播。
// - sayStamina()/sayRecovery(): stamina/recovery value broadcast.
// 中文：- sayStamina()/sayRecovery()：体力/恢复值广播。
// - attentiontoSomeone(): attention-focusing decision (saves visual overhead).
// 中文：- attentiontoSomeone()：注意力聚焦决策（节省视觉开销）。
// - auxiliary structures in anonymous namespace: ObjectScore (broadcast object with priority), several comparators
// 中文：- 匿名命名空间内辅助结构：ObjectScore（带优先级的广播对象）、若干比较器
// (sorted by dist to self/ball and by X); distance_rate()/distance_from_ball()
// 中文：（按到自身/球距离、按 X 坐标排序）、distance_rate()/distance_from_ball()
// tie-score helper function.
// 中文：等评分辅助函数。
// 【Key design points】
// 中文：【关键设计点】
// 1) decentralization: all judgments rely only on local player's WorldModel (wm); no omniscient global singleton;
// 中文：1) 去中心化：所有判断只依赖本地球员 WorldModel（wm），不使用全知全局单例；
// Only read-only singletons (ServerParam/Strategy/PlayerParam) allowed.
// 中文：仅允许只读单例 ServerParam/Strategy/PlayerParam 等。
// 2) rotating speaker: each cycle only one player (currentSender) may send "active" broadcast, avoiding conflicts.
// 中文：2) 轮值喊话：每周期仅一名球员（currentSender）被允许发送“主动”广播，避免冲突。
// 3) priority scoring: score broadcast targets by "time since last hear + distance to ball + number confidence,"
// 中文：3) 优先级评分：用“距上次 hear 的时长 + 与球距离 + 号码确认度”给待广播对象打分，
// After sorting by score, cover most-needed-sync targets with fewest messages
// 中文：按分数排序后用最少消息覆盖最急需同步的对象。
// 4) local observation generation/interpretation: say content from wm see/hear; hear sent by teammates based on their own observations.
// 中文：4) 本地观测生成/解读：say 内容来自 wm 的 see/hear，hear 由队友基于其自身观测发出。
//
/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "sample_communication.h"

#include "strategy.h"

#include <rcsc/formation/formation.h>
#include <rcsc/player/player_agent.h>
#include <rcsc/player/intercept_table.h>
#include <rcsc/player/say_message_builder.h>
#include <rcsc/player/freeform_parser.h>

#include <rcsc/common/logger.h>
#include <rcsc/common/server_param.h>
#include <rcsc/common/player_param.h>
#include <rcsc/common/audio_memory.h>
#include <rcsc/common/say_message_parser.h>

#include <cmath>

// #define DEBUG_PRINT
// #define DEBUG_PRINT_PLAYER_RECORD

using namespace rcsc;

// Anonymous namespace: communication helpers internal to this compile unit (scoring struct, comparator, distance funcs),
// 中文：匿名命名空间：本编译单元内部的通信辅助工具（评分结构、比较器、距离函数），
// Not exposed externally. All functions operate on the passed-in local wm/objects, fitting the decentralized design.
// 中文：不对外暴露。所有函数都基于传入的本地 wm/对象，符合去中心化设计。
namespace {

// ObjectScore: the "score entry" of a broadcast target.
// 中文：ObjectScore：待广播对象的“评分条目”。
// player_ points to the rated player object (meaningless for ball when number_==0);
// 中文：player_ 指向被评分的球员对象（球对应 number_==0 时无意义）；
// number_ is the index (0=ball, 1..11=teammates, 12..23=opponents, opponent index +11);
// 中文：number_ 为编号（0=球, 1..11=队友, 12..23=对手，对手编号需 +11）；
// score_ is the broadcast priority; higher wins; <=0.1 treated as invalid / not broadcast.
// 中文：score_ 为广播优先级分数，分数越高越优先；<=0.1 视为“非法/不广播”。
struct ObjectScore {
    const AbstractPlayerObject * player_;
    int number_;
    double score_;

    ObjectScore()
        : player_( static_cast< AbstractPlayerObject * >( 0 ) ),
          number_( -1 ),
          score_( -65535.0 )
      { }

    struct Compare {
        bool operator()( const ObjectScore & lhs,
                         const ObjectScore & rhs ) const
          {
              return lhs.score_ > rhs.score_;
              // Higher score prioritized (used to rank and pick the most broadcast-worthy object)
              // 中文：分数高者优先（用于排序选出最该广播的对象）
          }
    };

    struct IllegalChecker {
        bool operator()( const ObjectScore & val ) const
          {
              return val.score_ <= 0.1;
              // Too-low score treated as should not broadcast, used to filter out objects
              // 中文：分数过低视为“不该广播”，用于剔除对象
          }
    };
};


// AbstractPlayerSelfDistCmp: comparator sorting by distance-to-self ascending (nearest first).
// 中文：AbstractPlayerSelfDistCmp：按“到自身距离”升序排序的比较器（近者优先）。
struct AbstractPlayerSelfDistCmp {
    bool operator()( const AbstractPlayerObject * lhs,
                     const AbstractPlayerObject * rhs ) const
      {
          return lhs->distFromSelf() < rhs->distFromSelf();
      }
};

// AbstractPlayerBallDistCmp: comparator sorting by distance-to-ball ascending (nearest to ball first).
// 中文：AbstractPlayerBallDistCmp：按“到球距离”升序排序的比较器（离球近者优先）。
struct AbstractPlayerBallDistCmp {
    bool operator()( const AbstractPlayerObject * lhs,
                     const AbstractPlayerObject * rhs ) const
      {
          return lhs->distFromBall() < rhs->distFromBall();
      }
};


// AbstractPlayerBallXDiffCmp: comparator sorting by abs diff from a reference ball X ascending (closer X to ball first).
// 中文：AbstractPlayerBallXDiffCmp：按“与某基准球 X 坐标之差的绝对值”升序排序（X 越接近球者优先）。
struct AbstractPlayerBallXDiffCmp {
private:
    AbstractPlayerBallXDiffCmp();
public:
    const double ball_x_;
    AbstractPlayerBallXDiffCmp( const double & ball_x )
        : ball_x_( ball_x )
      { }

    bool operator()( const AbstractPlayerObject * lhs,
                     const AbstractPlayerObject * rhs ) const
      {
          return std::fabs( lhs->pos().x - ball_x_ )
              < std::fabs( rhs->pos().x - ball_x_ );
      }
};

// AbstractPlayerXCmp: comparator sorting by X ascending (puts more advanced players first when attacking).
// 中文：AbstractPlayerXCmp：按 X 坐标升序排序的比较器（用于进攻时把更靠前的球员排前面）。
struct AbstractPlayerXCmp {
    bool operator()( const AbstractPlayerObject * lhs,
                     const AbstractPlayerObject * rhs ) const
      {
          return lhs->pos().x < rhs->pos().x;
      }
};

// distance_rate: distance-decay score. Gaussian with variance as stddev: smaller val returns closer to 1,
// 中文：distance_rate：距离衰减评分。以 variance 为标准差的高斯函数：val 越小返回越接近 1，
// Larger means closer to 0. Used as weight for "closer to ball = more worth broadcasting".
// 中文：越大越接近 0。用于“离球越近的对象越值得广播”的加权。
inline
double
distance_rate( const double & val,
               const double & variance )
{
    return std::exp( - std::pow( val, 2 ) / ( 2.0 * std::pow( variance, 2 ) ) );

}

inline
double
distance_from_ball( const AbstractPlayerObject * p,
                    const Vector2D & ball_pos,
                    const double & x_rate,
                    const double & y_rate )
{
    // Original used p->distFromBall() directly for distance to ball; changed to X/Y-direction weighted Euclidean distance
    // 中文：原实现对“到球距离”直接使用 p->distFromBall()；此处改为按 X/Y 方向分别加权的欧氏距离，
    // Give x_rate higher weight than y_rate, matching the long-side info value.
    // 中文：使横向（x_rate）权重高于纵向（y_rate），更贴合球场长边方向的信息价值。
    return std::sqrt( std::pow( ( p->pos().x - ball_pos.x ) * x_rate, 2 )
                      + std::pow( ( p->pos().y - ball_pos.y ) * y_rate, 2 ) );
                      // Magic number: x_rate/y_rate empirical weights.
                      // 中文：魔法数字：x_rate/y_rate 为经验权重常数
}

}

/*-------------------------------------------------------------------*/
/*!

 */
/*!
  \brief 构造函数：初始化通信规划器的内部状态。
  功能：把“轮值喊话者”号码置为未知（Unum_Unknown），并把球/队友/对手的
        “上次广播时刻”数组全部清零，为每周期的状态记录做准备。
  数据来源：仅初始化成员变量，不读取任何全局单例或 wm。
 */
SampleCommunication::SampleCommunication()
    : M_current_sender_unum( Unum_Unknown ),
      M_next_sender_unum( Unum_Unknown ),
      M_ball_send_time( 0, 0 )
{
    for ( int i = 0; i < 12; ++i )
    {
        M_teammate_send_time[i].assign( 0, 0 );
        M_opponent_send_time[i].assign( 0, 0 );
    }

}

/*-------------------------------------------------------------------*/
/*!

 */
/*!
  \brief 析构函数：目前无动态资源需要释放，留空。
  说明：通信规划器仅持有值类型成员（号码、时间戳），无需特殊清理。
 */
SampleCommunication::~SampleCommunication()
{

}

/*-------------------------------------------------------------------*/
/*!

 */
/*!
  \brief 每周期通信入口（由 PlayerAgent 调用）。
  流程：
    1) 若本队配置关闭通信，直接返回 false；
    2) 调用 updateCurrentSender() 选出本轮轮值喊话者；
    3) 非比赛进行时段（死球/开球前/点球大战）：若自身恢复值未达上限且轮到本
       人喊话，则广播恢复值；
    4) 调用 sayBallAndPlayers() 广播球与球员、sayStamina() 追加体力；
    5) 调用 attentiontoSomeone() 决定视觉注意力聚焦对象。
  返回 true 表示本周期已执行通信逻辑（即使未实际发送消息）。
  数据来源：全部来自本地 wm（agent->world()），去中心化决策。
 */
bool
SampleCommunication::execute( PlayerAgent * agent )
{
    if ( ! agent->config().useCommunication() )
    {
        return false;
    }

    updateCurrentSender( agent );

    const WorldModel & wm = agent->world();
    const bool penalty_shootout = wm.gameMode().isPenaltyKickMode();

    bool say_recovery = false;
    if ( wm.gameMode().type() != GameMode::PlayOn
         && ! penalty_shootout
         && currentSenderUnum() == wm.self().unum()
         && wm.self().recovery() < ServerParam::i().recoverInit() - 0.002 )
    {
        say_recovery = true;
        sayRecovery( agent );
    }

    if ( wm.gameMode().type() == GameMode::BeforeKickOff
         || wm.gameMode().type() == GameMode::AfterGoal_
         || penalty_shootout )
    {
        return say_recovery;
    }

#ifdef DEBUG_PRINT_PLAYER_RECORD
    const AudioMemory::PlayerRecord::const_iterator end = agent->world().audioMemory().playerRecord().end();
    for ( AudioMemory::PlayerRecord::const_iterator p = agent->world().audioMemory().playerRecord().begin();
          p != end;
          ++p )
    {
        dlog.addText( Logger::COMMUNICATION,
                      __FILE__": PlayerRecord: time=[%d,%d] %s %d from %d",
                      p->first.cycle(), p->first.stopped(),
                      p->second.unum_ <= 11 ? "teammate" : "opponent",
                      p->second.unum_ <= 11 ? p->second.unum_ : p->second.unum_ - 11,
                      p->second.sender_ );
    }
#endif

#if 1
    sayIntercept( agent );
    // PRESSER broadcasts intercept claim → prevents double-pressing
    // 中文：PRESSER 广播拦截认领 → 避免两人同时上抢导致防线空虚
    sayDefenseLine( agent );
    // v5.1: activate — CB broadcasts defense line position
    // 中文：v5.1：激活——中后卫广播防线位置
    sayBallAndPlayers( agent );

    // A1: GK high-frequency opponent broadcast on non-own-slot cycles
    // 中文：A1——门将在非自身令牌环槽、且本周期尚未发言时，广播它看到的最近对手，
    //       提升全队“人”的定位精度。门将视角覆盖全场、posCount 恒低，是最佳对手信源。
    //       闸门：①非自身槽(cycle%11 != unum-1)避免与令牌环主流程重复；
    //            ②getSayMessageLength()==0 确保本周期尚未排队任何 say，rcsc 会把所有
    //            排队消息合并成一次 say，绝不违反“每球员每周期仅一次 say”的硬规则。
    {
        const WorldModel & wm = agent->world();
        if ( wm.self().goalie()
             && wm.time().cycle() % 11 != wm.self().unum() - 1
             && agent->effector().getSayMessageLength() == 0 )
        {
            sayOpponents( agent );
        }
    }

    sayStamina( agent );
#else
    sayBall( agent );
    sayGoalie( agent );
    saySelf( agent );
    sayPlayers( agent );
#endif
    attentiontoSomeone( agent );

    return true;
}

/*-------------------------------------------------------------------*/
/*!

 */
/*!
  \brief 选出本轮/下轮“轮值喊话者”号码（去中心化关键逻辑）。
  逻辑：
    - 若本周期本地球员已经发送过 say 消息，则当前喊话者就是自己；
    - 否则根据比赛状态构造候选名单：球在己方半场（x<-10）或非比赛进行中时，全体
      11 人都有资格；否则排除门将（门将信息由专用消息广播）；
    - 用“周期数（含停表补偿）”对候选人数取模，得到 current/next 喊话者。
  目的：保证每周期只有一名球员主动广播，避免多人同时 say 冲突、节省带宽。
  数据来源：本地 wm（self、ball、gameMode、time）、只读单例 Strategy（门将号码）。
 */
void
SampleCommunication::updateCurrentSender( const PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();

    if ( agent->effector().getSayMessageLength() > 0 )
    {
        M_current_sender_unum = wm.self().unum();
        return;
    }

    // if ( wm.self().distFromBall() > ServerParam::i().audioCutDist() + 30.0 )
    // {
    //     M_current_sender_unum = wm.self().unum();
    //     return;
    // }

    M_current_sender_unum = Unum_Unknown;

    std::vector< int > candidate_unum;
    candidate_unum.reserve( 11 );

    if ( wm.ball().pos().x < -10.0
         || wm.gameMode().type() != GameMode::PlayOn )
    {
        //
        // All 11 players are eligible (ball in own half or play not in progress)
        // 中文：全部 11 名球员都有资格（球在本方半场或非比赛进行中）
        //
        for ( int unum = 1; unum <= 11; ++unum )
        {
            candidate_unum.push_back( unum );
        }
    }
    else
    {
        //
        // Exclude GK (GK info broadcast via dedicated message, not in rotation shout)
        // 中文：排除门将（门将信息由专用消息广播，不参与轮值喊话）
        //
        const int goalie_unum = ( wm.ourGoalieUnum() != Unum_Unknown
                                  ? wm.ourGoalieUnum()
                                  : Strategy::i().goalieUnum() );

        for ( int unum = 1; unum <= 11; ++unum )
        {
            if ( unum != goalie_unum )
            {
                candidate_unum.push_back( unum );
#if 0
                dlog.addText( Logger::COMMUNICATION,
                              __FILE__": (updateCurrentSender) field_player unum=%d",
                              candidate_unum.back() );
#endif
            }
        }
    }

    int val = ( wm.time().stopped() > 0
                ? wm.time().cycle() + wm.time().stopped()
                : wm.time().cycle() );

    int current = val % candidate_unum.size();
    int next = ( val + 1 ) % candidate_unum.size();

    M_current_sender_unum = candidate_unum[current];
    M_next_sender_unum = candidate_unum[next];

#ifdef DEBUG_PRINT
    dlog.addText( Logger::COMMUNICATION,
                  __FILE__": (updateCurrentSender) time=%d size=%d index=%d current=%d next=%d",
                  wm.time().cycle(),
                  candidate_unum.size(),
                  current,
                  M_current_sender_unum,
                  M_next_sender_unum );
#endif

}

/*-------------------------------------------------------------------*/
/*!

 */
/*!
  \brief 记录某球员“被本地球员成功广播位置”的时刻。
  参数：wm-本地世界模型（用于判断 side 属于哪一方）；side-球员所属方；
        unum-球衣号码（1..11）。
  行为：把当前 wm 时刻写入 M_teammate_send_time/unum（队友）或
        M_opponent_send_time/unum（对手），供后续判断是否“最近已广播过”以免重复。
  注意：仅记录本地球员主动发出的广播，体现去中心化本地记录。
 */
void
SampleCommunication::updatePlayerSendTime( const WorldModel & wm,
                                           const SideID side,
                                           const int unum )
{
    if ( unum < 1 || 11 < unum )
    {
        std::cerr << __FILE__ << ':' << __LINE__
                  << ": Illegal player number. " << unum
                  << std::endl;
        return;
    }

    if ( side == wm.ourSide() )
    {
        M_teammate_send_time[unum] = wm.time();
    }
    else
    {
        M_opponent_send_time[unum] = wm.time();
    }
}

/*-------------------------------------------------------------------*/
/*!

 */
/*!
  \brief 判断本地球员本周期是否应当广播球的位置/速度。
  关键判据（均基于本地 wm）：
    - 若本周期没看到球位置或球速计数过多，则不广播（信息不可靠）；
    - 若已有队友处于可踢球状态，则不广播（避免重复）；
    - 核心修复：只要本周期“看到球”且“无队友控球”，就必须广播，把真实球位
      通知离球最近的球员及全体，防止全队靠陈旧推算丢球、或自己误判 isKickable
      产生“带球幻觉”；
    - 若球速相对上一周期明显变化（加速/异常减速/转向超阈值）且非我方最后踢球
      且无对手控球，也广播；
    - 若自身可踢球且本周期球速将明显变化则广播；
    - 若自己是离球最近者、或作为支援者且在截球竞争中不落后，也广播。
  返回 true 表示应当广播球。数据来源：本地 wm（ball、interceptTable 等）。
 */
bool
SampleCommunication::shouldSayBall( const PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();

    // v12.8 P0-1: Relax ball broadcast — nearest player broadcasts even without seeing ball
    // 中文：v12.8 P0-1: 放宽球位广播 — 最近者即使没看到球也广播
    // Old: seenPosCount>0 → return false (ALL non-seers silenced)
    // 中文：旧：seenPosCount>0 → 全部不广播（过度收紧）
    // New: Only suppress if ball is fresh (posCount<=2) AND not seen
    // 中文：新：仅在球位新鲜(posCount<=2)且没看到时抑制
    const bool saw_ball_this_cycle = ( wm.ball().seenPosCount() == 0 );
    const bool ball_is_stale = ( wm.ball().posCount() > 2 );
    const bool i_am_nearest = ( wm.interceptTable()->selfReachCycle()
                                <= wm.interceptTable()->teammateReachCycle() );

    if ( ! saw_ball_this_cycle )
    {
        // Didn't see ball this cycle
        // 中文：本周期没看到球
        if ( ! ball_is_stale )
        {
            // Ball is still fresh (someone else saw it recently), don't spam
            // 中文：球位仍新鲜（最近有人看到），不刷广播
            return false;
        }
        if ( ! i_am_nearest )
        {
            // I'm not nearest and didn't see it — let nearest handle it
            // 中文：我不是最近者且没看到 — 让最近者处理
            return false;
        }
        // I'm nearest AND ball is stale → broadcast as fallback
        // 中文：我是最近者且球位陈旧 → 兜底广播
        if ( wm.existKickableTeammate() )
        {
            return false;
        }
        dlog.addText( Logger::COMMUNICATION,
                      __FILE__": (shouldSayBall) nearest+stale fallback broadcast (posCount=%d)",
                      wm.ball().posCount() );
        return true;
    }

    // saw_ball_this_cycle == true from here on
    // 中文：从此处起 saw_ball_this_cycle == true

    if ( wm.ball().seenVelCount() > 2 )
    {
        // Velocity too stale — only suppress vel broadcast, still allow position
        // 中文：速度太陈旧 — 仅抑制速度广播，仍允许位置广播
        // (position broadcast is more important than velocity)
        // 中文：（位置广播比速度更重要）
    }

    if ( wm.gameMode().type() != GameMode::PlayOn )
    {
        if ( agent->effector().queuedNextBallVel().r2() < std::pow( 0.5, 2 ) )
        {
            return false;
        }
    }

    if ( wm.existKickableTeammate() )
    {
        return false;
    }

    // Fix: an unconditional "everyone who sees the ball shouts" block used to
    // sit here and return true, which (a) flooded the say channel — teammates
    // shouting in the same cycle knock each other out — and (b) left the
    // refined checks below (ball-velocity change, nearest/support player)
    // permanently dead. Removed; the selective logic below is authoritative.
    // 中文：修复：这里原先有"谁看到球谁喊"的无条件广播块，(a) 同周期多人
    // 互相顶掉喊话，浪费通信带宽；(b) 使下方精细判定（球速变化、最近/
    // 支援者）永久成为死代码。已删除，以下方选择性逻辑为准。

    bool ball_vel_changed = false;

    const double cur_ball_speed = wm.ball().vel().r();

    const BallObject::State * prev_ball_state = wm.ball().getState( 1 );
    if ( prev_ball_state )
    {
        const double prev_ball_speed = prev_ball_state->vel_.r();

        double angle_diff = ( wm.ball().vel().th() - prev_ball_state->vel_.th() ).abs();

        dlog.addText( Logger::COMMUNICATION,
                      __FILE__": (shouldSayBall) check ball vel" );
        dlog.addText( Logger::COMMUNICATION,
                      "prev_vel=(%.2f %.2f) r=%.3f",
                      prev_ball_state->vel_.x, prev_ball_state->vel_.y,
                      prev_ball_speed );
        dlog.addText( Logger::COMMUNICATION,
                      "cur_vel=(%.2f %.2f) r=%.3f",
                      wm.ball().vel().x, wm.ball().vel().y,
                      cur_ball_speed );

        if ( cur_ball_speed > prev_ball_speed + 0.1
             || ( prev_ball_speed > 0.5
                  && cur_ball_speed < prev_ball_speed * ServerParam::i().ballDecay() * 0.5 )
             || ( prev_ball_speed > 0.5
             // Magic number (empirical constant, not named).
             // 中文：魔法数字（经验常数，未抽象为具名变量）
                  && angle_diff > 20.0 ) )
                  // Magic number (empirical constant, not named).
                  // 中文：魔法数字（经验常数，未抽象为具名变量）
        {
            dlog.addText( Logger::COMMUNICATION,
                          __FILE__": (shouldSayBall) ball vel changed." );
            ball_vel_changed = true;
        }
    }

    if ( ball_vel_changed
         && wm.lastKickerSide() != wm.ourSide()
         && ! wm.existKickableOpponent() )
    {
        dlog.addText( Logger::COMMUNICATION,
                      __FILE__": (shouldSayBall) ball vel changed. opponent kicked. no opponent kicker" );
        return true;
    }

    if ( wm.self().isKickable() )
    {
        if ( agent->effector().queuedNextBallKickable() )
        {
            if ( cur_ball_speed < 1.0 )
            {
                return false;
            }
        }

        if ( ball_vel_changed
             && agent->effector().queuedNextBallVel().r() > 1.0 )
        {
            dlog.addText( Logger::COMMUNICATION,
                          __FILE__": (shouldSayBall) kickable. ball vel changed" );
            return true;
        }

        dlog.addText( Logger::COMMUNICATION,
                      __FILE__": (shouldSayBall) kickable, but no say" );
        return false;
    }


    const PlayerObject * ball_nearest_teammate = NULL;
    const PlayerObject * second_ball_nearest_teammate = NULL;

    const PlayerPtrCont::const_iterator t_end = wm.teammatesFromBall().end();
    for ( PlayerPtrCont::const_iterator t = wm.teammatesFromBall().begin();
          t != t_end;
          ++t )
    {
        if ( (*t)->isGhost() || (*t)->posCount() >= 10 ) continue;

        if ( ! ball_nearest_teammate )
        {
            ball_nearest_teammate = *t;
        }
        else if ( ! second_ball_nearest_teammate )
        {
            second_ball_nearest_teammate = *t;
            break;
        }
    }

    int our_min = std::min( wm.interceptTable()->selfReachCycle(),
                            wm.interceptTable()->teammateReachCycle() );
    int opp_min = wm.interceptTable()->opponentReachCycle();

    //
    // I am the nearest player to ball (or tied)
    // 中文：我是离球最近的球员（或并列最近）
    //
    if ( ! ball_nearest_teammate
         || ( ball_nearest_teammate->distFromBall() > wm.ball().distFromSelf() - 3.0 )  )
    {
        dlog.addText( Logger::COMMUNICATION,
                      __FILE__": (shouldSayBall) maybe nearest to ball" );
        //return true;

        if ( ball_vel_changed
             || ( opp_min <= 1 && cur_ball_speed > 1.0 ) )
        {
            dlog.addText( Logger::COMMUNICATION,
                          __FILE__": (shouldSayBall) nearest to ball. ball vel changed?" );
            return true;
        }
    }

    if ( ball_nearest_teammate
         && wm.ball().distFromSelf() < 20.0
         && 1.0 < ball_nearest_teammate->distFromBall()
         && ball_nearest_teammate->distFromBall() < 6.0
         && ( opp_min <= our_min + 1
              || ball_vel_changed ) )
    {
        dlog.addText( Logger::COMMUNICATION,
                      __FILE__": (shouldSayBall) support nearest player" );
        return true;
    }

#if 0
    if ( ball_nearest_teammate
         && second_ball_nearest_teammate
         && ( ball_nearest_teammate->distFromBall()
         // the ball nearest player
         // 中文：距球最近的球员
              > ServerParam::i().visibleDistance() - 0.5 )
              // over vis dist
              // 中文：超出可视距离
         && ( second_ball_nearest_teammate->distFromBall() > wm.ball().distFromSelf() - 5.0 )
         // I am second
         // 中文：我是第二
         )
    {
        dlog.addText( Logger::COMMUNICATION,
                      __FILE__": (shouldSayBall) second nearest to ball" );
        return true;
    }
#endif
    return false;
}

/*-------------------------------------------------------------------*/
/*!

 */
/*!
  \brief 判断是否应当广播“对方门将”信息（当球逼近其球门时很有价值）。
  判据（均基于本地 wm 对对方门将的观测）：
    - 门将必须“本周期看到位置、看到身体朝向、号码已确认、离自己<25、处于对方球门
      附近区域（x 在 37~52.5、|y|<20）”；
    - 进一步要求球下一周期位置落在对方球门 18 单位范围内。
  满足则返回 true，提示应当用 GoalieMessage/BallGoalieMessage 广播该门将。
  数据来源：本地 wm（getOpponentGoalie、ball），只读 ServerParam（对方球门坐标）。
 */
bool
SampleCommunication::shouldSayOpponentGoalie( const PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();

    const PlayerObject * goalie = wm.getOpponentGoalie();

    if ( ! goalie )
    {
        return false;
    }

    if ( goalie->seenPosCount() == 0
         && goalie->bodyCount() == 0
         && goalie->unum() != Unum_Unknown
         && goalie->unumCount() == 0
         && goalie->distFromSelf() < 25.0
         && 53.0 - 16.0 < goalie->pos().x
         && goalie->pos().x < 52.5
         && goalie->pos().absY() < ServerParam::i().pitchHalfWidth() * 0.59 ) // 中文：合规化 20.0→pitchHalfWidth()*0.59（等价）
    {
        Vector2D goal_pos = ServerParam::i().theirTeamGoalPos();
        Vector2D ball_next = wm.ball().pos() + wm.ball().vel();

        if ( ball_next.dist2( goal_pos ) < std::pow( 18.0, 2 ) )
        {
            return true;
        }
    }

    return false;
}

/*-------------------------------------------------------------------*/
/*!

 */
/*!
  \brief 门将专用：判断是否应广播整体态势（当可见球员足够多时）。
  逻辑：若本地球员是门将，且 wm 中“号码已确认（unumCount==0）”的球员数 >= 5，
        则返回 true（可见局面较完整，适合广播整体态势）。当前在 sayBallAndPlayers
        中该结果被强制置 false（goalie_say_situation=false），即暂未启用。
  数据来源：本地 wm（self.goalie、allPlayers）。
 */
bool
SampleCommunication::goalieSaySituation( const rcsc::PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();

    if ( ! wm.self().goalie() )
    {
        return false;
    }

    int player_count = 0;

    const AbstractPlayerCont::const_iterator end = wm.allPlayers().end();
    for ( AbstractPlayerCont::const_iterator p = wm.allPlayers().begin();
          p != end;
          ++p )
    {
        if ( (*p)->unumCount() == 0 )
        {
            ++player_count;
        }
    }

    if ( player_count >= 5 )
    {
        return true;
    }

    return false;
}

/*-------------------------------------------------------------------*/
/*!

 */
/*!
  \brief 主喊话逻辑：在所有待广播对象中按优先级评分，用有限带宽打包并 say。
  流程：
    1) 先判断是否“应当说”（shouldSayBall/shouldSayOpponentGoalie 或轮到自己喊话）；
    2) 构造 23 个评分对象（0=球, 1..11=队友, 12..23=对手），基础分 = 距上次 hear 的
       周期数（越久没听到越该说）；
    3) 对球与每个球员，依据“是否可踢/可见/距球远近/号码确认度”调整分数；
    4) 剔除“非法（看不见）”的对象，按分数排序；
    5) 按可用消息长度，依次尝试发送：仅球 → 球+球员/门将 → 门将+球员 →
       三球员 → 两球员 → 单球员。优先保证球被广播。
  返回 true 表示已加入至少一条 say 消息。
  数据来源：全部来自本地 wm 与 audioMemory（队友 hear 记录），去中心化。
 */
bool
SampleCommunication::sayBallAndPlayers( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();

    const int current_len = agent->effector().getSayMessageLength();

    const bool should_say_ball = shouldSayBall( agent );
    const bool should_say_goalie = shouldSayOpponentGoalie( agent );
    const bool goalie_say_situation = false;
    // Goalie situation broadcast currently disabled (goalieSaySituation forced to false)
    // 中文：当前暂未启用门将态势广播（goalieSaySituation 的结果被强制置为 false）

    // if 'no broadcast ball, no broadcast GK, not own shout turn, no message yet this cycle',
    // 中文：若“无需广播球、无需广播门将、非轮到自己喊话、且本周期尚未累积任何消息”，
    // Then no communicable content this cycle; return directly.
    // 中文：则本周期没有可发送的通信内容，直接返回。
    if ( ! should_say_ball
         && ! should_say_goalie
         && ! goalie_say_situation
         && currentSenderUnum() != wm.self().unum()
         && current_len == 0 )
    {
        dlog.addText( Logger::COMMUNICATION,
                      __FILE__": (sayBallAndPlayers) no send situation" );
        return false;
    }

    const int available_len = ServerParam::i().playerSayMsgSize() - current_len;

    const AudioMemory & am = wm.audioMemory();

    //
    // Init each object's priority score to fixed 1000 (then adjust by visibility / distance to ball, etc.)
    // 中文：用固定值 1000 初始化每个对象的优先级分数（随后按可见性/距球远近等调整）
    //

    std::vector< ObjectScore > objects( 23 );
    // Total 23 scoring objects: 0=ball, 1..11=teammates, 12..23=opponents
    // 中文：共 23 个评分对象：0=球, 1..11=队友, 12..23=对手

    for ( int i = 0; i < 23; ++i )
    {
        objects[i].number_ = i;
        objects[i].score_ = 1000.0;
    }

    //
    // Base score = cycles since last hear of this object (longer since heard -> broadcast more needed)
    // 中文：基础分 = 距上次 hear 该对象的周期数（越久没听到，越需要广播）
    //
    objects[0].score_ = wm.time().cycle() - am.ballTime().cycle();

    {
        const AudioMemory::PlayerRecord::const_iterator end = am.playerRecord().end();
        for ( AudioMemory::PlayerRecord::const_iterator p = am.playerRecord().begin();
              p != end;
              ++p )
        {
            int num = p->second.unum_;
            if ( num < 1 || 22 < num )
            {
                continue;
            }

            objects[num].score_ = wm.time().cycle() -  p->first.cycle();
        }
    }

    //
    // Opponent GK: refresh base score by time since last hear GK (take min, longer = more worth saying)
    // 中文：对方门将：用“距上次 hear 门将”的时长刷新其基础分（取较小值，越久越该说）
    //
    if ( 1 <= wm.theirGoalieUnum()
         && wm.theirGoalieUnum() <= 11 )
    {
        int num = wm.theirGoalieUnum() + 11;
        double diff = wm.time().cycle() - am.goalieTime().cycle();
        objects[num].score_ = std::min( objects[num].score_, diff );
    }

#ifdef DEBUG_PRINT
    for ( int i = 0; i < 23; ++i )
    {
        dlog.addText( Logger::COMMUNICATION,
                      __FILE__": base score: %s %d = %f",
                      ( i == 0 ? "ball" : i <= 11 ? "teammate" : "opponent" ),
                      ( i <= 11 ? i : i - 11 ),
                      objects[i].score_ );
    }
#endif

    //
    // Ball: adjust priority score based on kickable / visible / should-say
    // 中文：球：根据是否可踢 / 可见 / 应当说，调整球的优先级分数
    //

    if ( wm.self().isKickable() )
    {
        if ( agent->effector().queuedNextBallKickable() )
        {
            objects[0].score_ = -65535.0;
        }
        else
        {
            objects[0].score_ = 1000.0;
        }
    }
    else if ( wm.ball().seenPosCount() > 0
              || wm.ball().seenVelCount() > 1
              || wm.existKickableTeammate() )
    {
        objects[0].score_ = -65535.0;
    }
    else if ( should_say_ball )
    {
        objects[0].score_ = 1000.0;
    }
    else if ( objects[0].score_ > 0.0
              && ! wm.ball().stateRecord().empty() )
    {
        const BallObject::State & prev_state = wm.ball().stateRecord().front();

        double angle_diff = ( wm.ball().vel().th() - prev_state.vel_.th() ).abs();
        double prev_speed = prev_state.vel_.r();
        double cur_speed = wm.ball().vel().r();

        if ( cur_speed > prev_speed + 0.1
             || ( prev_speed > 0.5
                  && cur_speed < prev_speed * ServerParam::i().ballDecay() * 0.5 )
             || ( prev_speed > 0.5
             // Magic number (empirical constant, not named).
             // 中文：魔法数字（经验常数，未抽象为具名变量）
                  && angle_diff > 20.0 ) )
                  // Magic number (empirical constant, not named).
                  // 中文：魔法数字（经验常数，未抽象为具名变量）
        {
            objects[0].score_ = 1000.0;
        }
        else
        {
            objects[0].score_ *= 0.5;
        }
    }

    //
    // Player scoring:
    // 中文：球员评分：
    // 1. if player number not directly seen (unumCount>=2), set its score to illegal value (-65535),
    // 中文：1. 若球员号码未被直接看见（unumCount>=2），将其分数置为非法值（-65535），
    // Subsequently excluded; not broadcast.
    // 中文：随后会被剔除，不参与广播；
    // 2. lower priority by "weighted distance to ball" and "number confidence": farther from ball, lower
    // 中文：2. 依据“到球的（加权）距离”与“号码确认度”降低优先级：离球越远、号码越
    // Uncertain; lower score (less worth broadcasting).
    // 中文：不确定，分数越低（越不值得广播）。
    //
    {
        const double variance = 30.0;
        // Magic number (empirical constant, not named).
        // 中文：魔法数字（经验常数，未抽象为具名变量）
        const double x_rate = 1.0;
        // Magic number (empirical constant, not named).
        // 中文：魔法数字（经验常数，未抽象为具名变量）
        const double y_rate = 0.5;
        // Magic number (empirical constant, not named).
        // 中文：魔法数字（经验常数，未抽象为具名变量）

        const int min_step = std::min( std::min( wm.interceptTable()->opponentReachCycle(),
                                                 wm.interceptTable()->teammateReachCycle() ),
                                       wm.interceptTable()->selfReachCycle() );

        const Vector2D ball_pos = wm.ball().inertiaPoint( min_step );

        for ( int unum = 1; unum <= 11; ++unum )
        {
            {
                const AbstractPlayerObject * t = wm.ourPlayer( unum );
                if ( ! t
                     || t->unumCount() >= 2 )
                {
                    objects[unum].score_ = -65535.0;
                }
                else
                {
                    double d = distance_from_ball( t, ball_pos, x_rate, y_rate );
                    objects[unum].score_ *= distance_rate( d, variance );
                    objects[unum].score_ *= std::pow( 0.3, t->unumCount() );
                    objects[unum].player_ = t;
                }
            }
            {
                const AbstractPlayerObject * o = wm.theirPlayer( unum );
                if ( ! o
                     || o->unumCount() >= 2 )
                {
                    objects[unum + 11].score_ = -65535.0;
                }
                else
                {
                    double d = distance_from_ball( o, ball_pos, x_rate, y_rate );
                    objects[unum + 11].score_ *= distance_rate( d, variance );
                    // Fix: was objects[unum] — the unum-confidence penalty for an
                    // OPPONENT was applied to the TEAMMATE slot with the same
                    // number (original agent2d uses unum + 11 for opponents).
                    // 中文：修复：原写 objects[unum] —— 对手的号码置信度惩罚被
                    // 错误打到同号队友槽位上（原版 agent2d 对手用 unum+11）。
                    objects[unum + 11].score_ *= std::pow( 0.3, o->unumCount() );
                    objects[unum + 11].player_ = o;
                }
            }
        }
    }

    //
    // Filter out illegal (unseen/unconfirmed unum) objects, keep only broadcast-worthy ones
    // 中文：剔除“非法（看不见/号码未确认）”的对象，只保留值得广播的
    //

    objects.erase( std::remove_if( objects.begin(),
                                   objects.end(),
                                   ObjectScore::IllegalChecker() ),
                   objects.end() );


    //
    // Sort by priority score descending; higher score broadcast first
    // 中文：按优先级分数从高到低排序，分数越高越优先被广播
    //
    std::sort( objects.begin(), objects.end(),
               ObjectScore::Compare() );


#ifdef DEBUG_PRINT
    for ( std::vector< ObjectScore >::const_iterator it = objects.begin();
          it != objects.end();
          ++it )
    {
        // if ( it->score_ < 0.0 ) break;

        dlog.addText( Logger::COMMUNICATION,
                      __FILE__": rated score: %s %d = %f",
                      ( it->number_ == 0 ? "ball" : it->number_ <= 11 ? "teammate" : "opponent" ),
                      ( it->number_ <= 11 ? it->number_ : it->number_ - 11 ),
                      it->score_ );
    }
#endif

    // Iterate sorted objects, pick this cycle's content by "ball first, then player" rule:
    // 中文：遍历排序后的对象，按“先球后球员”的规则挑选本周期要发送的内容：
    // On ball, mark can_send_ball; on player, add to send_players (max 3),
    // 中文：遇到球则标记 can_send_ball；遇到球员则加入 send_players（最多 3 个），
    // Stop once a "ball + player" pair forms or 3 players have been collected.
    // 中文：一旦能凑成“球+球员”或已收集满 3 个球员即停止。
    bool can_send_ball = false;
    bool send_ball_and_player = false;
    std::vector< ObjectScore > send_players;

    for ( std::vector< ObjectScore >::iterator it = objects.begin();
          it != objects.end();
          ++it )
    {
        if ( it->number_ == 0 )
        {
            can_send_ball = true;
            if ( send_players.size() == 1 )
            {
                send_ball_and_player = true;
                break;
            }
        }
        else
        {
            send_players.push_back( *it );

            if ( can_send_ball )
            {
                send_ball_and_player = true;
                break;
            }

            if ( send_players.size() >= 3 )
            {
                break;
            }
        }
    }

    if ( should_say_ball )
    {
        can_send_ball = true;
    }

    Vector2D ball_vel = agent->effector().queuedNextBallVel();
    if ( wm.self().isKickable()
         && agent->effector().queuedNextBallKickable() )
    {
        // Zero the ball speed: still in possession next cycle, speed is meaningless, avoid misleading teammates
        // 中文：使球速失效（置 0）：下一周期自己仍控球，球速无意义，避免误导队友
        ball_vel.assign( 0.0, 0.0 );
        dlog.addText( Logger::COMMUNICATION,
                      __FILE__": (sayBallAndPlayers) next cycle kickable." );
    }

    if ( wm.existKickableOpponent() )
    {
        ball_vel.assign( 0.0, 0.0 );
    }

    //
    // Case A: send ball info only (insufficient space for a player)
    // 中文：情形 A：仅发送球信息（空间不足以附带球员时）
    //
    if ( can_send_ball
         && ! send_ball_and_player
         && available_len >= BallMessage::slength() )
    {
        if ( available_len >= BallPlayerMessage::slength() )
        {
            agent->addSayMessage( new BallPlayerMessage( agent->effector().queuedNextBallPos(),
                                                         ball_vel,
                                                         wm.self().unum(),
                                                         agent->effector().queuedNextSelfPos(),
                                                         agent->effector().queuedNextSelfBody() ) );
            updatePlayerSendTime( wm, wm.ourSide(), wm.self().unum() );
        }
        else
        {
            agent->addSayMessage( new BallMessage( agent->effector().queuedNextBallPos(),
                                                   ball_vel ) );
        }
        M_ball_send_time = wm.time();
        dlog.addText( Logger::COMMUNICATION,
                      __FILE__": (sayBallAndPlayers) only ball" );
        return true;
    }

    //
    // Case B: send 'ball + one player (or opp GK)', choose message type by available length
    // 中文：情形 B：发送“球 + 一个球员（或对方门将）”，依可用长度选择消息类型
    //
    if ( send_ball_and_player )
    {
        if ( should_say_goalie
             && available_len >= BallGoalieMessage::slength() )
        {
            const PlayerObject * goalie = wm.getOpponentGoalie();
            agent->addSayMessage( new BallGoalieMessage( agent->effector().queuedNextBallPos(),
                                                         ball_vel,
                                                         goalie->pos() + goalie->vel(),
                                                         goalie->body() ) );
            M_ball_send_time = wm.time();
            updatePlayerSendTime( wm, goalie->side(), goalie->unum() );

            dlog.addText( Logger::COMMUNICATION,
                          __FILE__": (sayBallAndPlayers) ball and goalie" );
            return true;
        }

        if ( available_len >= BallPlayerMessage::slength() )
        {
            const AbstractPlayerObject * p0 = send_players[0].player_;
            if ( p0->unum() == wm.self().unum() )
            {
                agent->addSayMessage( new BallPlayerMessage( agent->effector().queuedNextBallPos(),
                                                             ball_vel,
                                                             wm.self().unum(),
                                                             agent->effector().queuedNextSelfPos(),
                                                             agent->effector().queuedNextSelfBody() ) );
            }
            else
            {
                agent->addSayMessage( new BallPlayerMessage( agent->effector().queuedNextBallPos(),
                                                             ball_vel,
                                                             send_players[0].number_,
                                                             p0->pos() + p0->vel(),
                                                             p0->body() ) );

            }
            M_ball_send_time = wm.time();
            updatePlayerSendTime( wm, p0->side(), p0->unum() );

            dlog.addText( Logger::COMMUNICATION,
                          __FILE__": (sayBallAndPlayers) ball and player %c%d",
                          p0->side() == wm.ourSide() ? 'T' : 'O', p0->unum() );
            return true;
        }
    }

    //
    // Case C: no ball, send player info alone (choose GK+player / GK / three/two/single player by available length)
    // 中文：情形 C：不含球，单独发送球员信息（按可用长度选择 门将+球员 / 门将 / 三/两/单球员）
    //

    if ( wm.ball().pos().x > 34.0
         && wm.ball().pos().absY() < ServerParam::i().pitchHalfWidth() * 0.59 ) // 中文：合规化 20.0→pitchHalfWidth()*0.59（等价）
    {
        const PlayerObject * goalie = wm.getOpponentGoalie();
        if ( goalie
             && goalie->seenPosCount() == 0
             && goalie->bodyCount() == 0
             && goalie->pos().x > 53.0 - 16.0
             && goalie->pos().absY() < ServerParam::i().pitchHalfWidth() * 0.59 // 中文：合规化 20.0→pitchHalfWidth()*0.59（等价）
             && goalie->unum() != Unum_Unknown
             && goalie->distFromSelf() < 25.0 )
        {
            if ( available_len >= GoalieAndPlayerMessage::slength() )
            {
                const AbstractPlayerObject * player = static_cast< AbstractPlayerObject * >( 0 );

                for ( std::vector< ObjectScore >::const_iterator it = send_players.begin();
                      it != send_players.end();
                      ++it )
                {
                    if ( it->player_->unum() != goalie->unum()
                         && it->player_->side() != goalie->side()  )
                    {
                        player = it->player_;
                        break;
                    }
                }

                if ( player )
                {
                    Vector2D goalie_pos = goalie->pos() + goalie->vel();
                    goalie_pos.x = bound( 53.0 - 16.0, goalie_pos.x, 52.9 );
                    goalie_pos.y = bound( -19.9, goalie_pos.y, +19.9 );
                    agent->addSayMessage( new GoalieAndPlayerMessage( goalie->unum(),
                                                                      goalie_pos,
                                                                      goalie->body(),
                                                                      ( player->side() == wm.ourSide()
                                                                        ? player->unum()
                                                                        : player->unum() + 11 ),
                                                                      player->pos() + player->vel() ) );

                    updatePlayerSendTime( wm, goalie->side(), goalie->unum() );
                    updatePlayerSendTime( wm, player->side(), player->unum() );

                    dlog.addText( Logger::COMMUNICATION,
                                  __FILE__": say goalie and player: goalie=%d (%.2f %.2f) body=%.1f,"
                                  " player=%s[%d] (%.2f %.2f)",
                                  goalie->unum(),
                                  goalie->pos().x,
                                  goalie->pos().y,
                                  goalie->body().degree(),
                                  ( player->side() == wm.ourSide() ? "teammate" : "opponent" ),
                                  player->unum() );
                    return true;
                }
            }

            if ( available_len >= GoalieMessage::slength() )
            {
                Vector2D goalie_pos = goalie->pos() + goalie->vel();
                goalie_pos.x = bound( 53.0 - 16.0, goalie_pos.x, 52.9 );
                goalie_pos.y = bound( -19.9, goalie_pos.y, +19.9 );
                agent->addSayMessage( new GoalieMessage( goalie->unum(),
                                                         goalie_pos,
                                                         goalie->body() ) );
                M_ball_send_time = wm.time();
                M_opponent_send_time[goalie->unum()] = wm.time();

                dlog.addText( Logger::COMMUNICATION,
                              __FILE__": say goalie info: %d pos=(%.1f %.1f) body=%.1f",
                              goalie->unum(),
                              goalie->pos().x,
                              goalie->pos().y,
                              goalie->body().degree() );
                return true;
            }
        }
    }

    if ( send_players.size() >= 3
         && available_len >= ThreePlayerMessage::slength() )
    {
        const AbstractPlayerObject * p0 = send_players[0].player_;
        const AbstractPlayerObject * p1 = send_players[1].player_;
        const AbstractPlayerObject * p2 = send_players[2].player_;
        agent->addSayMessage( new ThreePlayerMessage( send_players[0].number_,
                                                      p0->pos() + p0->vel(),
                                                      send_players[1].number_,
                                                      p1->pos() + p1->vel(),
                                                      send_players[2].number_,
                                                      p2->pos() + p2->vel() ) );

        updatePlayerSendTime( wm, p0->side(), p0->unum() );
        updatePlayerSendTime( wm, p1->side(), p1->unum() );
        updatePlayerSendTime( wm, p2->side(), p2->unum() );

        dlog.addText( Logger::COMMUNICATION,
                      __FILE__": say three players %c%d %c%d %c%d",
                      p0->side() == wm.ourSide() ? 'T' : 'O', p0->unum(),
                      p1->side() == wm.ourSide() ? 'T' : 'O', p1->unum(),
                      p2->side() == wm.ourSide() ? 'T' : 'O', p2->unum() );
        return true;
    }

    if ( send_players.size() >= 2
         && available_len >= TwoPlayerMessage::slength() )
    {
        const AbstractPlayerObject * p0 = send_players[0].player_;
        const AbstractPlayerObject * p1 = send_players[1].player_;
        agent->addSayMessage( new TwoPlayerMessage( send_players[0].number_,
                                                    p0->pos() + p0->vel(),
                                                    send_players[1].number_,
                                                    p1->pos() + p1->vel() ) );

        updatePlayerSendTime( wm, p0->side(), p0->unum() );
        updatePlayerSendTime( wm, p1->side(), p1->unum() );

        dlog.addText( Logger::COMMUNICATION,
                      __FILE__": say two players %c%d %c%d",
                      p0->side() == wm.ourSide() ? 'T' : 'O', p0->unum(),
                      p1->side() == wm.ourSide() ? 'T' : 'O', p1->unum() );
        return true;
    }

    if ( send_players.size() >= 1
         && available_len >= GoalieMessage::slength() )
    {
        const AbstractPlayerObject * p0 = send_players[0].player_;

        if ( p0->side() == wm.theirSide()
             && p0->goalie()
             && p0->pos().x > 53.0 - 16.0
             && p0->pos().absY() < ServerParam::i().pitchHalfWidth() * 0.59 // 中文：合规化 20.0→pitchHalfWidth()*0.59（等价）
             && p0->distFromSelf() < 25.0 )
        {
            Vector2D goalie_pos = p0->pos() + p0->vel();
            goalie_pos.x = bound( 53.0 - 16.0, goalie_pos.x, 52.9 );
            goalie_pos.y = bound( -19.9, goalie_pos.y, +19.9 );
            agent->addSayMessage( new GoalieMessage( p0->unum(),
                                                     goalie_pos,
                                                     p0->body() ) );
            updatePlayerSendTime( wm, p0->side(), p0->unum() );

            dlog.addText( Logger::COMMUNICATION,
                          __FILE__": (sayBallAndPlayers) ball and goalie %c%d",
                          p0->side() == wm.ourSide() ? 'T' : 'O', p0->unum() );
            return true;
        }
    }

    if ( send_players.size() >= 1
         && available_len >= OnePlayerMessage::slength() )
    {
        const AbstractPlayerObject * p0 = send_players[0].player_;
        agent->addSayMessage( new OnePlayerMessage( send_players[0].number_,
                                                    p0->pos() + p0->vel() ) );

        updatePlayerSendTime( wm, p0->side(), p0->unum() );

        dlog.addText( Logger::COMMUNICATION,
                      __FILE__": say one players %c%d",
                      p0->side() == wm.ourSide() ? 'T' : 'O', p0->unum() );
    }

    return true;
}

/*-------------------------------------------------------------------*/
/*!

 */
/*!
  \brief 备选喊话路径：广播球（+对方门将/对手）信息（当前未被 execute 直接调用）。
  逻辑：
    - 先检查可用消息长度，并排除“本周期没看到球/球速”或“已有队友控球”的情况；
    - 计算自身与队友到球的截球步数，判断是否“应当说”（自己可踢、或离球最近、
      或作为第二近者）；
    - 若球将进入对方危险区且轮到本方喊话，则尝试用 BallGoalieMessage 同时广播
      对方的门将；
    - 否则尝试 BallPlayerMessage 附带一名离球陷阱点最近的对手；
    - 最后退化为仅广播 BallMessage。
  返回 true 表示已发送。数据来源：本地 wm（ball、interceptTable、opponentsFromBall 等）。
 */
bool
SampleCommunication::sayBall( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();

    const int current_len = agent->effector().getSayMessageLength();
    const int available_len = ServerParam::i().playerSayMsgSize() - current_len;

    if ( available_len < BallMessage::slength() )
    {
        return false;
    }

    // v12.8 P0-1: Allow fallback broadcast when nearest + stale
    // 中文：v12.8 P0-1: 最近者+球位陈旧时允许兜底广播
    if ( wm.ball().seenPosCount() > 0 )
    {
        // Didn't see ball this cycle — only allow if ball is stale and I'm nearest
        // 中文：本周期没看到球 — 仅在球位陈旧且我是最近者时允许
        const bool ball_is_stale = ( wm.ball().posCount() > 2 );
        const bool i_am_nearest = ( wm.interceptTable()->selfReachCycle()
                                    <= wm.interceptTable()->teammateReachCycle() );
        if ( ! ball_is_stale || ! i_am_nearest )
        {
            return false;
        }
        // Fallback: broadcast estimated position (better than silence)
        // 中文：兜底：广播估算球位（比沉默好）
        dlog.addText( Logger::COMMUNICATION,
                      __FILE__": (sayBall) fallback broadcast estimated pos (posCount=%d)",
                      wm.ball().posCount() );
    }
    else if ( wm.ball().seenVelCount() > 1 )
    {
        // Saw position but velocity stale — still broadcast position (skip vel)
        // 中文：看到位置但速度陈旧 — 仍广播位置（跳过速度）
        // Don't return false; let the message be constructed with position only
        // 中文：不 return false；让消息仅用位置构造
    }

    if ( wm.gameMode().type() != GameMode::PlayOn )
    {
        if ( agent->effector().queuedNextBallVel().r2() < 0.5*0.5 )
        {
            return false;
        }
    }

#if 1
    if ( wm.existKickableTeammate()
         //|| wm.existKickableOpponent()
         )
    {
        return false;
    }
#endif

    const PlayerObject * ball_nearest_teammate = NULL;
    const PlayerObject * second_ball_nearest_teammate = NULL;

    const PlayerPtrCont::const_iterator t_end = wm.teammatesFromBall().end();
    for ( PlayerPtrCont::const_iterator t = wm.teammatesFromBall().begin();
          t != t_end;
          ++t )
    {
        if ( (*t)->isGhost() || (*t)->posCount() >= 10 ) continue;

        if ( ! ball_nearest_teammate )
        {
            ball_nearest_teammate = *t;
        }
        else if ( ! second_ball_nearest_teammate )
        {
            second_ball_nearest_teammate = *t;
            break;
        }
    }

    int self_min = wm.interceptTable()->selfReachCycle();
    int mate_min = wm.interceptTable()->teammateReachCycle();
    int our_min = std::min( self_min, mate_min );
    int opp_min = wm.interceptTable()->opponentReachCycle();


    bool send_ball = false;
    if ( wm.self().isKickable()
    // self can kick ball now (i.e. has possession)
    // 中文：自己当前可踢球（即控球）
         || ( ! ball_nearest_teammate
              || ( ball_nearest_teammate->distFromBall()
                   > wm.ball().distFromSelf() - 3.0 )
                   // self nearest to ball (or tied)
                   // 中文：自己离球最近（或并列最近）
              || ( wm.ball().distFromSelf() < 20.0
                   && ball_nearest_teammate->distFromBall() < 6.0
                   && ball_nearest_teammate->distFromBall() > 1.0
                   && opp_min <= mate_min + 1 ) )
         || ( second_ball_nearest_teammate
              && ( ball_nearest_teammate->distFromBall()
              // nearest teammate to ball
              // 中文：离球最近的队友
                   > ServerParam::i().visibleDistance() - 0.5 )
                   // Beyond visible distance
                   // 中文：超过可见距离
              && ( second_ball_nearest_teammate->distFromBall()
                   > wm.ball().distFromSelf() - 5.0 ) ) )
                   // self second nearest to ball
                   // 中文：自己离球第二近
    {
        send_ball = true;
    }

    //     const PlayerObject * nearest_opponent = wm.getOpponentNearestToBall( 10 );
    //     if ( nearest_opponent
    //          && ( nearest_opponent->distFromBall() >= 10.0
    //               || nearest_opponent->distFromBall() < nearest_opponent->playerTypePtr()->kickableArea() + 0.1 ) )
    //     {
    //         send_ball = false;
    //         return false;
    //     }

    Vector2D ball_vel = agent->effector().queuedNextBallVel();
    if ( wm.self().isKickable()
         && agent->effector().queuedNextBallKickable() )
    {
        // Still in possession next cycle: zero the ball velocity (ball speed is meaningless; avoid misleading teammates)
        // 中文：下一周期自己仍控球，把球速置 0（球速无意义，避免误导队友）
        ball_vel.assign( 0.0, 0.0 );
        dlog.addText( Logger::COMMUNICATION,
                      __FILE__": (sayBall) say ball status. next cycle kickable." );
    }

    Vector2D ball_trap_pos = wm.ball().inertiaPoint( our_min );

    //
    // Case: broadcast 'ball + opp GK' (ball entering opp danger zone and our turn to shout)
    // 中文：情形：广播“球 + 对方门将”（球将进入对方危险区且轮到本方喊话时）
    //
    if ( send_ball
         && ( wm.existKickableTeammate()
              || our_min <= opp_min + 1 )
         && ball_trap_pos.x > 34.0
         && ball_trap_pos.absY() < ServerParam::i().pitchHalfWidth() * 0.59 // 中文：合规化 20.0→pitchHalfWidth()*0.59（等价）
         && available_len >= BallGoalieMessage::slength() )
    {
        if ( shouldSayOpponentGoalie( agent ) )
        {
            const PlayerObject * goalie = wm.getOpponentGoalie();
            agent->addSayMessage( new BallGoalieMessage( agent->effector().queuedNextBallPos(),
                                                         ball_vel,
                                                         goalie->pos() + goalie->vel(),
                                                         goalie->body() ) );
            M_ball_send_time = wm.time();
            updatePlayerSendTime( wm, goalie->side(), goalie->unum() );

            dlog.addText( Logger::COMMUNICATION,
                          __FILE__": (sayBall) say ball/goalie status" );
            return true;
        }
    }

    //
    // Case: broadcast 'ball + one opponent' (prefer opponent nearest the ball trap point)
    // 中文：情形：广播“球 + 一名对手”（优先离球陷阱点最近的对手）
    //
    if ( send_ball
         // && ball_nearest_teammate
         // && mate_min <= 3
         && available_len >= BallPlayerMessage::slength() )
    {
        // static GameTime s_last_opponent_send_time( 0, 0 );
        // static int s_last_sent_opponent_unum = Unum_Unknown;

        const PlayerObject * opponent = static_cast< const PlayerObject * >( 0 );

        Vector2D opp_trap_pos = wm.ball().inertiaPoint( opp_min );

        const PlayerPtrCont::const_iterator o_end = wm.opponentsFromBall().end();
        for ( PlayerPtrCont::const_iterator o = wm.opponentsFromBall().begin();
              o != o_end;
              ++o )
        {
            if ( (*o)->seenPosCount() > 0 ) continue;
            if ( (*o)->unum() == Unum_Unknown ) continue;
            if ( (*o)->unumCount() > 0 ) continue;
            if ( (*o)->bodyCount() > 0 ) continue;
            if ( (*o)->pos().dist2( opp_trap_pos ) > 15.0*15.0 ) continue;
            // if ( (*o)->distFromBall() > 20.0 ) continue;
            // if ( (*o)->distFromSelf() > 20.0 ) continue;

            // if ( (*o)->unum() == s_last_sent_opponent_unum
            //      && s_last_opponent_send_time.cycle() >= wm.time().cycle() - 1 )
            // {
            //     continue;
            // }

            opponent = *o;
            break;
        }

        if ( opponent )
        {
            // s_last_opponent_send_time = wm.time();
            // s_last_sent_opponent_unum = opponent->unum();

            agent->addSayMessage( new BallPlayerMessage( agent->effector().queuedNextBallPos(),
                                                         ball_vel,
                                                         opponent->unum() + 11,
                                                         opponent->pos(),
                                                         opponent->body() ) );
            M_opponent_send_time[opponent->unum()] = wm.time();

            dlog.addText( Logger::COMMUNICATION,
                          __FILE__": (sayBall) say ball/opponent status. opponent=%d",
                          opponent->unum() );
            return true;
        }
    }

    if ( send_ball )
    {
        agent->addSayMessage( new BallMessage( agent->effector().queuedNextBallPos(),
                                               ball_vel ) );
        M_ball_send_time = wm.time();
        dlog.addText( Logger::COMMUNICATION,
                      __FILE__": (sayBall) say ball only" );
        return true;
    }

    return false;
}

/*-------------------------------------------------------------------*/
/*!

 */
/*!
  \brief 备选喊话路径：广播对方门将位置/身体朝向（当前未被 execute 直接调用）。
  逻辑：若 shouldSayOpponentGoalie() 成立（球逼近对方球门且门将可见），则把门将
        位置（含速度预测并夹取到对方球门线附近范围）、身体朝向打包成 GoalieMessage
        广播，并记录该对手的上次广播时刻。
  数据来源：本地 wm（getOpponentGoalie、ball），只读 ServerParam。
 */
bool
SampleCommunication::sayGoalie( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();

    // GK info: only broadcast opponent GK when ball is in chance area.
    // 中文：门将信息：当球处于对方危险区（chance area）时，才值得广播对方门将
    const int current_len = agent->effector().getSayMessageLength();
    const int available_len = ServerParam::i().playerSayMsgSize() - current_len;

    if ( available_len < GoalieMessage::slength() )
    {
        return false;
    }

    if ( shouldSayOpponentGoalie( agent ) )
    {
        const PlayerObject * goalie = wm.getOpponentGoalie();
        Vector2D goalie_pos = goalie->pos() + goalie->vel();
        goalie_pos.x = bound( 53.0 - 16.0, goalie_pos.x, 52.9 );
        goalie_pos.y = bound( -19.9, goalie_pos.y, +19.9 );
        agent->addSayMessage( new GoalieMessage( goalie->unum(),
                                                 goalie_pos,
                                                 goalie->body() ) );
        M_ball_send_time = wm.time();
        updatePlayerSendTime( wm, goalie->side(), goalie->unum() );

        dlog.addText( Logger::COMMUNICATION,
                      __FILE__": say goalie info: %d pos=(%.1f %.1f) body=%.1f",
                      goalie->unum(),
                      goalie->pos().x,
                      goalie->pos().y,
                      goalie->body().degree() );
        return true;
    }

    return false;
}

/*-------------------------------------------------------------------*/
/*!

 */
/*!
  \brief 备选喊话路径：广播“自己能在几步内截到球”（当前未被 execute 直接调用）。
  逻辑：仅比赛进行中、且本周期看到球时才考虑；若自身截球步数不劣于队友与对手、
        且 <=10 步，则发送 InterceptMessage(自己可截球, 号码, 步数)。
  作用：让队友知道“球归我截”，便于其它角色让出路线/提前跑位。
  数据来源：本地 wm（interceptTable、self）。只读 ServerParam 不适用。
 */
bool
SampleCommunication::sayIntercept( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();

    const int current_len = agent->effector().getSayMessageLength();
    const int available_len = ServerParam::i().playerSayMsgSize() - current_len;

    if ( available_len < InterceptMessage::slength() )
    {
        return false;
    }

    if ( wm.gameMode().type() != GameMode::PlayOn )
    {
        return false;
    }

    if ( wm.ball().posCount() > 0
         || wm.ball().velCount() > 0 )
    {
        return false;
    }

    int self_min = wm.interceptTable()->selfReachCycle();
    int mate_min = wm.interceptTable()->teammateReachCycle();
    int opp_min = wm.interceptTable()->opponentReachCycle();

    if ( wm.self().isKickable() )
    {
        double next_dist =  agent->effector().queuedNextMyPos().dist( agent->effector().queuedNextBallPos() );
        if ( next_dist > wm.self().playerType().kickableArea() )
        {
            self_min = 10000;
        }
        else
        {
            self_min = 0;
        }
    }

    if ( self_min <= mate_min
         && self_min <= opp_min
         && self_min <= 10 )
    {
        agent->addSayMessage( new InterceptMessage( true,
                                                    wm.self().unum(),
                                                    self_min ) );
        dlog.addText( Logger::COMMUNICATION,
                      __FILE__": say self intercept info %d",
                      self_min );
        return true;
    }

    return false;
}

/*-------------------------------------------------------------------*/
/*!

 */
/*!
  \brief 备选喊话路径：广播越位线 X 坐标（当前未被 execute 直接调用）。
  逻辑：仅在“本周期已累积其它消息（current_len>0）”时附带发送；要求越位线 X>10、
        本周期看到越位线、且可见对手 >=10 人；并只在“本方截球不落后于对手”时，
        且球将落在 (0,37) 且与越位线接近时，才发送 OffsideLineMessage。
  作用：让队友获得更及时的越位线信息，辅助前插跑位。
  数据来源：本地 wm（offsideLineX、seeTime、interceptTable、ball）。
 */
bool
SampleCommunication::sayOffsideLine( PlayerAgent * agent )
{
    const int current_len = agent->effector().getSayMessageLength();

    if ( current_len == 0 )
    {
        return false;
    }

    const int available_len = ServerParam::i().playerSayMsgSize() - current_len;

    if ( available_len < OffsideLineMessage::slength() )
    {
        return false;
    }

    const WorldModel & wm = agent->world();

    if ( wm.offsideLineX() < 10.0 )
    {
        return false;
    }

    if ( wm.seeTime() != wm.time()
         || wm.offsideLineCount() > 1
         || wm.opponentsFromSelf().size() < 10 )
    {
        return false;
    }

    int s_min = wm.interceptTable()->selfReachCycle();
    int t_min = wm.interceptTable()->teammateReachCycle();
    int o_min = wm.interceptTable()->opponentReachCycle();

    if ( o_min < t_min
         && o_min < s_min )
    {
        return false;
    }

    int min_step = std::min( s_min, t_min );

    Vector2D ball_pos = wm.ball().inertiaPoint( min_step );

    if ( 0.0 < ball_pos.x
         && ball_pos.x < 37.0
         && ball_pos.x > wm.offsideLineX() - 20.0
         && std::fabs( wm.self().pos().x - wm.offsideLineX() ) < 20.0
         )
    {
        agent->addSayMessage( new OffsideLineMessage( wm.offsideLineX() ) );
        dlog.addText( Logger::COMMUNICATION,
                      __FILE__": say offside line %.1f",
                      wm.offsideLineX() );
        return true;
    }

    return false;
}

/*-------------------------------------------------------------------*/
/*!

 */
/*!
  \brief 备选喊话路径：门将广播本方防守线 X 坐标（当前未被 execute 直接调用）。
  逻辑：仅当自己是对方进攻方向门将、比赛进行中、且球将被对方带到己方 (-40,-20)
        区域、且每 3 周期一次时，发送 DefenseLineMessage(本方防守线 X)。
  作用：让队友同步防守线位置，保持队形紧凑。数据来源：本地 wm（self.goalie、
        gameMode、ball、ourDefenseLineX）。
 */
bool
SampleCommunication::sayDefenseLine( PlayerAgent * agent )
{
    const int current_len = agent->effector().getSayMessageLength();
    const int available_len = ServerParam::i().playerSayMsgSize() - current_len;

    if ( available_len < DefenseLineMessage::slength() )
    {
        return false;
    }

    const WorldModel & wm = agent->world();

    if ( std::fabs( wm.self().pos().x - wm.ourDefenseLineX() ) > 40.0 )
    {
        return false;
    }

    if ( wm.seeTime() != wm.time() )
    {
        return false;
    }

    int opp_min = wm.interceptTable()->opponentReachCycle();

    Vector2D opp_trap_pos = wm.ball().inertiaPoint( opp_min );

    if ( wm.self().goalie()
         && wm.gameMode().type() == GameMode::PlayOn
         && -40.0 < opp_trap_pos.x
         && opp_trap_pos.x < -20.0
         && wm.time().cycle() % 3 == 0 )
    {
        agent->addSayMessage( new DefenseLineMessage( wm.ourDefenseLineX() ) );
        dlog.addText( Logger::COMMUNICATION,
                      __FILE__": say defense line %.1f",
                      wm.ourDefenseLineX() );
        return true;
    }

    // CB broadcast defense line: CB x position IS the defense line reference
    // 中文：CB 广播防线位置: CB 的 x 坐标即防线参考
    // SB/DM use this to adjust depth, avoiding defensive layer fragmentation
    // 中文：SB/DM 据此调整站位深度，避免防线层次断裂
    {
        const int self_unum = wm.self().unum();
        const bool is_cb = ( self_unum == 2 || self_unum == 3 );

        if ( is_cb
             && wm.gameMode().type() == GameMode::PlayOn
             && wm.self().pos().x < -20.0
             && opp_trap_pos.x < 0.0
             && wm.time().cycle() % 5 == ( self_unum - 1 ) )
        {
            agent->addSayMessage( new DefenseLineMessage( wm.ourDefenseLineX() ) );
            dlog.addText( Logger::COMMUNICATION,
                          __FILE__": CB%d say defense line %.1f",
                          self_unum, wm.ourDefenseLineX() );
            return true;
        }
    }

    return false;
}

/*-------------------------------------------------------------------*/
/*!

 */
/*!
  \brief 备选喊话路径：广播若干队友/对手的位置信息（当前未被 execute 直接调用）。
  流程：
    1) 计算对方截球是否占优（opponent_attack）；
    2) 收集候选：自己（轮到本号码的周期）、可见且近期未广播的队友、可见且近期未
       广播的对手（对方进攻时只收对方半场/防守线前的对手）；
    3) 候选不足 3 个时再次尝试补齐队友；
    4) 按“对方进攻→按 X 坐标；否则→按到自身距离”排序，依次尝试发送三/两/单球员消息。
  作用：在有限带宽下把最需要同步的球员位置告诉队友。
  数据来源：本地 wm（teammatesFromSelf、opponentsFromSelf、interceptTable），
        并维护本地的 M_*_send_time 以避免重复广播（去中心化记录）。
 */
bool
SampleCommunication::sayPlayers( PlayerAgent * agent )
{
    static GameTime s_last_time( -1, 0 );

    const int len = agent->effector().getSayMessageLength();
    if ( len + OnePlayerMessage::slength() > ServerParam::i().playerSayMsgSize() )
    {
        return false;
    }

    const WorldModel & wm = agent->world();

    //     if ( s_last_time.cycle() >= wm.time().cycle() - 3 )
    //     {
    //         return false;
    //     }

    // if no message accumulated this cycle & current cycle isn't own number's broadcast turn
    // 中文：若本周期尚未累积任何消息，且当前周期并非“轮到本号码广播”的周期
    // (only when cycle%11 == own-number-1); skip to avoid pointless broadcast.
    // 中文：（周期数 % 11 == 自身号码-1 时才轮到），则跳过，避免无意义空发。
    if ( len == 0
         && wm.time().cycle() % 11 != wm.self().unum() - 1 )
    {
        return false;
    }

    bool opponent_attack = false;

    int opp_min = wm.interceptTable()->opponentReachCycle();
    int mate_min = wm.interceptTable()->teammateReachCycle();
    int self_min = wm.interceptTable()->selfReachCycle();

    Vector2D opp_trap_pos = wm.ball().inertiaPoint( opp_min );

    if ( opp_min <= mate_min
         && opp_min <= self_min )
    {
        if ( opp_trap_pos.x < 10.0 )
        {
            opponent_attack = true;
        }
    }

    AbstractPlayerCont candidates;
    bool include_self = false;

    // Add 'self' to candidates: own number's turn this cycle, not broadcast recently, and (not opp attack or self ahead of ball)
    // 中文：把“自己”加入候选：本周期轮到自己的号码、且近期未广播过、且（非对方进攻 或 自己在球前）
    if ( M_teammate_send_time[wm.self().unum()] != wm.time()
         && ( ! opponent_attack
              || wm.self().pos().x < opp_trap_pos.x + 10.0 )
         && wm.time().cycle() % 11 == ( wm.self().unum() - 1 ) )
    {
#ifdef DEBUG_PRINT
        dlog.addText( Logger::COMMUNICATION,
                      __FILE__": (sayPlayers) candidate self(1)" );
#endif
        candidates.push_back( &(wm.self()) );
        include_self = true;
    }

    if ( ! opponent_attack )
    {
        // Collect teammate candidates: visible, number confirmed, and not broadcast recently
        // 中文：收集队友候选：可见、号码已确认、且近期未广播过的队友
        const PlayerPtrCont::const_iterator t_end = wm.teammatesFromSelf().end();
        for ( PlayerPtrCont::const_iterator t = wm.teammatesFromSelf().begin();
              t != t_end;
              ++t )
        {
            dlog.addText( Logger::COMMUNICATION,
                          __FILE__": (sayPlayers) __ check(1) teammate %d(%.1f %.1f)",
                          (*t)->unum(),
                          (*t)->pos().x, (*t)->pos().y );

            if ( (*t)->seenPosCount() > 0 ) continue;
            //if ( (*t)->seenVelCount() > 0 ) continue;
            if ( (*t)->unumCount() > 0 ) continue;
            if ( (*t)->unum() == Unum_Unknown ) continue;

            if ( M_teammate_send_time[(*t)->unum()].cycle() >= wm.time().cycle() - 1 )
            {
                continue;
            }
#ifdef DEBUG_PRINT
            dlog.addText( Logger::COMMUNICATION,
                          __FILE__": (sayPlayers) candidate teammate(1) %d",
                          (*t)->unum() );
#endif
            candidates.push_back( *t );
        }
    }

    // Collect opponent candidates: visible, number confirmed, and (when not opp attack) not broadcast recently,
    // 中文：收集对手候选：可见、号码已确认、且（非对方进攻时）近期未广播过，
    // During opponent attack, only collect opponents in opponent half / ahead of defense line
    // 中文：对方进攻时只收“位于对方半场/防守线前”的对手
    const PlayerPtrCont::const_iterator o_end = wm.opponentsFromSelf().end();
    for ( PlayerPtrCont::const_iterator o = wm.opponentsFromSelf().begin();
          o != o_end;
          ++o )
    {
#ifdef DEBUG_PRINT
        dlog.addText( Logger::COMMUNICATION,
                      __FILE__": (sayPlayers) __ check opponent %d(%.1f %.1f)",
                      (*o)->unum(),
                      (*o)->pos().x, (*o)->pos().y );
#endif
        if ( (*o)->seenPosCount() > 0 ) continue;
        //if ( (*o)->seenVelCount() > 0 ) continue;
        if ( (*o)->unumCount() > 0 ) continue;
        if ( (*o)->unum() == Unum_Unknown ) continue;

        if ( ! opponent_attack )
        {
            if ( M_opponent_send_time[(*o)->unum()].cycle() >= wm.time().cycle() - 1 )
            {
                dlog.addText( Logger::COMMUNICATION,
                              __FILE__": (sayPlayers) __ check opponent %d. recently sent",
                              (*o)->unum() );
                continue;
            }
        }
        else
        {
            if ( (*o)->pos().x > 0.0
                 && (*o)->pos().x > wm.ourDefenseLineX() + 15.0 )
            {
#ifdef DEBUG_PRINT
                dlog.addText( Logger::COMMUNICATION,
                              __FILE__": (sayPlayers) __ check opponent %d. x>0 && x>defense_line+15",
                              (*o)->unum() );
#endif
                continue;
            }
        }
#ifdef DEBUG_PRINT
        dlog.addText( Logger::COMMUNICATION,
                      __FILE__": (sayPlayers) candidate opponent %d",
                      (*o)->unum() );
#endif
        candidates.push_back( *o );
    }

    if (
    // Also considered during opponent attack (currently commented out, always false)
    // 中文：对手进攻时也曾考虑（当前该条件被注释掉，恒为假）
        ! candidates.empty()
        && candidates.size() < 3 )
    {
        // Add 'self' to candidates (retry when fewer than 3 candidates)
        // 中文：把“自己”补入候选（候选不足 3 个时，再次尝试）
        if ( ! include_self
             && M_teammate_send_time[wm.self().unum()] != wm.time()
             && wm.time().cycle() % 11 == ( wm.self().unum() - 1 ) )
        {
            dlog.addText( Logger::COMMUNICATION,
                          __FILE__": (sayPlayers) candidate self(2)" );
            candidates.push_back( &(wm.self()) );
        }

        // Collect teammate candidates: visible, number confirmed, and not broadcast recently
        // 中文：收集队友候选：可见、号码已确认、且近期未广播过的队友
        const PlayerPtrCont::const_iterator t_end = wm.teammatesFromSelf().end();
        for ( PlayerPtrCont::const_iterator t = wm.teammatesFromSelf().begin();
              t != t_end;
              ++t )
        {
            dlog.addText( Logger::COMMUNICATION,
                          __FILE__": (sayPlayers) __ check(2) teammate %d(%.1f %.1f)",
                          (*t)->unum(),
                          (*t)->pos().x, (*t)->pos().y );

            if ( (*t)->seenPosCount() > 0 ) continue;
            //if ( (*t)->seenVelCount() > 0 ) continue;
            if ( (*t)->unumCount() > 0 ) continue;
            if ( (*t)->unum() == Unum_Unknown ) continue;

            if ( M_teammate_send_time[(*t)->unum()].cycle() >= wm.time().cycle() - 1 )
            {
                continue;
            }

            dlog.addText( Logger::COMMUNICATION,
                          __FILE__": (sayPlayers) candidate teammate(2) %d",
                          (*t)->unum() );
            candidates.push_back( *t );
        }
    }


    if ( candidates.empty() )
    {
        dlog.addText( Logger::COMMUNICATION,
                      __FILE__": (sayPlayers) no candidate" );
        return false;
    }


    if ( opponent_attack )
    {
        dlog.addText( Logger::COMMUNICATION,
                      __FILE__": (sayPlayers) opponent attack. sorted by X." );
        std::sort( candidates.begin(), candidates.end(), AbstractPlayerXCmp() );
    }
    else
    {
        dlog.addText( Logger::COMMUNICATION,
                      __FILE__": (sayPlayers) NO opponent attack. sorted by distance from self." );
        std::sort( candidates.begin(), candidates.end(), AbstractPlayerSelfDistCmp() );
    }

    AbstractPlayerCont::const_iterator first = candidates.begin();
    int first_unum = ( (*first)->side() == wm.ourSide()
                       ? (*first)->unum()
                       : (*first)->unum() + 11 );

    if ( candidates.size() >= 3
         && len + ThreePlayerMessage::slength() <= ServerParam::i().playerSayMsgSize() )
    {
        AbstractPlayerCont::const_iterator second = first; ++second;
        int second_unum = ( (*second)->side() == wm.ourSide()
                            ? (*second)->unum()
                            : (*second)->unum() + 11 );
        AbstractPlayerCont::const_iterator third = second; ++third;
        int third_unum = ( (*third)->side() == wm.ourSide()
                           ? (*third)->unum()
                           : (*third)->unum() + 11 );

        agent->addSayMessage( new ThreePlayerMessage( first_unum,
                                                      (*first)->pos() + (*first)->vel(),
                                                      second_unum,
                                                      (*second)->pos() + (*second)->vel(),
                                                      third_unum,
                                                      (*third)->pos() + (*third)->vel() ) );
        updatePlayerSendTime( wm, (*first)->side(), (*first)->unum() );
        updatePlayerSendTime( wm, (*second)->side(), (*second)->unum() );
        updatePlayerSendTime( wm, (*third)->side(), (*third)->unum() );

        dlog.addText( Logger::COMMUNICATION,
                      __FILE__": say three players %c%d %c%d %c%d",
                      (*first)->side() == wm.ourSide() ? 'T' : 'O', (*first)->unum(),
                      (*second)->side() == wm.ourSide() ? 'T' : 'O', (*second)->unum(),
                      (*third)->side() == wm.ourSide() ? 'T' : 'O', (*third)->unum() );
    }
    else if ( candidates.size() >= 2
              && len + TwoPlayerMessage::slength() <= ServerParam::i().playerSayMsgSize() )
    {
        AbstractPlayerCont::const_iterator second = first; ++second;
        int second_unum = ( (*second)->side() == wm.ourSide()
                            ? (*second)->unum()
                            : (*second)->unum() + 11 );
        agent->addSayMessage( new TwoPlayerMessage( first_unum,
                                                    (*first)->pos() + (*first)->vel(),
                                                    second_unum,
                                                    (*second)->pos() + (*second)->vel() ) );
        updatePlayerSendTime( wm, (*first)->side(), (*first)->unum() );
        updatePlayerSendTime( wm, (*second)->side(), (*second)->unum() );

        dlog.addText( Logger::COMMUNICATION,
                      __FILE__": say two players %c%d %c%d",
                      (*first)->side() == wm.ourSide() ? 'T' : 'O', (*first)->unum(),
                      (*second)->side() == wm.ourSide() ? 'T' : 'O', (*second)->unum() );
    }
    else if ( len + OnePlayerMessage::slength() <= ServerParam::i().playerSayMsgSize() )
    {
        agent->addSayMessage( new OnePlayerMessage( first_unum,
                                                    (*first)->pos() + (*first)->vel() ) );
        updatePlayerSendTime( wm, (*first)->side(), (*first)->unum() );

        dlog.addText( Logger::COMMUNICATION,
                      __FILE__": say one players %c%d",
                      (*first)->side() == wm.ourSide() ? 'T' : 'O', (*first)->unum() );
    }

    s_last_time = wm.time();
    return true;
}

/*-------------------------------------------------------------------*/
/*!

 */
/*!
  \brief 广播对手信息：优先发三名（sayThreeOpponents）、其次两名（sayTwoOpponents），
        最后退化为发送一名最快逼近球的对手（OpponentMessage）。
  逻辑：若前三/两名均不满足（可见且近期未广播），则要求对方截球步数不远超自己与
        队友，并选取“号码已确认、可见、离自己 10~30”的最快对手发送。
  作用：把最具威胁的对手位置告知队友，弥补各自视野盲区。
  数据来源：本地 wm（interceptTable、opponentsFromSelf、fastestOpponent），
        并维护本地 M_opponent_send_time 避免重复广播（去中心化）。
 */
bool
SampleCommunication::sayOpponents( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();

    if ( sayThreeOpponents( agent ) )
    {
        return true;
    }

    if ( sayTwoOpponents( agent ) )
    {
        return true;
    }

    const int current_len = agent->effector().getSayMessageLength();
    const int available_len = ServerParam::i().playerSayMsgSize() - current_len;
    if ( available_len < OpponentMessage::slength() )
    {
        return false;
    }

    int self_min = wm.interceptTable()->selfReachCycle();
    int mate_min = wm.interceptTable()->teammateReachCycle();
    int opp_min = wm.interceptTable()->opponentReachCycle();

    if ( opp_min > self_min + 10
         && opp_min > mate_min + 10 )
    {
        return false;
    }

    const PlayerObject * fastest_opponent = wm.interceptTable()->fastestOpponent();
    if ( fastest_opponent
         && fastest_opponent->unum() != Unum_Unknown
         && fastest_opponent->unumCount() == 0
         && fastest_opponent->seenPosCount() == 0
         && fastest_opponent->bodyCount() == 0
         && 10.0 < fastest_opponent->distFromSelf()
         && fastest_opponent->distFromSelf() < 30.0 )
    {
        agent->addSayMessage( new OpponentMessage( fastest_opponent->unum(),
                                                   fastest_opponent->pos(),
                                                   fastest_opponent->body() ) );
        M_opponent_send_time[fastest_opponent->unum()] = wm.time();

        dlog.addText( Logger::COMMUNICATION,
                      __FILE__": say opponent status" );
        return true;
    }

    return false;
}

/*-------------------------------------------------------------------*/
/*!

 */
/*!
  \brief 广播两名对手的位置/速度（对手编号 +11 表示“对方”）。
  逻辑：收集“可见、号码已确认、且上一周期未广播过”的对手，若 >=2 名，则用
        TwoPlayerMessage 发送最前面的两名，并更新它们的上次广播时刻。
  数据来源：本地 wm（opponentsFromSelf）、M_opponent_send_time。
 */
bool
SampleCommunication::sayTwoOpponents( PlayerAgent * agent )
{
    const int current_len = agent->effector().getSayMessageLength();
    const int available_len = ServerParam::i().playerSayMsgSize() - current_len;
    if ( available_len < TwoPlayerMessage::slength() )
    {
        return false;
    }

    const WorldModel & wm = agent->world();

    std::vector< const PlayerObject * > candidates;

    const PlayerPtrCont::const_iterator o_end = wm.opponentsFromSelf().end();
    for ( PlayerPtrCont::const_iterator o = wm.opponentsFromSelf().begin();
          o != o_end;
          ++o )
    {
        if ( (*o)->seenPosCount() > 0 ) continue;
        if ( (*o)->unumCount() > 0 ) continue;

        if ( M_opponent_send_time[(*o)->unum()].cycle() >= wm.time().cycle() - 1 )
        {
            continue;
        }

        candidates.push_back( *o );
    }

    if ( candidates.size() < 2 )
    {
        return false;
    }

    std::vector< const PlayerObject * >::const_iterator first = candidates.begin();
    std::vector< const PlayerObject * >::const_iterator second = first; ++second;

    agent->addSayMessage( new TwoPlayerMessage( (*first)->unum() + 11,
                                                (*first)->pos() + (*first)->vel(),
                                                (*second)->unum() + 11,
                                                (*second)->pos() + (*second)->vel() ) );
    M_opponent_send_time[(*first)->unum()] = wm.time();
    M_opponent_send_time[(*second)->unum()] = wm.time();


    dlog.addText( Logger::COMMUNICATION,
                  __FILE__": say two oppoinents %d %d",
                  (*first)->unum(),
                  (*second)->unum() );
    return true;
}

/*-------------------------------------------------------------------*/
/*!

 */
/*!
  \brief 广播三名对手的位置/速度（对手编号 +11 表示“对方”）。
  逻辑：收集“可见、号码已确认、且上一周期未广播过”的对手，若 >=3 名，则用
        ThreePlayerMessage 发送最前面的三名，并更新它们的上次广播时刻。
  数据来源：本地 wm（opponentsFromSelf）、M_opponent_send_time。
 */
bool
SampleCommunication::sayThreeOpponents( PlayerAgent * agent )
{
    const int current_len = agent->effector().getSayMessageLength();
    const int available_len = ServerParam::i().playerSayMsgSize() - current_len;
    if ( available_len < ThreePlayerMessage::slength() )
    {
        return false;
    }

    const WorldModel & wm = agent->world();

    std::vector< const PlayerObject * > candidates;

    const PlayerPtrCont::const_iterator o_end = wm.opponentsFromSelf().end();
    for ( PlayerPtrCont::const_iterator o = wm.opponentsFromSelf().begin();
          o != o_end;
          ++o )
    {
        if ( (*o)->seenPosCount() > 0 ) continue;
        if ( (*o)->unumCount() > 0 ) continue;

        if ( M_opponent_send_time[(*o)->unum()].cycle() >= wm.time().cycle() - 1 )
        {
            continue;
        }

        candidates.push_back( *o );
    }

    if ( candidates.size() < 3 )
    {
        return false;
    }

    std::vector< const PlayerObject * >::const_iterator first = candidates.begin();
    std::vector< const PlayerObject * >::const_iterator second = first; ++second;
    std::vector< const PlayerObject * >::const_iterator third = second; ++third;

    agent->addSayMessage( new ThreePlayerMessage( (*first)->unum() + 11,
                                                  (*first)->pos() + (*first)->vel(),
                                                  (*second)->unum() + 11,
                                                  (*second)->pos() + (*second)->vel(),
                                                  (*third)->unum() + 11,
                                                  (*third)->pos() + (*third)->vel() ) );
    M_opponent_send_time[(*first)->unum()] = wm.time();
    M_opponent_send_time[(*second)->unum()] = wm.time();
    M_opponent_send_time[(*third)->unum()] = wm.time();

    dlog.addText( Logger::COMMUNICATION,
                  __FILE__": say three oppoinents %d %d %d",
                  (*first)->unum(),
                  (*second)->unum(),
                  (*third)->unum() );
    return true;
}

/*-------------------------------------------------------------------*/
/*!

 */
/*!
  \brief 备选喊话路径：广播自身位置/身体朝向/体力（当前未被 execute 直接调用）。
  逻辑：要求离球不太远（<35）、且本周期尚未广播过自己；若对方截球不占优，且
        （已累积其它消息 或 轮到本号码周期且自己是离球第二近者），则发送
        SelfMessage(预测自身位置, 预测身体朝向, 体力)。
  作用：让队友知道自己的精确位姿，辅助其决策。数据来源：本地 wm（self、
        interceptTable、teammatesFromBall）、只读 ServerParam。
 */
bool
SampleCommunication::saySelf( PlayerAgent * agent )
{
    const int current_len = agent->effector().getSayMessageLength();
    const int available_len = ServerParam::i().playerSayMsgSize() - current_len;
    if ( available_len < SelfMessage::slength() )
    {
        return false;
    }

    const WorldModel & wm = agent->world();

    // if ( std::fabs( wm.self().pos().x - wm.defenseLineX() ) > 40.0 )
    // {
    //     return false;
    // }

    if ( std::fabs( wm.self().distFromBall() ) > 35.0 )
    {
        return false;
    }

    if ( M_teammate_send_time[wm.self().unum()].cycle() >= wm.time().cycle() )
    {
        return false;
    }

    int self_min = wm.interceptTable()->selfReachCycle();
    int mate_min = wm.interceptTable()->teammateReachCycle();
    int opp_min = wm.interceptTable()->opponentReachCycle();

    if ( opp_min < self_min
         && opp_min < mate_min )
    {
        return false;
    }

    bool send_self = false;

    if ( current_len > 0 )
    {
        // if other message type already registered this cycle, append own info and send together
        // 中文：若本周期已经注册了其它类型消息，则把自身信息“追加”到该消息中一起发送
        send_self = true;
    }

    if ( ! send_self
         && wm.time().cycle() % 11 == ( wm.self().unum() - 1 ) )
    {
        const PlayerObject * ball_nearest_teammate = NULL;
        const PlayerObject * second_ball_nearest_teammate = NULL;

        const PlayerPtrCont::const_iterator t_end = wm.teammatesFromBall().end();
        for ( PlayerPtrCont::const_iterator t = wm.teammatesFromBall().begin();
              t != t_end;
              ++t )
        {
            if ( (*t)->isGhost() || (*t)->posCount() >= 10 ) continue;

            if ( ! ball_nearest_teammate )
            {
                ball_nearest_teammate = *t;
#ifdef DEBUG_PRINT
                dlog.addText( Logger::COMMUNICATION,
                              __FILE__": (saySelf) ball_nearest_teammate %d (%.1f %.1f)",
                              (*t)->unum(),
                              (*t)->pos().x,  (*t)->pos().y );
#endif
            }
            else if ( ! second_ball_nearest_teammate )
            {
                second_ball_nearest_teammate = *t;
#ifdef DEBUG_PRINT
                dlog.addText( Logger::COMMUNICATION,
                              __FILE__": (saySelf) second_ball_nearest_teammate %d (%.1f %.1f)",
                              (*t)->unum(),
                              (*t)->pos().x,  (*t)->pos().y );
#endif
                break;
            }
        }

        if ( ball_nearest_teammate
             && ball_nearest_teammate->distFromBall() < wm.ball().distFromSelf()
             && ( ! second_ball_nearest_teammate
                  || second_ball_nearest_teammate->distFromBall() > wm.ball().distFromSelf() )
             )
        {
            send_self = true;
        }
    }

    if ( send_self )
    {
        agent->addSayMessage( new SelfMessage( agent->effector().queuedNextMyPos(),
                                               agent->effector().queuedNextMyBody(),
                                               wm.self().stamina() ) );
        M_teammate_send_time[wm.self().unum()] = wm.time();

        dlog.addText( Logger::COMMUNICATION,
                      __FILE__": say self status" );
        return true;
    }

    return false;
}

/*-------------------------------------------------------------------*/
/*!

 */
/*!
  \brief 在已有消息之后追加广播自身体力值（StaminaMessage）。
  逻辑：仅当本周期已累积其它消息（current_len>0）且仍有足够长度时，才把体力值
        附加上去。让队友了解自己的体能状态，辅助角色分配/跑位决策。
  数据来源：本地 wm（self.stamina()），只读 ServerParam（消息长度上限）。
 */
bool
SampleCommunication::sayStamina( PlayerAgent * agent )
{
    const int current_len = agent->effector().getSayMessageLength();
    if ( current_len == 0 )
    {
        return false;
    }

    const int available_len = ServerParam::i().playerSayMsgSize() - current_len;
    if ( available_len < StaminaMessage::slength() )
    {
        return false;
    }

    agent->addSayMessage( new StaminaMessage( agent->world().self().stamina() ) );

    dlog.addText( Logger::COMMUNICATION,
                  __FILE__": say self stamina" );
    return true;
}

/*-------------------------------------------------------------------*/
/*!

 */
/*!
  \brief 在非比赛进行时段广播自身恢复值（RecoveryMessage）。
  逻辑：检查可用消息长度后，把 self.recovery()（体力恢复速率）广播出去，用于
        赛前/死球阶段让队友同步体能恢复情况。
  数据来源：本地 wm（self.recovery()）、只读 ServerParam。
 */
bool
SampleCommunication::sayRecovery( PlayerAgent * agent )
{
    const int current_len = agent->effector().getSayMessageLength();
    const int available_len = ServerParam::i().playerSayMsgSize() - current_len;
    if ( available_len < RecoveryMessage::slength() )
    {
        return false;
    }

    agent->addSayMessage( new RecoveryMessage( agent->world().self().recovery() ) );

    dlog.addText( Logger::COMMUNICATION,
                  __FILE__": say self recovery" );
    return true;
}

/*-------------------------------------------------------------------*/
/*!

 */
/*!
  \brief 决定把视觉注意力（attentionto）聚焦到哪位队友，或关闭注意力。
  目的：通过把注意力集中在“关键队友”身上以获得其更密的感知，节省无谓的全场视觉开销。
  主要分支：
    - 若自己压上到对方半场附近（超过越位线-15）且能很快截到球：优先聚焦当前轮值
      喊话者；否则在“更靠前的队友”中选最值得聚焦者，必要时关闭注意力（可能球在别处）；
    - 否则：若某队友最快截到球且满足若干步数/距离条件，聚焦该队友（控球者）；
      或聚焦离球最近的队友（多种阈值组合）；最后回退到聚焦轮值喊话者，都没有则关闭。
  数据来源：全部来自本地 wm（self、interceptTable、teammatesFromSelf、
        getTeammateNearestToBall、offsideLineX 等），去中心化决策。
 */
void
SampleCommunication::attentiontoSomeone( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();

    // self pushes up near opponent half (within 15 of offside line) & can intercept within 3 steps:
    // 中文：自己压上到对方半场附近（越过位线 15 以内）且能在 3 步内截到球：
    // Focus attention on key teammates now for denser perception.
    // 中文：此时值得把注意力聚焦到关键队友，以获取更密集的感知。
    if ( wm.self().pos().x > wm.offsideLineX() - 15.0
         && wm.interceptTable()->selfReachCycle() <= 3 )
    {
        if ( currentSenderUnum() != wm.self().unum()
             && currentSenderUnum() != Unum_Unknown )
        {
            agent->doAttentionto( wm.ourSide(), currentSenderUnum() );
            agent->debugClient().addMessage( "AttCurSender%d", currentSenderUnum() );
        }
        else
        {
            std::vector< const PlayerObject * > candidates;
            const PlayerPtrCont::const_iterator end = wm.teammatesFromSelf().end();
            for ( PlayerPtrCont::const_iterator p = wm.teammatesFromSelf().begin();
                  p != end;
                  ++p )
            {
                if ( (*p)->goalie() ) continue;
                if ( (*p)->unum() == Unum_Unknown ) continue;
                if ( (*p)->pos().x > wm.offsideLineX() + 1.0 ) continue;

                if ( (*p)->distFromSelf() > 20.0 ) break;

                candidates.push_back( *p );
            }

            const Vector2D self_next = agent->effector().queuedNextSelfPos();

            const PlayerObject * target_teammate = NULL;
            double max_x = -10000000.0;
            for ( std::vector< const PlayerObject * >::const_iterator p = candidates.begin();
                  p != candidates.end();
                  ++p )
            {
                Vector2D diff = (*p)->pos() + (*p)->vel() - self_next;

                double x = diff.x * ( 1.0 - diff.absY() / 40.0 ) ;

                if ( x > max_x )
                {
                    max_x = x;
                    target_teammate = *p;
                }
            }

            if ( target_teammate )
            {
                dlog.addText( Logger::COMMUNICATION,
                              __FILE__": attentionto most front teammate",
                              wm.offsideLineX() );
                agent->debugClient().addMessage( "AttFrontMate%d", target_teammate->unum() );
                agent->doAttentionto( wm.ourSide(), target_teammate->unum() );
                return;
            }

            // Ball may be elsewhere (no clear focus target); relax attention to restore full-field perception
            // 中文：可能球在别处（当前无明确聚焦目标），关闭注意力以恢复全场感知
            if ( wm.self().attentiontoUnum() > 0 )
            {
                dlog.addText( Logger::COMMUNICATION,
                              __FILE__": attentionto off. maybe ball owner",
                              wm.offsideLineX() );
                agent->debugClient().addMessage( "AttOffBOwner" );
                agent->doAttentiontoOff();
            }
        }

        return;
    }

    // Otherwise (self not pushed into the opponent half): try focusing attention on the teammate who can intercept the ball fastest.
    // 中文：否则（自己未压上到对方半场）：尝试把注意力聚焦到“最快能截到球的队友”。
    const PlayerObject * fastest_teammate = wm.interceptTable()->fastestTeammate();
    const int self_min = wm.interceptTable()->selfReachCycle();
    const int mate_min = wm.interceptTable()->teammateReachCycle();
    const int opp_min = wm.interceptTable()->opponentReachCycle();

    if ( fastest_teammate
         && fastest_teammate->unum() != Unum_Unknown
         && mate_min <= 1
         && mate_min < self_min
         && mate_min <= opp_min + 1
         && mate_min <= 5 + std::min( 4, fastest_teammate->posCount() )
         && wm.ball().inertiaPoint( mate_min ).dist2( agent->effector().queuedNextSelfPos() )
         < std::pow( 35.0, 2 ) )
    {
        // Focus attention on 'teammate intercepting ball fastest' (most likely current ball holder)
        // 中文：把注意力聚焦到“最快截到球的队友”（即当前最可能是控球者）
        agent->debugClient().addMessage( "AttBallOwner%d", fastest_teammate->unum() );
        agent->doAttentionto( wm.ourSide(), fastest_teammate->unum() );
        return;
    }

    // Get the closest teammate to ball (within 5 steps) as a secondary focus candidate.
    // 中文：取离球最近的队友（5 步内），作为注意力聚焦的次级候选。
    const PlayerObject * nearest_teammate = wm.getTeammateNearestToBall( 5 );

    if ( nearest_teammate
         && nearest_teammate->unum() != Unum_Unknown
         && opp_min <= 3
         && opp_min <= mate_min
         && opp_min <= self_min
         && nearest_teammate->distFromSelf() < 45.0
         && nearest_teammate->distFromBall() < 20.0 )
    {
        agent->debugClient().addMessage( "AttBallNearest(1)%d", nearest_teammate->unum() );
        agent->doAttentionto( wm.ourSide(), nearest_teammate->unum() );
        return;
    }

    if ( nearest_teammate
         && nearest_teammate->unum() != Unum_Unknown
         && wm.ball().posCount() >= 3
         && nearest_teammate->distFromBall() < 20.0 )
    {
        agent->debugClient().addMessage( "AttBallNearest(2)%d", nearest_teammate->unum() );
        agent->doAttentionto( wm.ourSide(), nearest_teammate->unum() );
        return;
    }

    if ( nearest_teammate
         && nearest_teammate->unum() != Unum_Unknown
         && nearest_teammate->distFromSelf() < 45.0
         && nearest_teammate->distFromBall() < 3.5 )
    {
        agent->debugClient().addMessage( "AttBallNearest(3)%d", nearest_teammate->unum() );
        agent->doAttentionto( wm.ourSide(), nearest_teammate->unum() );
        return;
    }


    // if ( ( ! wm.self().goalie()
    //        || wm.self().pos().x > ServerParam::i().ourPenaltyAreaLineX() - 1.0 )
    //      && currentSenderUnum() != wm.self().unum()
    //      && currentSenderUnum() != Unum_Unknown )
    // {
    //     agent->doAttentionto( wm.ourSide(), currentSenderUnum() );
    //     agent->debugClient().addMessage( "AttCurrentSender%d", currentSenderUnum() );
    //     return;
    // }

    // Fallback: if none focused above, focus attention on current rotating speaker (broadcasting key info)
    // 中文：兜底：若以上都未聚焦，则把注意力聚焦到当前轮值喊话者（其正广播关键信息）；
    // if self is shouter or no clear target, drop focus to restore full-field perception.
    // 中文：若自己就是喊话者或无明确目标，则关闭注意力以恢复全场感知。
    if ( currentSenderUnum() != wm.self().unum()
         && currentSenderUnum() != Unum_Unknown )
    {
        agent->doAttentionto( wm.ourSide(), currentSenderUnum() );
        agent->debugClient().addMessage( "AttCurSender%d", currentSenderUnum() );
    }
    else
    {
        agent->debugClient().addMessage( "AttOff" );
        agent->doAttentiontoOff();
    }
}
