// -*-c++-*-

/*
 *Copyright:

 Copyright (C) Hidehisa AKIYAMA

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
 * 文件：sample_player.h
 * 作用：声明 SamplePlayer 类，即本队每一位球员在仿真服务器中的“大脑”智能体。
 * 所属子系统：球员决策主循环（继承自 rcsc::PlayerAgent 的 agent 层）。
 * 关键类/接口：
 *   - SamplePlayer：球员智能体，封装初始化、每周期主决策、通信决策，
 *     以及服务器/球员参数回调与预处理、射门、强制踢球、接传球意图处理。
 *   - 关键成员：M_communication（通信规划器指针）、M_field_evaluator（态势评估器）、
 *     M_action_generator（动作生成器）。
 * 关键设计点：
 *   - 去中心化架构：球员只通过本地 WorldModel（world()）获取场上信息，绝不依赖
 *     任何“全知”全局单例（如 Ball::i()、WorldModel::i()、Self::i()）。
 *   - 决策五层的总入口：actionImpl() 每周期被调用，负责更新阵型/分析器、创建并执行
 *     战术角色（SoccerRole），具体行为由 bhv_* / Body_* 等下层实现。
 *   - 仅允许使用的全局只读单例：ServerParam::i()、Strategy::i()、PlayerParam::i()、
 *     PlayerTypeSet::i()、ActionChainHolder::i()。
 */

/////////////////////////////////////////////////////////////////////

#ifndef SAMPLE_PLAYER_H
#define SAMPLE_PLAYER_H

#include "action_generator.h"
#include "field_evaluator.h"
#include "communication.h"

#include <rcsc/player/player_agent.h>
#include <vector>

class SamplePlayer
    : public rcsc::PlayerAgent {
private:

    Communication::Ptr M_communication;

    FieldEvaluator::ConstPtr M_field_evaluator;
    ActionGenerator::ConstPtr M_action_generator;

public:

    SamplePlayer();

    virtual
    ~SamplePlayer();

protected:

    /*!
      初始化实现（可重写）。
      注意：重写时必须在此方法内调用 PlayerAgent::initImpl()，
            以完成基类所需的客户端 / WorldModel 等初始化。
    */
    virtual
    bool initImpl( rcsc::CmdLineParser & cmd_parser );

    // ! main decision function (called every simulation cycle)
    // 中文：! 主决策函数（每个仿真周期被调用）
    virtual
    void actionImpl();

    // ! Communication decision function (called each simulation cycle to decide the say message)
    // 中文：! 通信决策函数（每个仿真周期被调用，决定要发送的 say 消息）
    virtual
    void communicationImpl();

    virtual
    void handleActionStart();
    virtual
    void handleActionEnd();

    virtual
    void handleServerParam();
    virtual
    void handlePlayerParam();
    virtual
    void handlePlayerType();

    // Create and return the field evaluator used by our team (SampleFieldEvaluator).
    // 中文：创建并返回本队使用的态势评估器（SampleFieldEvaluator）。
    virtual
    FieldEvaluator::ConstPtr createFieldEvaluator() const;

    // Create and return the action generator used by our team (CompositeActionGenerator and its sub-generators).
    // 中文：创建并返回本队使用的动作生成器（CompositeActionGenerator 及其各子生成器）。
    virtual
    ActionGenerator::ConstPtr createActionGenerator() const;

private:

    // Preprocessing before main decision each cycle: handle tackle-freeze, repositioning before kickoff, localization error,
    // 中文：每周期主决策前的预处理：处理被铲冻结、开球前归位、定位误差、
    // Find ball, shoot chance, pass-receive messages, queue intents, simultaneous kicks, etc.
    // 中文：找球、射门机会、接传球消息、队列意图、同时踢球等特殊情况。
    bool doPreprocess();
    // Execute shoot after strict check (only when can directly kick and has a shooting opportunity).
    // 中文：严格检查后执行射门（仅在可直接踢球且有射门机会时）。
    bool doShoot();
    // Handle 'simultaneous kick': when kickable at the same time as an opponent, force the ball toward the opponent goal.
    // 中文：处理“同时踢球”：与对手同时可踢球时强制把球踢向对方球门方向。
    bool doForceKick();
    // Handle receive / block / intercept decisions after hearing a teammate's pass message.
    // 中文：处理听到队友传球消息后的接球 / 卡位 / 截球决策。
    bool doHeardPassReceive();

public:
    // Return currently used situation evaluator (FieldEvaluator).
    // 中文：返回当前使用的态势评估器（FieldEvaluator）。
    virtual
    FieldEvaluator::ConstPtr getFieldEvaluator() const;
};

#endif
