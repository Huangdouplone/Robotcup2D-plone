// -*-c++-*-

/*
 *Copyright:

 Copyright (C) 2026 FM Plone Team
 Ported from WrightEagle BASE SOURCE CODE RELEASE 2016,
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

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "we_intercept.h"

#include <cmath>
#include <algorithm>

namespace {

//! 与 WEbase Types.h 的 FLOAT_EPS 同值（6e-6）
const double FLOAT_EPS = 0.000006;

//! 牛顿迭代收敛阈值（距离量纲，米）
const double MINERROR = 0.01;

inline
int
sign( const double x )
{
    return ( x >= 0.0 ? 1 : -1 );
}

/*-------------------------------------------------------------------*/
/*!
  计算切点个数与位置（WE InterceptModel::CalcTangPoint 移植）。

  球运动 x 距离需时：bt(x) = ln(1 - x(1-a)/v0)/ln(a)，a 为 ball decay
  人运动到此处最短时间：pt(x) = (s(x) - ka)/vp - cd，
  s(x) = sqrt((x-x0)^2 + y0^2)
  切点满足 pt(x) = bt(x) 且 pt'(x) = bt'(x)，牛顿迭代求解。
*/
int
calcTangPoint( const double x0,
               const double y0,
               const double vp,
               const double ka,
               const double cd,
               const double alpha,
               const double ln_alpha,
               double * tangp,
               double * tangv )
{
    if ( std::fabs( y0 ) < FLOAT_EPS )
    {
        return 0; // 球员恰在球路上，无切点
    }

    double s, p, alpha_p, f, dfdx, last_f = 1000.0, x;
    int iteration_cycle = 0;

    x = x0;
    do {
        iteration_cycle += 1;
        if ( iteration_cycle > 10 )
        {
            break;
        }
        s = std::sqrt( ( x - x0 ) * ( x - x0 ) + y0 * y0 );
        p = ( s - ka ) / vp - cd;
        if ( p < 0.0 ) p = 0.0;
        alpha_p = std::pow( alpha, p );
        f = 1.0 - alpha_p * ( 1.0 - x * ( x - x0 ) * ln_alpha / ( s * vp ) );

        if ( std::fabs( f ) > std::fabs( last_f ) )
        {
            return 0; // 不收敛 => 没有切点
        }
        last_f = f;

        dfdx = ln_alpha / vp
               * ( ( x - x0 ) * ( f - 1.0 ) / s
                   + alpha_p * ( ( x + x - x0 ) / s
                                 - x * ( x - x0 ) * ( x - x0 ) / ( s * s * s ) ) );
        if ( std::fabs( dfdx ) < FLOAT_EPS )
        {
            dfdx = sign( dfdx ) * FLOAT_EPS;
        }
        x = x - f / dfdx;
    } while ( std::fabs( f ) > MINERROR );

    tangp[ 0 ] = x;

    s = std::sqrt( ( x - x0 ) * ( x - x0 ) + y0 * y0 );
    p = ( s - ka ) / vp - cd;
    if ( p < 0.0 ) p = 0.0;
    alpha_p = std::pow( alpha, p );
    if ( 1.0 - alpha_p < FLOAT_EPS )
    {
        // 到切点几乎不花时间：窗口边界退化
        tangv[ 0 ] = 1000.0;
        return 1;
    }
    tangv[ 0 ] = x * ( 1.0 - alpha ) / ( 1.0 - alpha_p );

    x += 0.5; // 检测是否只有一个切点
    s = std::sqrt( ( x - x0 ) * ( x - x0 ) + y0 * y0 );
    p = ( s - ka ) / vp - cd;
    if ( p < 0.0 ) p = 0.0;
    alpha_p = std::pow( alpha, p );
    f = 1.0 - alpha_p * ( 1.0 - x * ( x - x0 ) * ln_alpha / ( s * vp ) );
    if ( f > 0.0 )
    {
        return 1; // 只有一个（外）切点
    }

    do {
        x += 15.0;
        s = std::sqrt( ( x - x0 ) * ( x - x0 ) + y0 * y0 );
        p = ( s - ka ) / vp - cd;
        if ( p < 0.0 ) p = 0.0;
        alpha_p = std::pow( alpha, p );
        f = 1.0 - alpha_p * ( 1.0 - x * ( x - x0 ) * ln_alpha / ( s * vp ) );
    } while ( f < 0.0 );
    dfdx = ln_alpha / vp
           * ( ( x - x0 ) * ( f - 1.0 ) / s
               + alpha_p * ( ( x + x - x0 ) / s
                             - x * ( x - x0 ) * ( x - x0 ) / ( s * s * s ) ) );
    if ( std::fabs( dfdx ) < FLOAT_EPS )
    {
        dfdx = sign( dfdx ) * FLOAT_EPS;
    }
    x = x - f / dfdx;

    iteration_cycle = 0;
    while ( std::fabs( f ) > MINERROR )
    {
        iteration_cycle += 1;
        if ( iteration_cycle > 10 )
        {
            break;
        }
        s = std::sqrt( ( x - x0 ) * ( x - x0 ) + y0 * y0 );
        p = ( s - ka ) / vp - cd;
        if ( p < 0.0 ) p = 0.0;
        alpha_p = std::pow( alpha, p );
        f = 1.0 - alpha_p * ( 1.0 - x * ( x - x0 ) * ln_alpha / ( s * vp ) );
        dfdx = ln_alpha / vp
               * ( ( x - x0 ) * ( f - 1.0 ) / s
                   + alpha_p * ( ( x + x - x0 ) / s
                                 - x * ( x - x0 ) * ( x - x0 ) / ( s * s * s ) ) );
        if ( std::fabs( dfdx ) < FLOAT_EPS )
        {
            dfdx = sign( dfdx ) * FLOAT_EPS;
        }
        x = x - f / dfdx;
    }

    tangp[ 1 ] = x;
    s = std::sqrt( ( x - x0 ) * ( x - x0 ) + y0 * y0 );
    p = ( s - ka ) / vp - cd;
    if ( p < 0.0 ) p = 0.0;
    alpha_p = std::pow( alpha, p );
    if ( 1.0 - alpha_p < FLOAT_EPS )
    {
        tangv[ 1 ] = 1000.0;
    }
    else
    {
        tangv[ 1 ] = x * ( 1.0 - alpha ) / ( 1.0 - alpha_p );
    }
    return 2; // 外切点 + 内切点
}

