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
// 中文文件头说明：
//   本文件是 Plone 球队“队员间通信”子系统的头文件，声明 SampleCommunication 类。
//   【作用】SampleCommunication 作为通信规划器（继承自 Communication），决定本地球员
//           每个决策周期应当通过 say（喊话）向队友广播哪些场上信息（球、球员、门将、
//           体力、越位线、防守线等），以及把视觉注意力（attentionto）聚焦到哪位队友，
//           从而在有限的通信带宽下最大化全队信息同步、节省视觉开销。
//   【所属子系统】通信（communication）/ 感知-通信层；由 PlayerAgent 每周期调用，
//           处于 Strategy/Formation → TacticalRole → bhv_* → Body_* 决策分层之外的
//           “通信规划”环节。
//   【关键类/函数/数据结构】
//     - SampleCommunication：通信规划器主类。
//     - 关键状态：M_current_sender_unum（本轮被允许喊话的球员号码）、
//       M_next_sender_unum（下轮喊话者号码）、M_ball_send_time（上次广播球位的时刻）、
//       M_teammate_send_time[12] / M_opponent_send_time[12]（各球员上次被广播的时刻）。
//     - 主要接口：execute()（每周期入口）、currentSenderUnum()/nextSenderUnum()（只读）。
//   【关键设计点】
//     1) 去中心化：所有决策只依赖本地球员的本地 WorldModel（wm），不使用任何“全知”
//        全局单例（如 Ball::i()、WorldModel::i()）；仅允许只读单例 ServerParam、
//        Strategy、PlayerParam、PlayerTypeSet、ActionChainHolder。
//     2) 轮值喊话：updateCurrentSender() 按周期对球员编号取模，选出当前唯一允许 say
//        的球员，避免多人同时喊话造成冲突与带宽浪费。
//     3) 本地观测驱动：所有喊话内容（球、球员位姿）均基于本地球员 wm 中的 see/hear
//        信息生成与解读，不存在中心服务器。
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

// SampleCommunication：通信规划器主类。
//   继承自 Communication，由 PlayerAgent 每周期调用 execute()，根据本地 wm 决定
//   本周期喊话内容与注意力聚焦对象。所有信息均来自本地球员观测，去中心化决策。
class SampleCommunication
    : public Communication {
private:

    int M_current_sender_unum;            // 当前轮值喊话者号码；Unum_Unknown 表示本轮无人喊话
    int M_next_sender_unum;               // 下一轮轮值喊话者号码（用于提前把注意力聚焦到该队友）
    rcsc::GameTime M_ball_send_time;      // 本地球员上一次成功广播球位置/速度的时刻
    rcsc::GameTime M_teammate_send_time[12]; // 各队友（1..11）上一次被本地球员广播位置的时刻
    rcsc::GameTime M_opponent_send_time[12]; // 各对手（1..11）上一次被本地球员广播位置的时刻

public:

    SampleCommunication();
    ~SampleCommunication();

    virtual
    bool execute( rcsc::PlayerAgent * agent );

    int currentSenderUnum() const { return M_current_sender_unum; } // 返回本轮轮值喊话者号码

    int nextSenderUnum() const { return M_next_sender_unum; } // 返回下轮轮值喊话者号码

private:
    // 私有方法组：负责“选谁喊话”与各类“该说什么”的判断，以及具体消息构造。
    // 全部判断基于本地 wm，绝不依赖全知全局状态。
    void updateCurrentSender( const rcsc::PlayerAgent * agent );

    // 记录某球员（队友/对手）被本地球员成功广播位置/状态的时刻，避免短时间内重复广播。
    void updatePlayerSendTime( const rcsc::WorldModel & wm,
                               const rcsc::SideID side,
                               const int unum );

    bool shouldSayBall( const rcsc::PlayerAgent * agent ); // 判断本地球员是否应广播球位置/速度
    bool shouldSayOpponentGoalie( const rcsc::PlayerAgent * agent ); // 判断是否应广播对方门将（球逼近其球门时）
    bool goalieSaySituation( const rcsc::PlayerAgent * agent ); // 门将专用：可见球员足够多时广播整体态势（当前未启用）

    bool sayBallAndPlayers( rcsc::PlayerAgent * agent ); // 主喊话逻辑：按优先级把球/球员打包进有限带宽并 say
    bool sayBall( rcsc::PlayerAgent * agent ); // 广播球（+对手门将/对手）信息（备选路径，当前未被 execute 直接调用）
    bool sayPlayers( rcsc::PlayerAgent * agent ); // 广播若干队友/对手的位置信息（备选路径，当前未被 execute 直接调用）
    bool sayGoalie( rcsc::PlayerAgent * agent ); // 广播对方门将位置/身体朝向（备选路径，当前未被 execute 直接调用）

    bool sayIntercept( rcsc::PlayerAgent * agent ); // 广播“自己能在几步内截到球”（备选路径，当前未被 execute 直接调用）
    bool sayOffsideLine( rcsc::PlayerAgent * agent ); // 广播越位线 X 坐标（备选路径，当前未被 execute 直接调用）
    bool sayDefenseLine( rcsc::PlayerAgent * agent ); // 门将广播本方防守线 X 坐标（备选路径，当前未被 execute 直接调用）

    bool sayOpponents( rcsc::PlayerAgent * agent ); // 广播 1~3 名对手信息（优先三名、其次两名）
    bool sayTwoOpponents( rcsc::PlayerAgent * agent ); // 广播两名对手的位置/速度（含编号+11 表示对手）
    bool sayThreeOpponents( rcsc::PlayerAgent * agent ); // 广播三名对手的位置/速度（含编号+11 表示对手）

    bool saySelf( rcsc::PlayerAgent * agent ); // 广播自身位置/身体朝向/体力（备选路径，当前未被 execute 直接调用）

    bool sayStamina( rcsc::PlayerAgent * agent ); // 在已有消息后追加自身体力值
    bool sayRecovery( rcsc::PlayerAgent * agent ); // 在非比赛进行时段广播自身恢复值（用于赛前/死球恢复同步）

    void attentiontoSomeone( rcsc::PlayerAgent * agent ); // 决定把视觉注意力聚焦到哪位队友（或关闭）以节省视觉开销
};

#endif
