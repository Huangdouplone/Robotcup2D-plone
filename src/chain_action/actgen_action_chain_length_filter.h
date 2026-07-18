// -*-c++-*-

/*
 *Copyright:

 Copyright (C) Hiroki SHIMORA, Hidehisa AKIYAMA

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
 *本文件作用：定义三个"动作链长度过滤器"装饰类，它们各自包裹一个内部 ActionGenerator，
 *           仅当当前动作链 path 长度满足阈值条件时才把 generate() 转发给内部生成器，
 *           从而限制动作链搜索的深度与范围。
 *所属子系统：chain_action 动作链决策系统（动作生成器接口层）。
 *关键类：
 *  - ActGen_MaxActionChainLengthFilter：当 path 长度 < 最大值时才生成（限制最大链长）。
 *  - ActGen_MinActionChainLengthFilter：当 path 长度+1 >= 最小值时才生成（限制最小链长）。
 *  - ActGen_RangeActionChainLengthFilter：在 [min, max) 范围内才生成；MAX=-1 表示无上限。
 *关键设计点：
 *  - 以组合/装饰模式复用内部生成器（M_generator）。
 *  - generate() 以本地 WorldModel（current_wm，来自本机感知）为信息源，严禁使用全局单例。
 */

/////////////////////////////////////////////////////////////////////

#ifndef ACTGEN_ACTION_CHAIN_LENGTH_FILTER_H
#define ACTGEN_ACTION_CHAIN_LENGTH_FILTER_H

#include "action_generator.h"

#include <boost/scoped_ptr.hpp>

#include <vector>

// ! max action-chain length filter: forward generation only when current chain length < threshold
// 中文：! 最大动作链长度过滤器：当前链长小于阈值时才转发生成
class ActGen_MaxActionChainLengthFilter
    : public ActionGenerator {
private:
    const ActionGenerator::ConstPtr M_generator;
    //!< !< wrapped internal generator
    //!< 中文：被包裹的内部生成器
    const unsigned int M_max_threshold_length;
    //!< !< max chain length threshold
    //!< 中文：最大链长阈值

public:
    ActGen_MaxActionChainLengthFilter( const ActionGenerator * generator,
                                       unsigned int max_threshold_length )
        : M_generator( generator )
        , M_max_threshold_length( max_threshold_length )
      { }

    // ! when path length < threshold, delegate to inner generator for candidate action-state pairs
    // 中文：! 当 path 长度小于阈值时，委托内部生成器生成候选动作-状态对
    void generate( std::vector< ActionStatePair > * result,
                   const PredictState & state,
                   const rcsc::WorldModel & current_wm,
                   const std::vector< ActionStatePair > & path ) const
      {
          if ( path.size() < M_max_threshold_length )
          {
              M_generator->generate( result, state, current_wm, path );
          }
      }
};

// ! min action-chain length filter: forward generation only when current chain length+1 >= threshold
// 中文：! 最小动作链长度过滤器：当前链长+1 不小于阈值时才转发生成
class ActGen_MinActionChainLengthFilter
    : public ActionGenerator {
private:
    const ActionGenerator::ConstPtr M_generator;
    //!< !< wrapped internal generator
    //!< 中文：被包裹的内部生成器
    const unsigned int M_min_threshold_length;
    //!< !< min chain length threshold
    //!< 中文：最小链长阈值

public:
    ActGen_MinActionChainLengthFilter( const ActionGenerator * generator,
                                       unsigned int min_threshold_length )
        : M_generator( generator )
        , M_min_threshold_length( min_threshold_length )
      { }

    // ! when path length+1 >= threshold, delegate to inner generator for candidate action-state pairs
    // 中文：! 当 path 长度+1 不小于阈值时，委托内部生成器生成候选动作-状态对
    void generate( std::vector< ActionStatePair > * result,
                   const PredictState & state,
                   const rcsc::WorldModel & current_wm,
                   const std::vector< ActionStatePair > & path ) const
      {
          if ( path.size() + 1 >= M_min_threshold_length )
          {
              M_generator->generate( result, state, current_wm, path );
          }
      }
};


// ! action-chain length range filter: forward generation only when chain length in [min, max) (MAX=-1 means no upper bound)
// 中文：! 动作链长度区间过滤器：链长落在 [min, max) 范围内时才转发生成（MAX=-1 表示无上限）
class ActGen_RangeActionChainLengthFilter
    : public ActionGenerator {
public:
    static const int MIN = 1;
    //!< !< Default min interval length
    //!< 中文：区间最小长度默认值
    static const int MAX = -1;
    //!< !< Default max interval length (-1 = no upper limit)
    //!< 中文：区间最大长度默认值（-1 表示不限制上限）

private:
    const ActionGenerator::ConstPtr M_generator;
    //!< !< wrapped internal generator
    //!< 中文：被包裹的内部生成器

    const int M_min_threshold_length;
    //!< !< min chain length threshold
    //!< 中文：最小链长阈值
    const int M_max_threshold_length;
    //!< !< max chain length threshold
    //!< 中文：最大链长阈值

public:
    ActGen_RangeActionChainLengthFilter( const ActionGenerator * generator,
                                         unsigned int min_threshold_length,
                                         unsigned int max_threshold_length )
        : M_generator( generator )
        , M_min_threshold_length( min_threshold_length )
        , M_max_threshold_length( max_threshold_length )
      { }

    // ! when chain length is in [min, max), delegate to inner generator for candidate action-state pairs
    // 中文：! 当链长落在区间 [min, max) 内时，委托内部生成器生成候选动作-状态对
    void generate( std::vector< ActionStatePair > * result,
                   const PredictState & state,
                   const rcsc::WorldModel & current_wm,
                   const std::vector< ActionStatePair > & path ) const
      {
          if ( ( M_max_threshold_length == MAX
                 || static_cast< int >( path.size() ) < M_max_threshold_length )
               && ( static_cast< int >( path.size() + 1 ) >= M_min_threshold_length ) )
          {
              M_generator->generate( result, state, current_wm, path );
          }
      }
};

#endif
