// -*-c++-*-

/*!
  \file action_generator.h
  \brief abstract action generator Header File
*/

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
 *本文件作用：定义动作链（chain_action）系统中"动作生成器"的抽象接口，用于生成
 *           "动作-状态对（ActionStatePair）"序列，供动作链搜索与评价使用。
 *所属子系统：chain_action 动作链决策系统（底层动作生成接口层）。
 *关键类：
 *  - ActionGenerator：抽象基类，定义纯虚函数 generate()，由具体生成器（如各类
 *    *_generator）实现，从当前预测状态推演出候选的下一步动作-状态对。
 *  - CompositeActionGenerator：组合模式实现，聚合多个 ActionGenerator，按序调用
 *    它们的 generate()，把多个候选动作源合并到一起。
 *关键设计点：
 *  - generate(result, state, wm, path) 以本地 WorldModel（wm，来自本机感知，
 *    严禁使用 Ball::i()/WorldModel::i() 等全局单例）为初始状态，以 PredictState
 *    为当前推演状态，以 path 为从初始到当前状态已走过的动作链；新生成的对追加到 result。
 *  - 使用 boost::shared_ptr 管理生成器生命周期。
 */

/////////////////////////////////////////////////////////////////////

#ifndef ACTION_GENERATOR_H
#define ACTION_GENERATOR_H

#include <boost/shared_ptr.hpp>

#include <vector>

class ActionStatePair;
class PredictState;
namespace rcsc {
class WorldModel;
}

/*!
  \class ActionGenerator
  \brief 抽象类：用于生成动作-状态对（action-state pair）的序列（动作链）
*/
class ActionGenerator {
public:

    typedef boost::shared_ptr< ActionGenerator > Ptr;
    typedef boost::shared_ptr< const ActionGenerator > ConstPtr;

private:

    // Unused (copy construction disabled to avoid semantic ambiguity)
    // 中文：未使用（禁用拷贝构造，避免语义歧义）
    ActionGenerator( const ActionGenerator & );
    ActionGenerator & operator=( const ActionGenerator & );

public:

    ActionGenerator()
      { }

    virtual
    ~ActionGenerator()
      { }

    /*!
  \brief 生成动作-状态对的链式序列
  \param result 用于存放生成结果的容器变量（追加新生成的 action-state pair）
  \param state 用于生成新动作-状态对的"上一个"状态（当前推演状态）
  \param wm 作为初始状态的当前世界模型（来自本地感知）
  \param path 从初始状态到上一个状态的动作-状态对链（已走过的路径）
 */
    virtual
    void generate( std::vector< ActionStatePair > * result,
                   const PredictState & state,
                   const rcsc::WorldModel & wm,
                   const std::vector< ActionStatePair > & path ) const = 0;
};




/*!
  \class CompositeActionGenerator
  \brief 以组合（Composite）模式组织多个 ActionGenerator 的类
 */
class CompositeActionGenerator
    : public ActionGenerator {
private:
    // ! Generator container (holds smart pointers to several ActionGenerators)
    // 中文：! 生成器容器（保存若干 ActionGenerator 的智能指针）
    std::vector< ConstPtr > M_generators;

public:


    void addGenerator( const ActionGenerator * g )
      {
          if ( g )
          {
              M_generators.push_back( ConstPtr( g ) );
          }
      }


    void generate( std::vector< ActionStatePair > * result,
                   const PredictState & state,
                   const rcsc::WorldModel & wm,
                   const std::vector< ActionStatePair > & path ) const
      {
          for ( std::vector< ConstPtr >::const_iterator g = M_generators.begin();
                g != M_generators.end();
                ++g )
          {
              (*g)->generate( result, state, wm, path );
          }
      }
};

#endif
