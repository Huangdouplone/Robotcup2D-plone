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
 * 文件：sample_trainer.h
 * 作用：声明训练器（Trainer）运行模式的入口类 SampleTrainer。
 * 所属子系统：trainer 模式（备用/历史代码）。
 * 关键类/函数：SampleTrainer（继承 rcsc::TrainerAgent），提供
 *   initImpl()、actionImpl() 及若干训练示例方法。详见对应 .cpp。
 * 关键设计点：训练器属于被允许的全知实体，可通过 world() 获取全场信息。
 */

/////////////////////////////////////////////////////////////////////

#ifndef SAMPLE_TRAINER_H
#define SAMPLE_TRAINER_H

#include <rcsc/trainer/trainer_agent.h>

/*!
  \class SampleTrainer
  \brief 训练器（Trainer）运行模式的入口类。
 */
class SampleTrainer
    : public rcsc::TrainerAgent {
private:

public:

    /*!
      \brief 构造函数。
     */
    SampleTrainer();

    /*!
      \brief 析构函数。
     */
    virtual
    ~SampleTrainer();

protected:

    /*!
      \brief 可重写此方法进行初始化，但必须在其中调用 TrainerAgent::doInit()。
      \param cmd_parser 命令行参数解析器。
     */
    virtual
    bool initImpl( rcsc::CmdLineParser & cmd_parser );

    // ! main decision (called every training cycle)
    // 中文：! 主决策（每个训练周期调用）
    virtual
    void actionImpl();


private:

    void sampleAction();
    // Example: ball setup and intercept training
    // 中文：示例：摆球与截球训练
    void recoverForever();
    // Example: continuous stamina recovery
    // 中文：示例：持续恢复体能
    void doSubstitute();
    // Example: substitution / change player type
    // 中文：示例：换人/更换球员类型
    void doKeepaway();
    // Example: keepaway training
    // 中文：示例：keepaway 训练

};

#endif