/*-------------------------------------------------------------------*/
/*!
  求解截球交点（WE InterceptModel::CalcInterPoint 移植）。
  f(x) = pt(x) - bt(x)，牛顿迭代；结果夹在 [0, max_x]。
*/
double
calcInterPoint( const double x_init,
                const double x0,
                const double y0,
                const double vb,
                const double vp,
                const double ka,
                const double cd,
                const double alpha,
                const double ln_alpha )
{
    const double max_x = vb / ( 1.0 - alpha ) - 0.1;

    double s, p, f, dfdx, x;
    int iteration_cycle = 0;

    x = x_init;
    do {
        iteration_cycle += 1;
        if ( iteration_cycle > 10 )
        {
            break;
        }
        x = std::min( x, max_x );
        s = std::sqrt( ( x - x0 ) * ( x - x0 ) + y0 * y0 );
        p = ( s - ka ) / vp - cd;
        if ( p < 0.0 ) p = 0.0;
        f = p - std::log( 1.0 - x * ( 1.0 - alpha ) / vb ) / ln_alpha;
        dfdx = ( x - x0 ) / ( s * vp )
               + ( 1.0 / ln_alpha ) / ( vb / ( 1.0 - alpha ) - x );
        if ( std::fabs( dfdx ) < FLOAT_EPS )
        {
            dfdx = sign( dfdx ) * FLOAT_EPS;
        }
        x = x - f / dfdx;
    } while ( std::fabs( f ) > MINERROR );

    return std::max( 0.0, std::min( x, max_x ) );
}

} // anonymous namespace

