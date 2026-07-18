// -*-c++-*-

/*!
  \file predict_state.h
  \brief predicted field state class Header File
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
 *本文件作用：定义"预测场状态"类 PredictState，作为动作链（chain_action）搜索时推演
 *           未来若干周期场上状态的轻量快照（球、我方球员、持球者、攻防 X 线等）。
 *所属子系统：chain_action 动作链决策系统。
 *关键类/数据结构：PredictState（持有指向本地 WorldModel 的指针 M_world，以及推演出的
 *           球 M_ball、我方球员容器 M_our_players、持球者号码、攻防线 X 坐标等）；
 *           VALID_PLAYER_THRESHOLD 为有效球员判定阈值常量。
 *关键设计点：
 *  - PredictState 以本地 WorldModel（wm，来自本机感知）为唯一信息源，严禁使用
 *    Ball::i()/WorldModel::i() 等全局单例——所有"看到球/对手/队友"的数据都来自 wm。
 *  - 拷贝构造时可附加花费时间、改变持球者与球位置，用以模拟某个动作造成的后果；
 *    大量 inline 访问器把查询转发到 wm（如对手、比分、游戏模式等）。
 *  - 通过 ourDefenseLineX/ourOffensePlayerLineX/offsideLineX 等提供攻防态势评估所需坐标。
 */

/////////////////////////////////////////////////////////////////////

#ifndef RCSC_PLAYER_PREDICT_STATE_H
#define RCSC_PLAYER_PREDICT_STATE_H

#include "predict_player_object.h"
#include "predict_ball_object.h"

#include <rcsc/player/world_model.h>
#include <rcsc/player/abstract_player_object.h>
#include <rcsc/player/player_predicate.h>
#include <rcsc/common/server_param.h>
#include <rcsc/geom/vector_2d.h>

#include <boost/shared_ptr.hpp>

#include <algorithm>

/*!
  \class PredictState
  \brief 动作链搜索用的"预测场状态"：推演未来若干周期后的场上快照
 */
class PredictState {
public:
    static const int VALID_PLAYER_THRESHOLD;
    //!< !< Threshold for valid player info (e.g. confidence count)
    //!< 中文：判定球员信息有效的阈值（如置信计数）

    typedef boost::shared_ptr< PredictState > Ptr;
    //!< !< pointer type alias
    //!< 中文：指针类型别名
    typedef boost::shared_ptr< const PredictState > ConstPtr;
    //!< !< const pointer type alias
    //!< 中文：常量指针类型别名

private:
    const rcsc::WorldModel * M_world;
    //!< !< local world model pointer (data source, from local perception)
    //!< 中文：本地世界模型指针（信息源，来自本机感知）
    unsigned long M_spend_time;
    //!< !< Cycles spent simulating from the initial state to the current state
    //!< 中文：从初始状态推演到当前状态所花费的周期数

    int M_ball_holder_unum;
    //!< !< player number of current ball holder (Unum_Unknown if unknown)
    //!< 中文：当前持球者的球员号码（未知为 Unum_Unknown）

    PredictBallObject M_ball;
    //!< !< current predicted ball state
    //!< 中文：当前预测的球状态

    int M_self_unum;
    //!< !< own player number
    //!< 中文：自身球员号码

    PredictPlayerPtrCont M_our_players;
    //!< !< container of our player predictions
    //!< 中文：我方球员预测对象容器


    double M_our_defense_line_x;
    //!< !< X coordinate of our defensive line
    //!< 中文：我方防守线 X 坐标
    double M_our_offense_player_line_x;
    //!< !< X coordinate of our most advanced attacking player line
    //!< 中文：我方最靠前进攻球员线 X 坐标


public:

    // ! Construct the initial predicted state with the local WorldModel (wm)
    // 中文：! 用本地 WorldModel（wm）构造初始预测状态
    PredictState( const rcsc::WorldModel & wm );

    // ! copy existing predicted state, optionally adding extra reasoning cost time
    // 中文：! 拷贝已有预测状态，并可追加额外的推演花费时间
    PredictState( const PredictState & rhs,
                  unsigned long append_spend_time = 0 );

