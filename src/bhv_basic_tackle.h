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
 * 文件：bhv_basic_tackle.h
 * 作用：基础抢断行为，封装“是否应当抢断”以及“朝哪个方向抢断（含 v14+
 *       的犯规抢断）”的判断，供防守角色调用。
 * 所属子系统：行为层（behavior）的基础防守动作。
 * 关键类/数据结构：Bhv_BasicTackle（继承自 rcsc::SoccerBehavior）。
 *   成员：M_min_probability——触发抢断所需的最小成功概率阈值；
 *         M_body_thr——身体朝向与球方向夹角阈值（用于旧版正反身抢断）。
 *   公开接口：execute( agent )。
 *   私有方法：executeOld()（v11 及更早版本）、executeV12()（v12–v13）、
 *            executeV14()（v14+，支持 use_foul 犯规抢断）。
 * 关键设计点：① 根据服务器协议版本分派到不同的抢断算法；② 仅在“存在
 *            可踢球对手 / 球将飞入我方球门 / 对手抢断比我与队友都明显占
 *            优 / 接近对方球门且正对球门”等必要情形下才执行抢断，否则
 *            放弃以避免无谓失位；③ 抢断方向搜索基于本地 wm 的抢断概率、
 *            拦截周期与球速约束。
 */
// English: File: bhv_basic_tackle.h. Purpose: the basic tackling behavior, encapsulating the judgment of 'whether a tackle should be performed' and 'in which direction to tackle (including the v14+ foul tackle)', to be called by defensive roles. Subsystem: the basic defensive action of the behavior layer (behavior). Key class/data structure: Bhv_BasicTackle (inherits rcsc::SoccerBehavior). Members: M_min_probability -- the minimum success-probability threshold required to trigger a tackle; M_body_thr -- the angle threshold between body orientation and ball direction (used for old-style front/back tackles). Public interface: execute( agent ). Private methods: executeOld() (v11 and earlier), executeV12() (v12-v13), executeV14() (v14+, supports the use_foul foul tackle). Key design points: (1) dispatches to different tackling algorithms according to the server protocol version; (2) only performs a tackle in necessary situations such as 'an opponent that can kick the ball exists / the ball will fly into our goal / the opponent's tackle is clearly better than ours and our teammates' / close to the opponent's goal and facing it directly', otherwise gives up to avoid a pointless loss of position; (3) the tackle-direction search is based on the local wm's tackle probability, interception cycles, and ball-speed constraints.
/////////////////////////////////////////////////////////////////////

#ifndef BHV_BASIC_TACKLE_H
#define BHV_BASIC_TACKLE_H

#include <rcsc/player/soccer_action.h>

class Bhv_BasicTackle
    : public rcsc::SoccerBehavior {
private:
    const double M_min_probability;
    const double M_body_thr;
public:
    Bhv_BasicTackle( const double & min_prob,
                     const double & body_thr )
        : M_min_probability( min_prob )
        , M_body_thr( body_thr )
      { }

    bool execute( rcsc::PlayerAgent * agent );

private:

    bool executeOld( rcsc::PlayerAgent * agent );
    bool executeV12( rcsc::PlayerAgent * agent );
    bool executeV14( rcsc::PlayerAgent * agent,
                     const bool use_foul );
};

#endif
