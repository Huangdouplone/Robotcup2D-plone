// -*-c++-*-

/*
 *Copyright:

 Copyright (C) 2026 FM Plone Team
 Portions ported from WrightEagle BASE SOURCE CODE RELEASE 2016,
 (C) 1998-2016 WrightEagle 2D Soccer Simulation Team (BSD license),
 Multi-Agent Systems Lab., USTC. Redistribution and use permitted under
 the original BSD terms; see WrightEagleBase distribution for details.

 This code is free software; you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published
 by the Free Software Foundation; either version 3, or (at your option)
 any later version.

 *EndCopyright:
 */

/////////////////////////////////////////////////////////////////////

#ifndef WE_MATH_H
#define WE_MATH_H

/*!
  \file we_math.h
  \brief WrightEagle 融合：闭式运动学公式 + 效用曲线（S8 计划资产）
  中文：WrightEagle 融合：闭式运动学公式 + 效用曲线（S8 计划资产）

  全部为 header-only 内联公式，显式传入 ball_decay（默认 0.94），
  不读任何单例 —— 可被独立对拍工具（tools/test_we_intercept.cpp）
  直接编译，不依赖 ServerParam 初始化。
  中文：显式参数设计使公式可在无 ServerParam 的环境下做单元对拍。
*/

#include <cmath>
#include <algorithm>

namespace we {

/*-------------------------------------------------------------------*/
/*!
  球经 cycle 个周期后的累计位移（等比级数闭式解）：
  d(n) = v0 * (1 - decay^n) / (1 - decay)
*/
inline
double
ball_travel_dist( const int cycle,
                  const double first_speed,
                  const double ball_decay )
{
    if ( cycle <= 0 ) return 0.0;
    return first_speed * ( 1.0 - std::pow( ball_decay, cycle ) )
           / ( 1.0 - ball_decay );
}

/*-------------------------------------------------------------------*/
/*!
  球经 cycle 个周期后的速度：v(n) = v0 * decay^n
*/
inline
double
ball_speed_at( const int cycle,
               const double first_speed,
               const double ball_decay )
{
    if ( cycle <= 0 ) return first_speed;
    return first_speed * std::pow( ball_decay, cycle );
}

/*-------------------------------------------------------------------*/
/*!
  球走完 dist 位移所需周期（bt(x) 闭式解）：
  t = ln(1 - dist*(1-decay)/v0) / ln(decay)
  dist 超过最远行程时返回 -1（不可达）。
*/
inline
double
ball_travel_time( const double dist,
                  const double first_speed,
                  const double ball_decay )
{
    const double max_dist = first_speed / ( 1.0 - ball_decay );
    if ( dist < 0.0 ) return 0.0;
    if ( dist >= max_dist - 1.0e-6 ) return -1.0;
    return std::log( 1.0 - dist * ( 1.0 - ball_decay ) / first_speed )
           / std::log( ball_decay );
}

/*-------------------------------------------------------------------*/
/*!
  球最远总行程：v0 / (1 - decay)
*/
inline
double
ball_max_travel( const double first_speed,
                 const double ball_decay )
{
    return first_speed / ( 1.0 - ball_decay );
}

/*-------------------------------------------------------------------*/
/*!
  ReciprocalCurve：WE 的效用曲线 y = c0 + c1/(1 + exp(k*(x - x0)))
  S9（Kicker 效用）使用；本批（S8-a）仅随资产一并落地。
*/
struct ReciprocalCurve {
    double M_x0;
    double M_c0;
    double M_c1;
    double M_k;

    ReciprocalCurve( const double x0 = 0.0,
                     const double c0 = 0.0,
                     const double c1 = 1.0,
                     const double k = 1.0 )
        : M_x0( x0 ), M_c0( c0 ), M_c1( c1 ), M_k( k )
      { }

    double
    getValue( const double x ) const
      {
          return M_c0
                 + M_c1 / ( 1.0 + std::exp( M_k * ( x - M_x0 ) ) );
      }
};

} // namespace we

#endif