namespace we {

/*-------------------------------------------------------------------*/

InterceptSolution::InterceptSolution()
    : interc( 0 )
    , tangc( 0 )
{
    for ( int i = 0; i < 3; ++i )
    {
        interp[ i ] = 0.0;
        intert[ i ] = -1.0;
    }
    tangp[ 0 ] = tangp[ 1 ] = 0.0;
    tangv[ 0 ] = tangv[ 1 ] = 0.0;
}

double
InterceptSolution::minCycle() const
{
    double best = -1.0;
    for ( int i = 0; i < interc && i < 3; ++i )
    {
        if ( intert[ i ] >= 0.0
             && std::isfinite( intert[ i ] )
             && ( best < 0.0 || intert[ i ] < best ) )
        {
            best = intert[ i ];
        }
    }
    return best;
}

/*-------------------------------------------------------------------*/
/*!
  WE InterceptModel::CalcInterception 移植：坐标旋转到球路坐标系后
  按切点结构求最早截球周期。
  中文：坐标旋转到球路坐标系后按切点结构求最早截球周期。
*/
double
calcInterception( const rcsc::Vector2D & ball_pos,
                  const rcsc::Vector2D & ball_vel,
                  const rcsc::Vector2D & player_pos,
                  const double player_speed_max,
                  const double kick_area,
                  const double cycle_delay,
                  const double ball_decay,
                  InterceptSolution * sol )
{
    InterceptSolution tmp;
    if ( ! sol ) sol = &tmp;
    *sol = InterceptSolution();

    const double alpha = ball_decay;
    const double ln_alpha = std::log( alpha );

    // 球员位置旋转到“球路方向为 +x”的坐标系（WE 原始做法）。
    // 注意：rcsc 的 operator- 返回 const 值而 rotate() 非 const，
    // 不能链式写在临时对象上，必须先落入可变局部变量。
    rcsc::Vector2D start_pt = player_pos - ball_pos;
    start_pt.rotate( -ball_vel.th().degree() );

    const double x0 = start_pt.x;
    const double y0 = start_pt.y;
    const double ball_spd = ball_vel.r();

    const double vp = player_speed_max;
    const double ka = kick_area;
    const double cd = cycle_delay;

    if ( vp < 1.0e-5 || ball_decay <= 0.0 || ball_decay >= 1.0 )
    {
        return -1.0; // 参数非法
    }

    const double max_x = ball_spd / ( 1.0 - alpha );

    const double s = std::sqrt( x0 * x0 + y0 * y0 );
    const double self_fix = ka + cd * vp;

    if ( s < self_fix )
    {
        // 最好情况：现在就可触球
        sol->tangc = 0;
        sol->interc = 1;
        sol->interp[ 0 ] = 0.0;
        sol->intert[ 0 ] = 0.0;
        return 0.0;
    }

    if ( ball_spd < 0.1 )
    {
        // 慢球：按静态点估算
        sol->tangc = 0;
        sol->interc = 1;
        sol->interp[ 0 ] = 0.0;
        double p = ( s - ka ) / vp - cd;
        if ( p < 0.0 ) p = 0.0;
        sol->intert[ 0 ] = p;
        return p;
    }

    // 切点结构（窗口边界信息，供上层与 S9 使用）
    const int n = calcTangPoint( x0, y0, vp, ka, cd, alpha, ln_alpha,
                                 sol->tangp, sol->tangv );
    sol->tangc = n;

    // 根求解：多初值候选（0=早截 / max(0,x0)=身旁 / max_x-1=停球点附近，
    // 两切点时再加窗口中点与晚段中点），牛顿迭代后按残差 |pt-bt| 验证，
    // 只收留真根，取最早。
    // 对拍实证（2026-08-24，20000 组）：WE 原始分支用单一初值，在
    // “球早期擦身”位形会漏掉早根（对连续真值偏晚最多 +10 周期），
    // 多初值 + 验证后 |err|<=0.01 覆盖率达标。
    double cand_x[ 5 ];
    int n_cand = 0;
    cand_x[ n_cand++ ] = 0.0;
    cand_x[ n_cand++ ] = std::max( 0.0, x0 );
    cand_x[ n_cand++ ] = max_x - 1.0;
    if ( n == 2 )
    {
        cand_x[ n_cand++ ] = ( sol->tangp[ 0 ] + sol->tangp[ 1 ] ) * 0.5;
        cand_x[ n_cand++ ] = ( sol->tangp[ 1 ] + max_x ) * 0.5;
    }

    double best_t = -1.0;
    double verified_x[ 5 ];
    double verified_t[ 5 ];
    int n_verified = 0;

    for ( int i = 0; i < n_cand; ++i )
    {
        const double xr = calcInterPoint( cand_x[ i ], x0, y0, ball_spd, vp,
                                          ka, cd, alpha, ln_alpha );
        // 残差验证：g(x) = pt(x) - bt(x)
        const double sr = std::sqrt( ( xr - x0 ) * ( xr - x0 ) + y0 * y0 );
        const double pt = std::max( 0.0, ( sr - ka ) / vp - cd );
        if ( xr * ( 1.0 - alpha ) / ball_spd >= 1.0 )
        {
            continue;
        }
        const double bt = std::log( 1.0 - xr * ( 1.0 - alpha ) / ball_spd )
                          / ln_alpha;
        if ( std::fabs( pt - bt ) > 0.02 )
        {
            continue; // 牛顿未收敛到真根
        }
        if ( bt < 0.0 || ! std::isfinite( bt ) )
        {
            continue;
        }
        if ( best_t < 0.0 || bt < best_t )
        {
            best_t = bt;
        }
        // 去重收集（供解集结构）
        bool dup = false;
        for ( int j = 0; j < n_verified; ++j )
        {
            if ( std::fabs( verified_x[ j ] - xr ) < 0.1 )
            {
                dup = true;
                break;
            }
        }
        if ( ! dup && n_verified < 5 )
        {
            verified_x[ n_verified ] = xr;
            verified_t[ n_verified ] = bt;
            ++n_verified;
        }
    }

    // 解集按时间排序填充（最多 3 个）
    for ( int i = 0; i < n_verified && i < 3; ++i )
    {
        for ( int j = i + 1; j < n_verified; ++j )
        {
            if ( verified_t[ j ] < verified_t[ i ] )
            {
                std::swap( verified_x[ i ], verified_x[ j ] );
                std::swap( verified_t[ i ], verified_t[ j ] );
            }
        }
        sol->interp[ i ] = verified_x[ i ];
        sol->intert[ i ] = verified_t[ i ];
    }
    sol->interc = std::min( n_verified, 3 );

    return ( best_t >= 0.0 && std::isfinite( best_t ) ) ? best_t : -1.0;
}

/*-------------------------------------------------------------------*/
/*!
  整数周期精确版（S8-a 运行时消费端）。

  对拍实证（2026-08-24，20000 组随机样本）：WE 解析解相对连续模型
  正确（残差<=0.01），但相对服务器离散语义在“球早期擦身、触球窗口
  极窄”的位形下会给出偏早 20-80 周期的估计（窗口在整数周期间被跳
  过）。本函数在同一理想球员模型下逐周期精确判定，供否决类消费方
  使用；解析解保留为快速下界与 S9 资产。
  中文：解析解做扫描起点下界，逐周期推进闭式运动学做精确判定。
*/
int
discreteInterceptCycle( const rcsc::Vector2D & ball_pos,
                        const rcsc::Vector2D & ball_vel,
                        const rcsc::Vector2D & player_pos,
                        const double player_speed_max,
                        const double kick_area,
                        const double cycle_delay,
                        const double ball_decay,
                        const int horizon )
{
    if ( player_speed_max < 1.0e-5
         || ball_decay <= 0.0 || ball_decay >= 1.0
         || horizon <= 0 )
    {
        return -1;
    }

    const double ball_spd = ball_vel.r();
    const double s0 = player_pos.dist( ball_pos );

    // 最好情况：t=0 已可触（含 cd 预跑补偿）
    if ( s0 <= kick_area + cycle_delay * player_speed_max )
    {
        return 0;
    }

    if ( ball_spd < 0.1 )
    {
        // 静态球：直接闭式
        const double t = ( s0 - kick_area ) / player_speed_max - cycle_delay;
        if ( t <= 0.0 ) return 0;
        const int n = static_cast< int >( std::ceil( t ) );
        return ( n <= horizon ) ? n : -1;
    }

    // 从 0 全扫（不用解析解做起点：解析高估会跳过更早触球；
    // 150 周期增量推进开销可忽略，换取结果与模型严格一致）
    const rcsc::Vector2D dir = ball_vel / ball_spd;
    const rcsc::Vector2D rel = player_pos - ball_pos;
    const double x0 = rel.x * dir.x + rel.y * dir.y; // 纵向（沿球路）
    const double y0 = -rel.x * dir.y + rel.y * dir.x; // 横向

    // 增量推进：v_n = v0 * decay^n，d_n = 累计位移
    double v = ball_spd;
    double d = 0.0;

    for ( int n = 0; n <= horizon; ++n )
    {
        const double s = std::sqrt( ( d - x0 ) * ( d - x0 ) + y0 * y0 );
        if ( s <= kick_area + player_speed_max * ( n + cycle_delay ) )
        {
            return n;
        }
        d += v;
        v *= ball_decay;
        if ( v < 0.005 && n > 40 )
        {
            // 球已停：此后 s 不变、reach 线性增长，直接闭式判定
            const double s_rest = std::sqrt( ( d - x0 ) * ( d - x0 ) + y0 * y0 );
            const double t_rest = ( s_rest - kick_area ) / player_speed_max
                                  - cycle_delay;
            if ( t_rest <= 0.0 ) return std::min( horizon, n + 1 );
            const int nn = n + static_cast< int >( std::ceil( t_rest ) );
            return ( nn <= horizon ) ? nn : -1;
        }
    }

    return -1;
}

} // namespace we
