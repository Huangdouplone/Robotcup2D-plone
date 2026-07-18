// -*-c++-*-

/*!
  \file predict_ball_object.h
  \brief 动作链推演用的预测球对象类头文件.
*/

/*
 *Copyright:

 Copyright (C) Hidehisa AKIYAMA, Hiroki SHIMORA

 This code is free software; you can redistribute it and/or
 modify it under the terms of the GNU Lesser General Public
 License as published by the Free Software Foundation; either
 version 2.1 of the License, or (at your option) any later version.

 This library is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 Lesser General Public License for more details.

 You should have received a copy of the GNU Lesser General Public
 License along with this library; if not, write to the Free Software
 Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA

 *EndCopyright:
 */

/*
 *本文件作用：定义用于"动作链推演"的预测用球对象 PredictBallObject，仅保存球的位置
 *           与速度，是 PredictState 中球的轻量表示。
 *所属子系统：chain_action 动作链决策系统。
 *关键类：PredictBallObject——持有 M_pos（位置）与 M_vel（速度），提供多种构造函数、
 *           assign/setPos/setVel 赋值器与 pos()/vel() 只读访问器。
 *关键设计点：
 *  - 该对象不依赖全局球状态（严禁 Ball::i()），所有信息在构造或推演时显式传入，
 *    符合本队"去中心化、仅依赖本地 WorldModel"的架构约束。
 *  - 与 rcsc 中较重的 BallObject 相比，此结构更轻，适合在动作链搜索中大量拷贝。
 */

/////////////////////////////////////////////////////////////////////

#ifndef RCSC_PLAYER_PREDICT_BALL_OBJECT_H
#define RCSC_PLAYER_PREDICT_BALL_OBJECT_H

#include <rcsc/geom/vector_2d.h>

/*!
  \class PredictBallObject
  \brief 预测用球对象状态（仅含位置与速度）
 */
class PredictBallObject {
private:
    rcsc::Vector2D M_pos;
    //!< !< ball position
    //!< 中文：球的位置
    rcsc::Vector2D M_vel;
    //!< !< ball velocity
    //!< 中文：球的速度

public:
    PredictBallObject()
        : M_pos( 0.0, 0.0 ),
          M_vel( 0.0, 0.0 )
      { }

    PredictBallObject( const rcsc::Vector2D & pos )
        : M_pos( pos ),
          M_vel( 0.0, 0.0 )
      { }

    PredictBallObject( const rcsc::Vector2D & pos,
                       const rcsc::Vector2D & vel )
        : M_pos( pos ),
          M_vel( vel )
      { }

    PredictBallObject & assign( const rcsc::Vector2D & pos,
                                const rcsc::Vector2D & vel )
      {
          M_pos = pos;
          M_vel = vel;
          return *this;
      }

    PredictBallObject & setPos( const rcsc::Vector2D & pos )
      {
          M_pos = pos;
          return *this;
      }

    PredictBallObject & setVel( const rcsc::Vector2D & vel )
      {
          M_vel = vel;
          return *this;
      }

    const rcsc::Vector2D & pos() const
      {
          return M_pos;
      }

    const rcsc::Vector2D & vel() const
      {
          return M_vel;
      }
};

#endif
