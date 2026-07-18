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
 *本文件作用：定义"传球检查器"抽象基类 PassChecker，作为函数对象，判断从一名球员
 *           向另一名球员传球的路线与接球点是否"安全可传"（不会被对方截断）。
 *所属子系统：chain_action 动作链决策系统。
 *关键类：PassChecker——虚析构；纯虚 operator()(state, from, to, receive_point,
 *           first_ball_speed) 返回该传球是否可行（安全）。
 *关键设计点：
 *  - 检查依据的全部场上信息来自本地 WorldModel 推演出的 PredictState（去中心化，
 *    严禁使用全局球/世界模型单例）。
 *  - 具体的"是否被对手拦截/阻挡"安全判定由派生类（如 SimplePassChecker）实现。
 */

/////////////////////////////////////////////////////////////////////

#ifndef PASS_CHECKER_H
#define PASS_CHECKER_H

#include "predict_state.h"

namespace rcsc {
class AbstractPlayerObject;
class Vector2D;
}

class PassChecker {

protected:
    virtual
    ~PassChecker()
      { }

public:
    // ! check whether the pass from->receive_point->to is safe and feasible
    // 中文：! 判断从 from 经 receive_point 传给 to 的传球是否安全可行
    // ! \param state current predicted state (from local wm)
    // 中文：! \param state 当前预测状态（信息来自本地 wm）
    // ! \param from pass initiator
    // 中文：! \param from 传球发起者
    // ! \param to pass target (receiver)
    // 中文：! \param to 传球目标（接球者）
    // ! \param receive_point receive point
    // 中文：! \param receive_point 接球点
    // ! \param first_ball_speed initial ball speed
    // 中文：! \param first_ball_speed 首拍球速
    // ! \return returns true if the pass route is safe to execute
    // 中文：! \return 若该传球路线安全可传则返回 true
    virtual
    bool operator()( const PredictState & state,
                     const rcsc::AbstractPlayerObject & from,
                     const rcsc::AbstractPlayerObject & to,
                     const rcsc::Vector2D & receive_point,
                     const double & first_ball_speed ) const = 0;
};

#endif
