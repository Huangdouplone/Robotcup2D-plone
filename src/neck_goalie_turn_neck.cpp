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
 * 文件：neck_goalie_turn_neck.cpp
 * 作用：实现守门员（Goalie）专用的“转头/视线”行为。
 * 所属子系统：neck_*（视线/转头行为），位于守门员角色的决策协调层。
 * 关键类/函数：Neck_GoalieTurnNeck（继承 rcsc::NeckAction），仅实现 execute()。
 * 关键设计点：去中心化，所有信息来自本地 WorldModel（agent->world()）。
 *   根据球的位置与可见性决定视线：球在对方半场 → 看向中圈原点（场中）；
 *   球未见且远离中线 → 扫描全场；其余情况 → 看向球。
 */

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "neck_goalie_turn_neck.h"

#include <rcsc/action/basic_actions.h>
#include <rcsc/action/neck_scan_field.h>

#include <rcsc/player/player_agent.h>

#include <rcsc/common/logger.h>
#include <rcsc/common/server_param.h>

using namespace rcsc;

/*-------------------------------------------------------------------*/
/*!
  \brief 守门员每周期的视线决策。
  \param agent 指向球员 Agent 自身的指针。
  \return 恒返回 true（总是执行了某种视线动作）。
 */
bool
Neck_GoalieTurnNeck::execute( PlayerAgent * agent )
{
    dlog.addText( Logger::TEAM,
                  __FILE__": Neck_GoalieTurnNeck" );

    // if ball in opponent half (x>0), view field center origin, covering front & midfield
    // 中文：若球在对方半场（x>0），看向场地中心原点，兼顾前方与中场态势
    if ( agent->world().ball().pos().x > 0.0 )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": ball is their side" );
        return Neck_TurnToPoint( Vector2D(0.0, 0.0)
                                 ).execute( agent );
    }

    // if ball just seen (posCount==0) & far from midline (|y|>15), scan whole field for info
    // 中文：若球刚被看到（posCount==0）且远离中线（|y|>15），扫描全场以获取信息
    if ( agent->world().ball().posCount() == 0
         && agent->world().ball().pos().absY() > ServerParam::i().pitchHalfWidth() * 0.44 ) // ≈15m，去裸数字
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": field scan" );
        return Neck_ScanField().execute( agent );
    }

    // Otherwise: look straight at the ball
    // 中文：其余情况：直接看向球
    dlog.addText( Logger::TEAM,
                  __FILE__": neck to ball" );
    return Neck_TurnToBall().execute( agent );
}
