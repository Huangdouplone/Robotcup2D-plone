// -*-c++-*-

/*
 *Copyright:

 Copyright (C) Hidehisa AKIYAMA

 This code is free software; you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation; either version 2, or (at your option)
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
 *本文件作用：定义 ActGen_SimpleDribble，一个具体的动作生成器，用于生成"简单带球"
 *           （SimpleDribble）候选动作——沿较直接路径带球越过对手的协同动作。
 *所属子系统：chain_action 动作链决策系统（动作生成器接口层）。
 *关键类：ActGen_SimpleDribble（继承自 ActionGenerator；重写纯虚 generate()）。
 *关键设计点：generate() 依据本地 WorldModel（wm，来自本机感知）推演场上信息来生成
 *           简单带球候选，严禁使用全局球/世界模型单例；具体逻辑见 .cpp。
 */

/////////////////////////////////////////////////////////////////////

#ifndef ACTGEN_SIMPLE_DRIBBLE_H
#define ACTGEN_SIMPLE_DRIBBLE_H

#include "action_generator.h"

namespace rcsc {
class AbstractPlayerObject;
class Vector2D;
}

// ! SimpleDribble action generator: dribble past opponents along a fairly direct path
// 中文：! 简单带球（SimpleDribble）动作生成器：沿较直接路径带球越过对手的候选
class ActGen_SimpleDribble
    : public ActionGenerator {

public:
    virtual
    // ! generate simple-dribble candidates from local wm and predicted state, append to result
    // 中文：! 依据本地 wm 与当前预测状态 state，生成简单带球候选并追加到 result
    void generate( std::vector< ActionStatePair > * result,
                   const PredictState & state,
                   const rcsc::WorldModel & wm,
                   const std::vector< ActionStatePair > & path ) const;

};

#endif
