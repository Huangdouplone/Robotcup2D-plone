// -*-c++-*-

/*!
  \file sample_communication.h
  \brief 样例通信规划器头文件（Plone 队“队员间通信”子系统的接口声明）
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
// Header file for Plone's inter-player communication subsystem; declares SampleCommunication class.
// 中文：本文件是 Plone 球队“队员间通信”子系统的头文件，声明 SampleCommunication 类。
// 【Purpose】SampleCommunication acts as a communication planner (inherits Communication) and decides for the local player
// 中文：【作用】SampleCommunication 作为通信规划器（继承自 Communication），决定本地球员
// Each decision cycle should broadcast which field info to teammates via say (ball, players, GK,
// 中文：每个决策周期应当通过 say（喊话）向队友广播哪些场上信息（球、球员、门将、
// Stamina, offside line, defense line, etc.), and which teammate to focus vision (attentionto) on,
// 中文：体力、越位线、防守线等），以及把视觉注意力（attentionto）聚焦到哪位队友，
// Maximize team-wide info sync and save vision cost under limited comm bandwidth.
// 中文：从而在有限的通信带宽下最大化全队信息同步、节省视觉开销。
// 【Subsystem】communication / perception-communication layer; called by PlayerAgent each cycle,
// 中文：【所属子系统】通信（communication）/ 感知-通信层；由 PlayerAgent 每周期调用，
// Outside the Strategy/Formation -> TacticalRole -> bhv_* -> Body_* decision hierarchy
// 中文：处于 Strategy/Formation → TacticalRole → bhv_* → Body_* 决策分层之外的
// "Communication planning" stage.
// 中文：“通信规划”环节。
// 【Key classes / functions / data structures】
// 中文：【关键类/函数/数据结构】
// - SampleCommunication: main communication planner class.
// 中文：- SampleCommunication：通信规划器主类。
// - key state: M_current_sender_unum (player number allowed to speak this round),
// 中文：- 关键状态：M_current_sender_unum（本轮被允许喊话的球员号码）、
// M_next_sender_unum (next speaker number), M_ball_send_time (last ball-position broadcast time),
// 中文：M_next_sender_unum（下轮喊话者号码）、M_ball_send_time（上次广播球位的时刻）、
// M_teammate_send_time[12] / M_opponent_send_time[12] (last broadcast time of each player).
// 中文：M_teammate_send_time[12] / M_opponent_send_time[12]（各球员上次被广播的时刻）。
// - main interface: execute() (per-cycle entry), currentSenderUnum()/nextSenderUnum() (read-only).
// 中文：- 主要接口：execute()（每周期入口）、currentSenderUnum()/nextSenderUnum()（只读）。
// 【Key design points】
// 中文：【关键设计点】
// 1) decentralization: all decisions rely only on local player's WorldModel (wm); no 'omniscience'
// 中文：1) 去中心化：所有决策只依赖本地球员的本地 WorldModel（wm），不使用任何“全知”
// Global singletons (e.g. Ball::i(), WorldModel::i()); only read-only singletons ServerParam,
// 中文：全局单例（如 Ball::i()、WorldModel::i()）；仅允许只读单例 ServerParam、
//        Strategy、PlayerParam、PlayerTypeSet、ActionChainHolder。
// 2) rotating speaker: updateCurrentSender() mods player id by cycle to pick the sole allowed broadcaster
// 中文：2) 轮值喊话：updateCurrentSender() 按周期对球员编号取模，选出当前唯一允许 say
// The player, to avoid multiple players speaking at once (conflict and bandwidth waste).
// 中文：的球员，避免多人同时喊话造成冲突与带宽浪费。
// 3) local-observation driven: all broadcast content (ball, player pose) based on local player wm see/hear
// 中文：3) 本地观测驱动：所有喊话内容（球、球员位姿）均基于本地球员 wm 中的 see/hear
// Info generation and decoding, no central server.
// 中文：信息生成与解读，不存在中心服务器。
//
/////////////////////////////////////////////////////////////////////

#ifndef SAMPLE_COMMUNICATION_H
#define SAMPLE_COMMUNICATION_H

#include "communication.h"

#include <rcsc/game_time.h>
#include <rcsc/types.h>

namespace rcsc {
class WorldModel;
}

// SampleCommunication: main communication planner class.
// 中文：SampleCommunication：通信规划器主类。
// inherits Communication; PlayerAgent calls execute() each cycle, decides from local wm
// 中文：继承自 Communication，由 PlayerAgent 每周期调用 execute()，根据本地 wm 决定
// This cycle's calls and attention focus. All info from local player observation; decentralized decision.
// 中文：本周期喊话内容与注意力聚焦对象。所有信息均来自本地球员观测，去中心化决策。
class SampleCommunication
    : public Communication {
private:

    int M_current_sender_unum;
    // Current rotating speaker unum; Unum_Unknown means no speaker this round
    // 中文：当前轮值喊话者号码；Unum_Unknown 表示本轮无人喊话
    int M_next_sender_unum;
    // Next round's rotating speaker number (to pre-focus attention on that teammate)
    // 中文：下一轮轮值喊话者号码（用于提前把注意力聚焦到该队友）
    rcsc::GameTime M_ball_send_time;
    // Last time local player successfully broadcast ball position/speed
    // 中文：本地球员上一次成功广播球位置/速度的时刻
    rcsc::GameTime M_teammate_send_time[12];
    // Last cycle each teammate (1..11) was position-broadcast by a local player
    // 中文：各队友（1..11）上一次被本地球员广播位置的时刻
    rcsc::GameTime M_opponent_send_time[12];
    // Last cycle each opponent (1..11) was position-broadcast by a local player
    // 中文：各对手（1..11）上一次被本地球员广播位置的时刻

public:

    SampleCommunication();
    ~SampleCommunication();

    virtual
    bool execute( rcsc::PlayerAgent * agent );

    int currentSenderUnum() const { return M_current_sender_unum; }
    // Return this round's rotation speaker number
    // 中文：返回本轮轮值喊话者号码

    int nextSenderUnum() const { return M_next_sender_unum; }
    // Return next round's rotation speaker number
    // 中文：返回下轮轮值喊话者号码

private:
    // private methods: pick who to shout, decide what to say, build messages
    // 中文：私有方法组：负责“选谁喊话”与各类“该说什么”的判断，以及具体消息构造。
    // All decisions based on local wm; never rely on omniscient global state.
    // 中文：全部判断基于本地 wm，绝不依赖全知全局状态。
    void updateCurrentSender( const rcsc::PlayerAgent * agent );

    // Record when a player (teammate/opponent) was successfully broadcast by local agent, to avoid duplicate broadcasts shortly after.
    // 中文：记录某球员（队友/对手）被本地球员成功广播位置/状态的时刻，避免短时间内重复广播。
    void updatePlayerSendTime( const rcsc::WorldModel & wm,
                               const rcsc::SideID side,
                               const int unum );

    bool shouldSayBall( const rcsc::PlayerAgent * agent );
    // Decide whether local player should broadcast ball position/velocity
    // 中文：判断本地球员是否应广播球位置/速度
    bool shouldSayOpponentGoalie( const rcsc::PlayerAgent * agent );
    // Decide whether to broadcast the opponent GK (when ball approaches their goal)
    // 中文：判断是否应广播对方门将（球逼近其球门时）
    bool goalieSaySituation( const rcsc::PlayerAgent * agent );
    // GK-only: broadcast overall situation when enough players visible (currently disabled)
    // 中文：门将专用：可见球员足够多时广播整体态势（当前未启用）

    bool sayBallAndPlayers( rcsc::PlayerAgent * agent );
    // Main communication logic: pack ball/players by priority into limited bandwidth and say
    // 中文：主喊话逻辑：按优先级把球/球员打包进有限带宽并 say
    bool sayBall( rcsc::PlayerAgent * agent );
    // Broadcast ball (+ opponent GK/opponent) info (alt path, not directly called by execute)
    // 中文：广播球（+对手门将/对手）信息（备选路径，当前未被 execute 直接调用）
    bool sayPlayers( rcsc::PlayerAgent * agent );
    // Broadcast several teammates'/opponents' position info (alt path, not directly called by execute)
    // 中文：广播若干队友/对手的位置信息（备选路径，当前未被 execute 直接调用）
    bool sayGoalie( rcsc::PlayerAgent * agent );
    // Broadcast opponent GK position/body facing (alt path, not directly called by execute)
    // 中文：广播对方门将位置/身体朝向（备选路径，当前未被 execute 直接调用）

    bool sayIntercept( rcsc::PlayerAgent * agent );
    // Broadcast "self can intercept ball within N steps" (alt path, not directly called by execute)
    // 中文：广播“自己能在几步内截到球”（备选路径，当前未被 execute 直接调用）
    bool sayOffsideLine( rcsc::PlayerAgent * agent );
    // Broadcast offside line X coordinate (alt path, not directly called by execute)
    // 中文：广播越位线 X 坐标（备选路径，当前未被 execute 直接调用）
    bool sayDefenseLine( rcsc::PlayerAgent * agent );
    // GK broadcasts defense-line X (alt path; not called by execute).
    // 中文：门将广播本方防守线 X 坐标（备选路径，当前未被 execute 直接调用）

    bool sayOpponents( rcsc::PlayerAgent * agent );
    // Broadcast 1-3 opponents' info (prefer 3, then 2)
    // 中文：广播 1~3 名对手信息（优先三名、其次两名）
    bool sayTwoOpponents( rcsc::PlayerAgent * agent );
    // Broadcast 2 opponents' position/velocity (unum+11 denotes opponent)
    // 中文：广播两名对手的位置/速度（含编号+11 表示对手）
    bool sayThreeOpponents( rcsc::PlayerAgent * agent );
    // Broadcast 3 opponents' position/velocity (unum+11 denotes opponent)
    // 中文：广播三名对手的位置/速度（含编号+11 表示对手）

    bool saySelf( rcsc::PlayerAgent * agent );
    // Broadcast own position/body facing/stamina (alt path, not directly called by execute)
    // 中文：广播自身位置/身体朝向/体力（备选路径，当前未被 execute 直接调用）

    bool sayStamina( rcsc::PlayerAgent * agent );
    // Append own stamina value after the existing message
    // 中文：在已有消息后追加自身体力值
    bool sayRecovery( rcsc::PlayerAgent * agent );
    // Broadcast own recovery value during non-play periods (for pre-kickoff / dead-ball recovery sync)
    // 中文：在非比赛进行时段广播自身恢复值（用于赛前/死球恢复同步）

    void attentiontoSomeone( rcsc::PlayerAgent * agent );
    // Decide which teammate to focus visual attention on (or off) to save visual cost
    // 中文：决定把视觉注意力聚焦到哪位队友（或关闭）以节省视觉开销
};

#endif
