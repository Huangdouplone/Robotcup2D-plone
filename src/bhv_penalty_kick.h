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
 * 文件：bhv_penalty_kick.h
 * 作用：点球行为，包含我方主罚点球与防守对方点球两套状态机。
 * 所属子系统：行为层（chain_action / bhv_* 的具体行为层，特殊死球场景）。
 * 关键类/函数：Bhv_PenaltyKick（继承自 rcsc::SoccerBehavior）。
 *   主罚方（kicker）：doKickerWait/Setup/Ready/Kicker 状态流程；
 *     doOneKickShoot() 单脚一次性射门；doShoot() 多次触球射门；
 *     getShootTarget() 求射门目标点与首速；doDribble() 盘带。
 *   防守方（goalie）：doGoalieWait/Setup/Goalie 状态流程；
 *     doGoalieBasicMove() 基础移动；getGoalieMovePos() 求门将站位；
 *     isGoalieBallChaseSituation() / doGoalieSlideChase() 滑铲追球。
 * 关键设计点：主罚与防守完全分离，各自依据本地 wm 决策；区分“一次触球”
 *            与“多次触球”点球两种规则。
 */

/////////////////////////////////////////////////////////////////////

#ifndef TOKYOTECH_BHV_PENALTY_KICK_H
#define TOKYOTECH_BHV_PENALTY_KICK_H

#include <rcsc/player/soccer_action.h>
#include <rcsc/geom/vector_2d.h>

class Bhv_PenaltyKick
    : public rcsc::SoccerBehavior {
private:

public:

    bool execute( rcsc::PlayerAgent * agent );

private:

    bool doKickerWait( rcsc::PlayerAgent * agent );
    bool doKickerSetup( rcsc::PlayerAgent * agent );
    bool doKickerReady( rcsc::PlayerAgent * agent );
    bool doKicker( rcsc::PlayerAgent * agent );

    // Used only for one-touch penalty
    // 中文：仅用于“一次触球”点球
    bool doOneKickShoot( rcsc::PlayerAgent * agent );
    // Used only for multi-touch penalty
    // 中文：仅用于“多次触球”点球
    bool doShoot( rcsc::PlayerAgent * agent );
    bool getShootTarget( const rcsc::PlayerAgent * agent,
                         rcsc::Vector2D * point,
                         double * first_speed );
    bool doDribble( rcsc::PlayerAgent * agent );


    bool doGoalieWait( rcsc::PlayerAgent * agent );
    bool doGoalieSetup( rcsc::PlayerAgent * agent );
    bool doGoalie( rcsc::PlayerAgent * agent );

    bool doGoalieBasicMove( rcsc::PlayerAgent * agent );
    rcsc::Vector2D getGoalieMovePos( const rcsc::Vector2D & ball_pos,
                                     const rcsc::Vector2D & my_pos );
    bool isGoalieBallChaseSituation();
    bool doGoalieSlideChase( rcsc::PlayerAgent * agent );
};

#endif
