// -*-c++-*-

/*!
  \file predict_state.cpp
  \brief predicted field state class Source File
*/

/*
 *Copyright:

 Copyright (C) Hiroki SHIMORA, Hidehisa AKIYAMA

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
 * 文件：predict_state.cpp
 * 所属子系统：chain_action（动作链决策系统）中的"预测比赛状态"
 * 作用：实现 PredictState，表示动作链决策过程中对"未来某一时刻比赛状态"的
 *       轻量预测。它基于本地 WorldModel(wm) 拷贝球、我方球员、持球者等信息，
 *       并可在施加一个动作后派生出新的预测状态，供候选动作生成与评估使用。
 * 关键类：PredictState
 * 关键设计点：
 *   - 去中心化：所有信息均来自本地 wm，不依赖任何全局单例（除允许的
 *     ServerParam/Strategy 等）。
 *   - 提供多个构造函数：从 wm 初始化、按"追加耗时"派生、按"改变持球者/
 *     球位置"派生、仅改变球位置派生。
 *   - 维护我方防线 X(M_our_defense_line_x) 与进攻线 X(M_our_offense_player_line_x)，
 *     由 updateLines() 更新，用于越位、传球可行性等判断。
 *   - getPlayerCont 根据谓词(predicate)筛选我方与对手集合，谓词所有权在该函数内释放。
 */

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "predict_state.h"

#include <rcsc/common/server_param.h>

#include <algorithm>

using namespace rcsc;

//#define STRICT_LINE_UPDATE

const int PredictState::VALID_PLAYER_THRESHOLD = 8;

/*-------------------------------------------------------------------*/
/*!
 * 构造函数（1）：基于本地 WorldModel(wm) 构造当前时刻的预测状态。
 * 参数：wm - 本地世界模型，提供球、我方/对手、位置等感知信息。
 * 说明：调用 init() 完成所有字段的初始化。
 */
PredictState::PredictState( const WorldModel & wm )
    : M_world( &wm ),
      M_spend_time( 0 ),
      M_ball_holder_unum( Unum_Unknown ),
      M_ball(),
      M_self_unum( Unum_Unknown ),
      M_our_players(),
      M_our_defense_line_x( 0.0 ),
      M_our_offense_player_line_x( 0.0 )
{
    init( wm );
}

/*-------------------------------------------------------------------*/
/*!
 * 构造函数（2）：在已有状态 rhs 基础上，仅追加耗时派生新状态（不改变场上位置）。
 * 参数：
 *   rhs                 - 源预测状态（拷贝其球、球员、防线等信息）
 *   append_spend_time   - 追加的耗时步数
 */
PredictState::PredictState( const PredictState & rhs,
                            unsigned long append_spend_time )
    : M_world( rhs.M_world ),
      M_spend_time( rhs.spendTime() + append_spend_time ),
      M_ball_holder_unum( rhs.ballHolderUnum() ),
      M_ball( rhs.M_ball ),
      M_self_unum( rhs.M_self_unum ),
      M_our_players( rhs.M_our_players ),
      M_our_defense_line_x( rhs.M_our_defense_line_x ),
      M_our_offense_player_line_x( rhs.M_our_offense_player_line_x )
{

}

/*-------------------------------------------------------------------*/
/*!
 * 构造函数（3）：在 rhs 基础上，把球（与持球者）移动到 ball_and_holder_pos、
 *       并改变持球者为 ball_holder_unum，派生出新的预测状态。
 * 参数：
 *   rhs                   - 源预测状态
 *   append_spend_time     - 追加的耗时步数
 *   ball_holder_unum      - 新的持球者号码
 *   ball_and_holder_pos   - 新的球（及持球者）位置
 * 说明：会同步更新持球者球员对象的位置，并调用 updateLines() 重算攻防线。
 */
PredictState::PredictState( const PredictState & rhs,
                            unsigned long append_spend_time,
                            int ball_holder_unum,
                            const Vector2D & ball_and_holder_pos )
    : M_world( rhs.M_world ),
      M_spend_time( rhs.M_spend_time + append_spend_time ),
      M_ball_holder_unum( ball_holder_unum ),
      M_ball( ball_and_holder_pos ),
      M_self_unum( rhs.M_self_unum ),
      M_our_players( rhs.M_our_players ),
      M_our_defense_line_x( rhs.M_our_defense_line_x ),
      M_our_offense_player_line_x( std::max( rhs.M_our_offense_player_line_x,
                                             ball_and_holder_pos.x ) )
{
    // Fix: bounds guard — callers normally pass a valid unum, but any
    // Unum_Unknown (-1) would index M_our_players[-2] (UB / memory stomp).
    // 中文：修复：下标守卫 —— 正常调用传合法 unum，但任何 Unum_Unknown(-1)
    // 都会索引 M_our_players[-2]（未定义行为/内存踩踏）。
    if ( 1 <= ball_holder_unum && ball_holder_unum <= 11 )
    {
        M_our_players[ ball_holder_unum - 1 ]
            = PredictPlayerObject::Ptr( new PredictPlayerObject( *(M_our_players[ ball_holder_unum - 1 ] ),
                                                                 ball_and_holder_pos ) );
    }

    updateLines();
}

/*-------------------------------------------------------------------*/
/*!
 * 构造函数（4）：在 rhs 基础上，仅改变球的位置为 ball_pos，其余（含持球者）
 *       不变，派生新的预测状态。
 * 参数：
 *   rhs               - 源预测状态
 *   append_spend_time - 追加的耗时步数
 *   ball_pos          - 新的球位置
 */
