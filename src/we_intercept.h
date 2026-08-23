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

#ifndef WE_INTERCEPT_H
#define WE_INTERCEPT_H

#include <rcsc/geom/vector_2d.h>

/*!
  \file we_intercept.h
  \brief WrightEagle 解析拦截解（S8 计划：FM_ENABLE_WE_INTERCEPT 资产内核）
  中文：WrightEagle 解析拦截解（S8 计划：FM_ENABLE_WE_INTERCEPT 资产内核）

  移植自 WEbase InterceptModel（CalcInterception / CalcTangPoint /
  CalcInterPoint），按融合纪律重写：
  - 类型层：rcsc::Vector2D + 显式 double 参数，不引入 WE 类型系统/单例；
  - ball_decay 显式传参（运行时由调用方传 ServerParam::i().ballDecay()，
    对拍工具传 0.94），公式可在无 ServerParam 环境下独立验证。

  模型假设（与 WE 原始语义一致）：
  - 球：无噪声、按 decay 等比减速的质点；
  - 球员：以 player_speed_max 匀速直线机动、可控半径 kick_area、
    有 cycle_delay 周期的位置/反应延迟。
  返回的截球周期为连续值（模型时间），消费方按需取整。
*/

namespace we {

/*-------------------------------------------------------------------*/
/*!
  \struct InterceptSolution
  \brief 解析拦截解集
  中文：解析拦截解集

  interp/intert：截球点（沿球路相对球初始位置的距离）与对应周期。
  切点（tangp/tangv）描述截球窗口的边界，供上层做窗口判断。
*/
struct InterceptSolution {
    int interc;          // 解的个数（1 或 3）
    double interp[ 3 ];  // 截球点距离
    double intert[ 3 ];  // 截球周期（连续）
    int tangc;           // 切点个数（0/1/2）
    double tangp[ 2 ];   // 切点距离
    double tangv[ 2 ];   // 切点处球速

    InterceptSolution();

    /*!
      最早有效截球周期；无解返回 -1。
    */
    double minCycle() const;
};

/*-------------------------------------------------------------------*/
/*!
  \brief 解析求解：球员最早能触到飞行中球的周期。
  中文：解析求解：球员最早能触到飞行中球的周期。

  \param ball_pos 球初始位置
  \param ball_vel 球初始速度（方向即球路方向）
  \param player_pos 球员当前位置
  \param player_speed_max 球员有效速度上限（建议含体力折减）
  \param kick_area 可控半径（kickableArea + 安全缓冲）
  \param cycle_delay 球员位置/反应延迟（周期）
  \param ball_decay 球衰减系数（服务器 0.94）
  \param sol 输出解集（可为 nullptr）
  \return 最早截球周期（连续值，>=0）；模型下不可达返回 -1
*/
double
calcInterception( const rcsc::Vector2D & ball_pos,
                  const rcsc::Vector2D & ball_vel,
                  const rcsc::Vector2D & player_pos,
                  const double player_speed_max,
                  const double kick_area,
                  const double cycle_delay,
                  const double ball_decay,
                  InterceptSolution * sol );

/*-------------------------------------------------------------------*/
/*!
  \brief 服务器整数周期语义下的精确最早触球周期（S8-a 运行时消费端）
  中文：服务器整数周期语义下的精确最早触球周期

  与 calcInterception 用同一理想球员模型（cd 为“观测陈旧 => 对手已
  预跑 cd 周期”的保守项，与 WE 原语义一致：pt = (s-ka)/vp - cd），
  但触球判定只在整数周期进行，与 rcssserver 一致。逐周期增量推进
  闭式球运动学，并以解析解 t 作为扫描起点（连续首触 <= 离散步首触），
  典型只需数次迭代。

  \return 最早可触球的整数周期（0..horizon），horizon 内不可达返回 -1
*/
int
discreteInterceptCycle( const rcsc::Vector2D & ball_pos,
                        const rcsc::Vector2D & ball_vel,
                        const rcsc::Vector2D & player_pos,
                        const double player_speed_max,
                        const double kick_area,
                        const double cycle_delay,
                        const double ball_decay,
                        const int horizon = 150 );

} // namespace we

#endif
