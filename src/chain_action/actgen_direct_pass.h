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
 *本文件作用：定义 ActGen_DirectPass，一个具体的动作生成器，用于生成"直接传球"
 *           （DirectPass）候选动作——在持球状态下向某接球队友直接出球的协同动作。
 *所属子系统：chain_action 动作链决策系统（动作生成器接口层）。
 *关键类：ActGen_DirectPass（继承自 ActionGenerator；提供构造/析构与重写的 generate()）。
 *关键设计点：generate() 依据本地 WorldModel（current_wm，来自本机感知）推演场上信息
 *           来生成直接传球候选，严禁使用全局球/世界模型单例；具体逻辑见 .cpp。
 */

/////////////////////////////////////////////////////////////////////

#ifndef ACTGEN_DIRECT_PASS_H
#define ACTGEN_DIRECT_PASS_H

#include "action_generator.h"

#include <vector>

// ! DirectPass action generator: generate direct pass candidates while in possession
// 中文：! 直接传球（DirectPass）动作生成器：生成持球状态下的直接出球候选
class ActGen_DirectPass
    : public ActionGenerator {

public:
    // ! Default constructor
    // 中文：! 默认构造函数
    ActGen_DirectPass();

    virtual
    // ! Virtual destructor
    // 中文：! 虚析构函数
    ~ActGen_DirectPass();

    virtual
    // ! generate direct pass candidates from local current_wm and predicted state, append to result
    // 中文：! 依据本地 current_wm 与当前预测状态 state，生成直接传球候选并追加到 result
    void generate( std::vector< ActionStatePair > * result,
                   const PredictState & state,
                   const rcsc::WorldModel & current_wm,
                   const std::vector< ActionStatePair > & path ) const;
};

#endif