PredictState::PredictState( const PredictState & rhs,
                            unsigned long append_spend_time,
                            const Vector2D & ball_pos )
    : M_world( rhs.M_world ),
      M_spend_time( rhs.M_spend_time + append_spend_time ),
      M_ball_holder_unum( rhs.M_ball_holder_unum ),
      M_ball( ball_pos ),
      M_self_unum( rhs.M_self_unum ),
      M_our_players( rhs.M_our_players ),
      M_our_defense_line_x( rhs.M_our_defense_line_x ),
      M_our_offense_player_line_x( rhs.M_our_offense_player_line_x )
{
    updateLines();
}

/*-------------------------------------------------------------------*/
/*!
 * 功能：用本地 WorldModel(wm) 初始化预测状态的所有字段。
 * 参数：wm - 本地世界模型
 * 关键步骤：设置世界模型指针、耗时清零、拷贝球的位置/速度、确定自身号码、
 *           选出离球最近的队友或自己作为持球者、逐一构造我方 11 名球员的预测
 *           对象，最后调用 updateLines() 更新攻防线。
 */
void
PredictState::init( const WorldModel & wm )
{
    //
    // Initialize world model pointer
    // 中文：初始化世界模型指针
    //
    M_world = &wm;

    //
    // Initialize accumulated time
    // 中文：初始化累计耗时
    //
    M_spend_time = 0;

    //
    // Initialize ball position and velocity
    // 中文：初始化球的位置与速度
    //
    M_ball.assign( wm.ball().pos(), wm.ball().vel() );

    //
    // Initialize own uniform number
    // 中文：初始化自身号码
    //
    M_self_unum = wm.self().unum();

    //
    // Initialize ball holder: take the closest teammate with enough accuracy, else self
    // 中文：初始化持球者：取离球最近且精度足够的队友，否则为自己
    //
    const AbstractPlayerObject * h = wm.getTeammateNearestToBall( VALID_PLAYER_THRESHOLD );

    if ( h
         && wm.ball().pos().dist2( h->pos() ) < wm.ball().pos().dist2( wm.self().pos() ) )
    {
        M_ball_holder_unum = h->unum();
    }
    else
    {
        M_ball_holder_unum = wm.self().unum();
    }

    //
    // Initialize all our players (11)
    // 中文：初始化全部我方球员（11 名）
    //
    M_our_players.reserve( 11 );

    for ( int n = 1; n <= 11; ++n )
    {
        PredictPlayerObject::Ptr ptr;

        if ( n == M_self_unum )
        {
            ptr = PredictPlayerObject::Ptr( new PredictPlayerObject( wm.self() ) );
        }
        else
        {
            const AbstractPlayerObject * t = wm.ourPlayer( n );

            if ( t )
            {
                ptr = PredictPlayerObject::Ptr( new PredictPlayerObject( *t ) );

            }
            else
            {
                ptr = PredictPlayerObject::Ptr( new PredictPlayerObject() );
            }
        }

        M_our_players.push_back( ptr );

#ifndef STRICT_LINE_UPDATE
        if ( ptr->isValid()
             && M_our_offense_player_line_x < ptr->pos().x )
        {
            M_our_offense_player_line_x = ptr->pos().x;
        }
#endif
    }

    updateLines();
}

void
PredictState::updateLines()
{
    // XXX: temporary implementation, does not yet fully use M_our_players (all our players)
    // 中文：XXX: 临时实现，目前未充分参考 M_our_players（所有我方球员）
    M_our_defense_line_x = std::min( M_world->ourDefenseLineX(), M_ball.pos().x );

#ifdef STRICT_LINE_UPDATE
    M_our_offense_player_line_x = ServerParam::i().ourTeamGoalLineX();

    const PredictPlayerPtrCont::const_iterator t_end = M_all_teammates.end();
    for ( PredictPlayerPtrCont::const_iterator it = M_all_teammates.begin();
          it != t_end;
          ++it )
    {
        if ( (*it)->isValid()
             && M_our_offense_player_line_x < (*it)->pos().x )
        {
            M_our_offense_player_line_x = (*it)->pos().x;
        }
    }
#endif
}


/*-------------------------------------------------------------------*/
/*!
 * 功能：根据谓词(predicate)筛选并返回一个球员集合（同时包含我方与对手）。
 * 参数：predicate - 球员筛选谓词（如"对手或未知球员"）；本函数接管并释放其所有权
 * 返回：满足谓词的 AbstractPlayerObject 指针列表。
 * 关键步骤：遍历我方预测球员与本地 wm 中的对手(opponentsFromSelf)，
 *           把满足谓词的球员加入结果；最后 delete predicate 释放谓词对象。
 */
AbstractPlayerCont
PredictState::getPlayerCont( const PlayerPredicate * predicate ) const
{
    AbstractPlayerCont ret;

    if ( ! predicate )
    {
        return ret;
    }

    for ( PredictPlayerPtrCont::const_iterator
              it = M_our_players.begin(),
              end = M_our_players.end();
          it != end;
          ++it )
    {
        if ( (*predicate)( **it ) )
        {
            ret.push_back( &(**it) );
        }
    }

    for ( PlayerPtrCont::const_iterator
              it = M_world->opponentsFromSelf().begin(),
              end = M_world->opponentsFromSelf().end();
          it != end;
          ++it )
    {
        if ( (*predicate)( **it ) )
        {
            ret.push_back( *it );
        }
    }

    delete predicate;

    return ret;
}
