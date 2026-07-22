// -*-c++-*-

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

/*
 * 文件：bhv_basic_offensive_kick.h
 * 作用：进攻方（我方持球）的基础进攻踢球行为，决定持球时是传球、
 *       带球突破还是清球，是进攻出球的核心行为之一。
 * 所属子系统：行为层（behavior 层，位于 strategy/formation → role →
 *             bhv_* 决策链的具体动作执行层）。
 * 关键类：Bhv_BasicOffensiveKick（继承自 rcsc::SoccerBehavior），
 *         唯一公开接口为 execute( rcsc::PlayerAgent * agent )。
 * 关键设计点：① 严格基于本地 WorldModel（wm）获取信息，不依赖任何
 *            全知全局单例；② 优先使用 ActionChainHolder 中整合了后续
 *            动作（如传→射）评估得到的最佳传球点，其次回退到
 *            Body_Pass::get_best_pass() 单步评估；③ 按对手距离依次尝试
 *            传球、朝身体方向带球、快速/慢速带球突破，后卫被逼抢且在本
 *            方半场时果断清球；④ 通过 sendPassMessage 通知队友来球意图，
 *            体现去中心化通信（而非全局共享状态）。
 */
// English: File: bhv_basic_offensive_kick.h. Purpose: the basic offensive kicking behavior for the attacking side (when our team possesses the ball), deciding whether to pass, dribble past, or clear the ball when in possession; it is one of the core behaviors for offensive ball distribution. Subsystem: the behavior layer (behavior), located in the concrete action execution layer of the strategy/formation -> role -> bhv_* decision chain. Key class: Bhv_BasicOffensiveKick (inherits rcsc::SoccerBehavior), whose only public interface is execute( rcsc::PlayerAgent * agent ). Key design points: (1) strictly relies on the local WorldModel (wm) for information, without depending on any omniscient global singleton; (2) preferentially uses the best pass point obtained by ActionChainHolder which integrates evaluation of subsequent actions (e.g. pass -> shoot), falling back to Body_Pass::get_best_pass() for single-step evaluation; (3) tries passing, dribbling toward the body direction, and fast/slow dribble breakthroughs in order of opponent distance, and decisively clears the ball when a defender is pressured and in our own half; (4) notifies teammates of the incoming-ball intent via sendPassMessage, reflecting decentralized communication (rather than a globally shared state).
/////////////////////////////////////////////////////////////////////

#ifndef TOKYOTEC_BHV_BASIC_OFFENSIVE_KICK_H
#define TOKYOTEC_BHV_BASIC_OFFENSIVE_KICK_H

#include <rcsc/player/soccer_action.h>


class Bhv_BasicOffensiveKick
    : public rcsc::SoccerBehavior {
private:

public:

    bool execute( rcsc::PlayerAgent * agent );
};

#endif