    // ! copy state and change ball holder number and ball/holder position (simulate a dribble/pass outcome)
    // 中文：! 拷贝状态，并改变持球者号码与球/持球者位置（模拟一次带球/传球后果）
    PredictState( const PredictState & rhs,
                  unsigned long append_spend_time,
                  int ball_holder_unum,
                  const rcsc::Vector2D & ball_and_holder_pos );

    // ! copy state and change ball position (simulate ball trajectory after a kick)
    // 中文：! 拷贝状态，并改变球的位置（模拟一次踢球后球的去向）
    PredictState( const PredictState & rhs,
                  unsigned long append_spend_time,
                  const rcsc::Vector2D & ball_pos );

private:

    void init( const rcsc::WorldModel & wm );
    //!< !< Initialize players/ball/attack-defense lines etc. from local wm
    //!< 中文：从本地 wm 初始化球员/球/攻防线等
    void updateLines();
    //!< !< Update defense-line and attacking-player-line X coordinates from current player positions
    //!< 中文：依据当前球员位置更新防守线与进攻球员线 X 坐标

public:

    // ! Get cycles spent simulating from the initial state to the current state
    // 中文：! 获取从初始状态推演到当前状态所花费的周期数
    unsigned long spendTime() const
      {
          return M_spend_time;
      }

    // ! Get the current ball holder's player number
    // 中文：! 获取当前持球者的球员号码
    int ballHolderUnum() const
      {
          return M_ball_holder_unum;
      }

    // ! Get the current ball holder object (returns null if none)
    // 中文：! 获取当前持球者对象（无持球者时返回空指针）
    const rcsc::AbstractPlayerObject * ballHolder() const
      {
          if ( ballHolderUnum() == rcsc::Unum_Unknown )
          {
              return static_cast< rcsc::AbstractPlayerObject * >( 0 );
          }
          else
          {
              return ourPlayer( ballHolderUnum() );
          }
      }

    const PredictBallObject & ball() const
      {
          return M_ball;
      }

    // ! Get the 'self' player object (on invalid number, log internal error and return first player)
    // 中文：! 获取"自身"球员对象（号码非法时输出内部错误并返回首个球员）
    const rcsc::AbstractPlayerObject & self() const
      {
          if ( M_self_unum < 1 || 11 < M_self_unum )
          {
              std::cerr << "internal error: "
                        << __FILE__ << ":" << __LINE__
                        << "invalid self unum " << M_self_unum << std::endl;
              return *(M_our_players[0]);
          }

          return *(M_our_players[ M_self_unum - 1 ]);
      }

    // ! get our player object by number (returns null on invalid number)
    // 中文：! 按号码获取我方球员对象（号码非法时返回空指针）
    const rcsc::AbstractPlayerObject * ourPlayer( const int unum ) const
      {
          if ( unum < 1 || 11 < unum  )
          {
              std::cerr << "internal error: "
                        << __FILE__ << ":" << __LINE__ << ": "
                        << "invalid unum " << unum << std::endl;
              return static_cast< const rcsc::AbstractPlayerObject * >( 0 );
          }

          return &( *(M_our_players[ unum - 1 ]) );
      }

    // ! get opponent player object by number (from local wm)
    // 中文：! 按号码获取对方球员对象（来自本地 wm）
    const rcsc::AbstractPlayerObject * theirPlayer( const int unum ) const
      {
          return M_world->theirPlayer( unum );
      }

    // ! Get the predicted-object container for all our players
    // 中文：! 获取我方所有球员的预测对象容器
    const PredictPlayerPtrCont & ourPlayers() const
      {
          return M_our_players;
      }

    // ! Get the opponent player list (from local wm)
    // 中文：! 获取对方球员列表（来自本地 wm）
    const rcsc::PlayerCont & opponents() const
      {
          return M_world->opponents();
      }

    // ! Get the opponent abstract-player object container (from local wm)
    // 中文：! 获取对方球员抽象对象容器（来自本地 wm）
    const rcsc::AbstractPlayerCont & theirPlayers() const
      {
          return M_world->theirPlayers();
      }

    // ! Get opponents visible from self's view (from local wm)
    // 中文：! 获取从自身视角可见的对方球员（来自本地 wm）
    const rcsc::PlayerPtrCont & opponentsFromSelf() const
      {
          return M_world->opponentsFromSelf();
      }

