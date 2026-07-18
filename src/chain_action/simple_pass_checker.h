// -*-c++-*-

/*
 *Copyright:

 Copyright (C) Hiroki SHIMORA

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
 *本文件作用：定义 SimplePassChecker，是 PassChecker 的一个简单具体实现，用较基础的
 *           几何/可见性规则判断传球路线是否会被对方拦截。
 *所属子系统：chain_action 动作链决策系统。
 *关键类：SimplePassChecker（继承自 PassChecker；默认构造函数；重写 operator()）。
 *关键设计点：
 *  - 依据本地 WorldModel 推演出的 PredictState 检查传球路线上是否存在能拦截球的对方
 *    球员（去中心化，不使用全局单例）。
 *  - 相比严格版检查器，规则更简单、计算更快，适合作为初步筛选。
 */

/////////////////////////////////////////////////////////////////////

#ifndef SIMPLE_PASS_CHECKER_H
#define SIMPLE_PASS_CHECKER_H

#include "pass_checker.h"

/*!
  \class SimplePassChecker
  \brief PassChecker 的简单实现：用基础几何规则判断传球是否安全
 */
class SimplePassChecker
    : public PassChecker {

public:

    // ! Default constructor
    // 中文：! 默认构造函数
    SimplePassChecker()
      { }

    // ! check whether the pass from->receive_point->to is safe (simple geometric check)
    // 中文：! 判断从 from 经 receive_point 传给 to 的传球是否安全（简单几何判定）
    bool operator()( const PredictState & state,
                     const rcsc::AbstractPlayerObject & from,
                     const rcsc::AbstractPlayerObject & to,
                     const rcsc::Vector2D & receive_point,
                     const double & ball_speed ) const;
};

#endif