    // ! Get the opponent nearest to a given point (forwarded to local wm)
    // 中文：! 获取距离给定点最近的对方球员（转发到本地 wm）
    const rcsc::PlayerObject * getOpponentNearestTo( const rcsc::Vector2D & point,
                                                     const int count_thr,
                                                     double * dist_to_point ) const
      {
          return M_world->getOpponentNearestTo( point, count_thr, dist_to_point );
      }

    // ! Get a teammate's player-type ability by number (PlayerType, from local wm)
    // 中文：! 获取我方某号码球员的能力类型（PlayerType，来自本地 wm）
    const rcsc::PlayerType * ourPlayerType( const int unum ) const
      {
          return M_world->ourPlayerType( unum );
      }

    // ! Get our goalkeeper object (returns null if none)
    // 中文：! 获取我方守门员对象（无守门员时返回空指针）
    const rcsc::AbstractPlayerObject * getOurGoalie() const
      {
          if ( M_world->ourGoalieUnum() == rcsc::Unum_Unknown )
          {
              return static_cast< rcsc::AbstractPlayerObject * >( 0 );
          }

          return ourPlayer( M_world->ourGoalieUnum() );
      }

    // ! Get the opponent goalkeeper object (from local wm)
    // 中文：! 获取对方守门员对象（来自本地 wm）
    const rcsc::PlayerObject * getOpponentGoalie() const
      {
          return M_world->getOpponentGoalie();
      }

    // ! Get the current play mode (from local wm)
    // 中文：! 获取当前比赛模式（来自本地 wm）
    const rcsc::GameMode & gameMode() const
      {
          return M_world->gameMode();
      }

    // ! Get the current game time (from local wm)
    // 中文：! 获取当前游戏时间（来自本地 wm）
    const rcsc::GameTime & currentTime() const
      {
          return M_world->time();
      }

    // ! Get our team's side orientation (left/right half, from local wm)
    // 中文：! 获取我方队伍朝向（左/右半场，来自本地 wm）
    rcsc::SideID ourSide() const
      {
          return M_world->ourSide();
      }

    // ! Get the offside line X coordinate (max of wm offside line and ball X)
    // 中文：! 获取越位线 X 坐标（取 wm 越位线与球 X 坐标的较大值）
    double offsideLineX() const
      {
          return std::max( M_world->offsideLineX(), M_ball.pos().x );
      }

    // ! Get our defense-line X coordinate (from simulated M_our_defense_line_x)
    // 中文：! 获取我方防守线 X 坐标（来自推演的 M_our_defense_line_x）
    double ourDefenseLineX() const
      {
          return M_our_defense_line_x;
      }

    // ! Get our most-advanced attacking player line X coordinate (from simulation)
    // 中文：! 获取我方最靠前进攻球员线 X 坐标（来自推演）
    double ourOffensePlayerLineX() const
      {
          return M_our_offense_player_line_x;
      }

    // ! Get the opponent defenders' line X coordinate (from local wm)
    // 中文：! 获取对方防守球员线 X 坐标（来自本地 wm）
    double theirDefensePlayerLineX() const
      {
          return M_world->theirDefensePlayerLineX();
      }

    // ! Count visible teammates toward a direction (from local wm)
    // 中文：! 统计朝某方向可见的队友数量（来自本地 wm）
    int dirCount( const rcsc::AngleDeg & angle )
      {
          return M_world->dirCount( angle );
      }

    // ! Count max/total/average visible teammates within an angle range (from local wm)
    // 中文：! 统计某角度范围内可见队友的最大/总和/平均数量（来自本地 wm）
    int dirRangeCount( const rcsc::AngleDeg & angle,
                       const double & width,
                       int * max_count,
                       int * sun_count,
                       int * ave_count ) const
      {
          return M_world->dirRangeCount( angle, width,
                                         max_count, sun_count, ave_count );
      }

    // ! Get auditory memory (from local wm)
    // 中文：! 获取听觉记忆（来自本地 wm）
    const rcsc::AudioMemory & audioMemory() const
      {
          return M_world->audioMemory();
      }

    // ! filter players by predicate (implementation in .cpp)
    // 中文：! 按谓词筛选满足条件的球员集合（实现见 .cpp）
    rcsc::AbstractPlayerCont getPlayerCont( const rcsc::PlayerPredicate * predicate ) const;
};

#endif
