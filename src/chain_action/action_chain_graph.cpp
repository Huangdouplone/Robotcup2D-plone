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
 * 文件：action_chain_graph.cpp
 * 所属子系统：chain_action（动作链决策系统）的核心 —— 动作链图/搜索
 * 作用：实现 ActionChainGraph，负责"在预测状态下枚举候选动作、递归/最佳优先
 *       搜索若干步后的比赛状态，并用 FieldEvaluator 打分，找出最优动作链"。
 *       它是 chain_action 系统的搜索与评估引擎。
 * 关键类/函数：
 *   - ActionChainGraph：持有 evaluator 与 action generator，提供 calculate 入口
 *   - doSearch：深度优先递归搜索（历史实现，已被最佳优先搜索取代）
 *   - calculateResultBestFirstSearch：基于优先队列的最佳优先搜索（主搜索）
 * 关键设计点：
 *   - 去中心化：所有状态来自本地 wm 构造的 PredictState，不依赖全局单例。
 *   - 静态成员 S_current_holder_role / S_teammate_roles 由 Holder 在每周期搜索
 *     前填入战术角色，供评估函数做"角色感知"打分（单线程安全）。
 *   - 当无任何候选/结果时，回退为"原地护球(defaultHold)"动作，保证总有决策。
 *   - 受 max_chain_length 与 max_evaluate_limit 限制搜索规模。
 */

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "action_chain_graph.h"

#include "hold_ball.h"

#include "../fm_through_diag.h" // S9-4: selection probe (macro-gated, no-op when off)

#include <rcsc/player/player_agent.h>
#include <rcsc/common/server_param.h>
#include <rcsc/common/logger.h>
#include <rcsc/time/timer.h>

#include <string>
#include <sstream>
#include <queue>
#include <utility>
#include <limits>
#include <cstdio>
#include <cmath>

#define DEBUG_PROFILE
// #define ACTION_CHAIN_DEBUG
// #define DEBUG_PAINT_EVALUATED_POINTS

//#define ACTION_CHAIN_LOAD_DEBUG
//#define DEBUG_COMPARE_SEARCH_TYPES

#ifdef ACTION_CHAIN_LOAD_DEBUG
#include <iostream>
#endif

using namespace rcsc;

const size_t ActionChainGraph::DEFAULT_MAX_CHAIN_LENGTH = 4;
const size_t ActionChainGraph::DEFAULT_MAX_EVALUATE_LIMIT = 500;

std::vector< std::pair< Vector2D, double > > ActionChainGraph::S_evaluated_points;

// Initialize static "ball holder role" to NONE. This value is set by ActionChainGraph before each search
// 中文：将静态"持球者角色"初始化为 NONE。该值在每次搜索前由 ActionChainGraph
// Set in constructor and read by evaluator (SampleFieldEvaluator) for role perception scoring.
// 中文：构造函数设置，并被评估函数(SampleFieldEvaluator)读取，用于角色感知打分。
TacticalRole ActionChainGraph::S_current_holder_role = TACTICAL_NONE;

// Initialize teammate role array (index 0 unused, 1-11 map to each unum).
// 中文：初始化队友角色数组（下标 0 未用，1-11 对应各号码）。
// Filled by ActionChainHolder::update() before constructing the action chain.
// 中文：在构造动作链之前由 ActionChainHolder::update() 填充。
TacticalRole ActionChainGraph::S_teammate_roles[12] = {
    TACTICAL_NONE, TACTICAL_NONE, TACTICAL_NONE, TACTICAL_NONE,
    TACTICAL_NONE, TACTICAL_NONE, TACTICAL_NONE, TACTICAL_NONE,
    TACTICAL_NONE, TACTICAL_NONE, TACTICAL_NONE, TACTICAL_NONE
};


namespace {

const double HEAT_COLOR_SCALE = 128.0;
const double HEAT_COLOR_PERIOD = 2.0 * M_PI;

inline
int
heat_color( const double & x )
{
    //return std::floor( ( std::cos( x ) + 1.0 ) * HEAT_COLOR_SCALE );
    return static_cast< int >( std::floor( ( std::cos( x ) + 1.0 ) * HEAT_COLOR_SCALE ) );
}

inline
void
debug_paint_evaluate_color( const Vector2D & pos,
                            const double & value,
                            const double & min,
                            const double & max )
{
    double position = ( value - min ) / ( max - min );
    if ( position < 0.0 ) position = -position;
    if ( position > 2.0 ) position = std::fmod( position, 2.0 );
    if ( position > 1.0 ) position = 1.0 - ( position - 1.0 );

    double shift = 0.5 * position + 1.7 * ( 1.0 - position );
    double x = shift + position * HEAT_COLOR_PERIOD;

    int r = heat_color( x );
    int g = heat_color( x + M_PI*0.5 );
    int b = heat_color( x + M_PI );

    // dlog.addText( Logger::ACTION_CHAIN,
    //               "(paint) (%.2f %.2f) eval=%f -> %d %d %d",
    //               pos.x, pos.y, value, r, g, b );
    char str[16];
    snprintf( str, 16, "%lf", value );
    dlog.addMessage( Logger::ACTION_CHAIN,
                     pos, str, "#ffffff" );
    dlog.addRect( Logger::ACTION_CHAIN,
                  pos.x - 0.1, pos.y - 0.1, 0.2, 0.2,
                  r, g, b, true );
}

}


/*-------------------------------------------------------------------*/
/*!
 * 构造函数：构造一个动作链图。
 * 参数：
 *   evaluator           - 场地评估器（用于给每条动作链打分）
 *   generator           - 候选动作生成器（用于枚举每步候选）
 *   max_chain_length    - 动作链最大长度（步数）
 *   max_evaluate_limit  - 最大评估次数上限（-1 表示不限制）
 *   holder_role         - 当前持球者的战术角色（用于角色感知评估）
 * 说明：会把 holder_role 写入静态成员 S_current_holder_role 供评估函数使用。
 */
ActionChainGraph::ActionChainGraph( const FieldEvaluator::ConstPtr & evaluator,
                                    const ActionGenerator::ConstPtr & generator,
                                    unsigned long max_chain_length,
                                    long max_evaluate_limit,
                                    TacticalRole holder_role )
    : M_evaluator( evaluator ),
      M_action_generator( generator ),
      M_chain_count( 0 ),
      M_best_chain_count( 0 ),
      M_max_chain_length( max_chain_length ),
      M_max_evaluate_limit( max_evaluate_limit ),
      M_holder_role( holder_role ),
      M_result(),
      M_best_evaluation( -std::numeric_limits< double >::max() )
{
    // Set static ball-holder role for evaluator to read. Single-threaded RoboCup agent makes this safe.
    // 中文：设置静态持球者角色，供评估函数读取。RoboCup 智能体为单线程，故这样用安全。
    S_current_holder_role = M_holder_role;

#ifdef DEBUG_PAINT_EVALUATED_POINTS
    S_evaluated_points.clear();
    S_evaluated_points.reserve( DEFAULT_MAX_EVALUATE_LIMIT + 1 );
#endif
}

/*-------------------------------------------------------------------*/
/*!
 * 功能：执行动作链搜索并得出最优结果（对外主入口之一）。
 * 参数：wm - 本地世界模型
 * 关键步骤：
 *   1) 调用 calculateResultBestFirstSearch 进行最佳优先搜索，统计评估次数。
 *   2) 若结果为空（无可行动作链），则回退为"原地护球(defaultHold)"作为默认动作。
 *   3) 输出最优动作链日志与性能(profile)信息。
 */
void
ActionChainGraph::calculateResult( const WorldModel & wm )
{
    debugPrintCurrentState( wm );

#if (defined DEBUG_PROFILE) || (defined ACTION_CHAIN_LOAD_DEBUG)
    Timer timer;
#endif

    unsigned long n_evaluated = 0;
    M_chain_count = 0;
    M_best_chain_count = 0;

    //
    // Use best-first search to find optimal action chain
    // 中文：采用最佳优先搜索（best first）寻找最优动作链
    //
    calculateResultBestFirstSearch( wm, &n_evaluated );

    // S9-4 selection probe: if the best chain's first action is a Pass whose
    // target point coincides with a receive point accepted by the through
    // generator this cycle, count one hit. Placed BEFORE the empty-result
    // fallback so the default hold action can never be counted.
    // 中文：S9-4 选择层探针：最优链首动作若是 Pass 且目标点与本周期直塞生成器
    //       接受的接球点重合，则计一次命中。置于空结果回退之前，护球兜底不会误计。
    if ( ! M_result.empty()
         && M_result.front().actionPtr() )
    {
        FM_TD_NOTE_BEST_CHAIN( M_result.front().actionPtr()->targetPoint(),
                               ( CooperativeAction::Pass
                                 == M_result.front().actionPtr()->category() ),
                               wm.time().cycle() );
    }

    if ( M_result.empty() )
    {
        const PredictState current_state( wm );

        PredictState::ConstPtr result_state( new PredictState( current_state, 1 ) );
        CooperativeAction::Ptr action( new HoldBall( wm.self().unum(),
                                                     wm.ball().pos(),
                                                     1,
                                                     "defaultHold" ) );
        action->setFinalAction( true );

        M_result.push_back( ActionStatePair( action, result_state ) );
    }

    write_chain_log( ">>>>> best chain: ",
                     wm,
                     M_best_chain_count,
                     M_result,
                     M_best_evaluation );

#if (defined DEBUG_PROFILE) || (defined ACTION_CHAIN_LOAD_DEBUG)
    const double msec = timer.elapsedReal();
#ifdef DEBUG_PROFILE
    dlog.addText( Logger::ACTION_CHAIN,
                  __FILE__": PROFILE size=%d elapsed %f [ms]",
                  M_chain_count,
                  msec );
#endif
#ifdef ACTION_CHAIN_LOAD_DEBUG
    std::fprintf( stderr,
                  "# recursive search: %2d [%ld] % 10lf msec, n=%4lu, average=% 10lf\n",
                  wm.self().unum(),
                  wm.time().cycle(),
                  msec,
                  n_evaluated,
                  ( n_evaluated == 0 ? 0.0 : msec / n_evaluated ) );
#endif
#endif

#ifdef DEBUG_PAINT_EVALUATED_POINTS
    if ( ! S_evaluated_points.empty() )
    {
        double min_eval = +std::numeric_limits< double >::max();
        double max_eval = -std::numeric_limits< double >::max();
        const std::vector< std::pair< Vector2D, double > >::const_iterator end = S_evaluated_points.end();
        for ( std::vector< std::pair< Vector2D, double > >::const_iterator it = S_evaluated_points.begin();
              it != end;
              ++it )
        {
            if ( min_eval > it->second ) min_eval = it->second;
            if ( max_eval < it->second ) max_eval = it->second;
        }

        if ( std::fabs( min_eval - max_eval ) < 1.0e-5 )
        {
            max_eval = min_eval + 1.0e-5;
        }

        for ( std::vector< std::pair< Vector2D, double > >::const_iterator it = S_evaluated_points.begin();
              it != end;
              ++it )
        {
            debug_paint_evaluate_color( it->first, it->second, min_eval, max_eval );
        }
    }
#endif
}

/*-------------------------------------------------------------------*/
/*!
 * 功能：执行传统的递归链式搜索（现已较少使用，保留作为备选/调试）。
 * 参数：
 *   wm           - 本地世界模型
 *   n_evaluated  - 评估次数计数器（输出）
 * 说明：从当前状态出发，用 doSearch 递归展开候选，记录最优评估值到
 *       M_best_evaluation。
 */
void
ActionChainGraph::calculateResultChain( const WorldModel & wm,
                                        unsigned long * n_evaluated )
{
    M_result.clear();
    M_best_evaluation = -std::numeric_limits< double >::max();

    const PredictState current_state( wm );

    std::vector< ActionStatePair > empty_path;
    double evaluation;

    doSearch( wm, current_state, empty_path,
              &M_result, &evaluation, n_evaluated,
              M_max_chain_length,
              M_max_evaluate_limit );

    M_best_evaluation = evaluation;
}

/*-------------------------------------------------------------------*/
/*!
 * 功能：深度优先递归搜索动作链（历史实现）。
 * 参数：
 *   wm                  - 本地世界模型
 *   state               - 当前预测状态
 *   path                - 已展开的动作链路径
 *   result              - 返回的最优路径（输出）
 *   result_evaluation   - 返回的最优评估值（输出）
 *   n_evaluated         - 评估次数计数器
 *   max_chain_length    - 链长上限
 *   max_evaluate_limit  - 评估次数上限
 * 返回：true 表示搜索有效。
 * 关键步骤：检查链长与评估上限；用 evaluator 评当前状态；枚举候选并递归，
 *           取评估最高者作为 best_path。
 */
bool
ActionChainGraph::doSearch( const WorldModel & wm,
                            const PredictState & state,
                            const std::vector< ActionStatePair > & path,
                            std::vector< ActionStatePair > * result,
                            double * result_evaluation,
                            unsigned long * n_evaluated,
                            unsigned long max_chain_length,
                            long max_evaluate_limit )
{
    if ( path.size() > max_chain_length )
    {
        return false;
    }


    //
    // Check evaluation count limit
    // 中文：检查评估次数上限
    //
    if ( max_evaluate_limit != -1
         && *n_evaluated >= static_cast< unsigned int >( max_evaluate_limit ) )
    {
        dlog.addText( Logger::ACTION_CHAIN,
                      "cut by max evaluate limit %d", *n_evaluated );
#if 0
#if defined( ACTION_CHAIN_DEBUG ) || defined( ACTION_CHAIN_LOAD_DEBUG )
        std::cerr << "Max evaluate limit " << max_evaluate_limit
                  << " exceeded" << std::endl;
#endif
#endif
        return false;
    }


    //
    // Evaluate current state
    // 中文：评估当前状态
    //
    std::vector< ActionStatePair > best_path = path;
    double max_ev = (*M_evaluator)( state, path );
#ifdef DO_MONTECARLO_SEARCH
    double eval_sum = 0;
    long n_eval = 0;
#endif

    ++M_chain_count;
#ifdef ACTION_CHAIN_DEBUG
    write_chain_log( wm, M_chain_count, path, max_ev );
#endif
#ifdef DEBUG_PAINT_EVALUATED_POINTS
    S_evaluated_points.push_back( std::pair< Vector2D, double >( state.ball().pos(), max_ev ) );
#endif
    ++ (*n_evaluated);


    //
    // Generate candidate actions (only when path empty, or last step not a final action)
    // 中文：生成候选动作（仅在路径为空，或上一步非最终动作时）
    //
    std::vector< ActionStatePair > candidates;
    if ( path.empty()
         || ! ( *( path.rbegin() ) ).action().isFinalAction() )
    {
        M_action_generator->generate( &candidates, state, wm, path );
    }


    //
    // Test each candidate action one by one
    // 中文：逐一测试每个候选动作
    //
    for ( std::vector< ActionStatePair >::const_iterator it = candidates.begin();
          it != candidates.end();
          ++it )
    {
        std::vector< ActionStatePair > new_path = path;
        std::vector< ActionStatePair > candidate_result;

        new_path.push_back( *it );

        double ev;
        const bool exist = doSearch( wm,
                                     (*it).state(),
                                     new_path,
                                     &candidate_result,
                                     &ev,
                                     n_evaluated,
                                     max_chain_length,
                                     max_evaluate_limit );
        if ( ! exist )
        {
            continue;
        }
#ifdef ACTION_CHAIN_DEBUG
        write_chain_log( wm, M_chain_count, candidate_result, ev );
#endif
#ifdef DEBUG_PAINT_EVALUATED_POINTS
        S_evaluated_points.push_back( std::pair< Vector2D, double >( it->state().ball().pos(), ev ) );
#endif
        if ( ev > max_ev )
        {
            max_ev = ev;
            best_path = candidate_result;
        }

#ifdef DO_MONTECARLO_SEARCH
        eval_sum += ev;
        ++n_eval;
#endif
    }

    *result = best_path;
#ifdef DO_MONTECARLO_SEARCH
    if ( n_eval == 0 )
    {
        *result_evaluation = max_ev;
    }
    else
    {
        *result_evaluation = eval_sum / n_eval;
    }
#else
    *result_evaluation = max_ev;
#endif

    return true;
}

// Priority-queue comparator: highest-evaluated chain at front (max-heap) for value-ordered expansion.
// 中文：优先队列比较器：使评估值最大的动作链位于队首（最大堆），从而实现按估值优先展开。
class ChainComparator
{
public:
    bool operator()( const std::pair< std::vector< ActionStatePair >,
                     double > & a,
                     const std::pair< std::vector< ActionStatePair >,
                     double > & b )
      {
          return ( a.second < b.second );
      }
};

/*-------------------------------------------------------------------*/
/*!
 * 功能：基于优先队列的最佳优先搜索（Best-First Search），是本系统的主搜索算法。
 * 参数：
 *   wm           - 本地世界模型
 *   n_evaluated  - 评估次数计数器（输出）
 * 关键步骤：
 *   1) 以当前状态为起点入队，记录初始评估值。
 *   2) 主循环不断从队首取出估值最高的动作链（series）。
 *   3) 取该链末端对应的预测状态，生成后续候选动作。
 *   4) 对每个候选评估打分：若更优则更新最优结果 M_result；
 *      再把候选链入队，直到超过评估上限或队列空。
 *   该算法能在有限评估次数内优先探索更有希望的分支。
 */
void
ActionChainGraph::calculateResultBestFirstSearch( const WorldModel & wm,
                                                  unsigned long * n_evaluated )

{
    //
    // Initialize
    // 中文：初始化
    //
    M_result.clear();
    M_best_evaluation = -std::numeric_limits< double >::max();
    *(n_evaluated) = 0;



    //
    // Create priority queue
    // 中文：创建优先队列
    //
    std::priority_queue< std::pair< std::vector< ActionStatePair >, double >,
        std::vector< std::pair< std::vector< ActionStatePair >, double > >,
        ChainComparator > queue;


    //
    // Evaluate current (initial) state
    // 中文：评估当前（初始）状态
    //
    const PredictState current_state( wm );
    const std::vector< ActionStatePair > empty_path;
    const double current_evaluation = (*M_evaluator)( current_state, empty_path );
    ++M_chain_count;
    ++(*n_evaluated);
#ifdef ACTION_CHAIN_DEBUG
    write_chain_log( wm, M_chain_count, empty_path, current_evaluation );
#endif
#ifdef DEBUG_PAINT_EVALUATED_POINTS
    S_evaluated_points.push_back( std::pair< Vector2D, double >
                                  ( current_state.ball().pos(), current_evaluation ) );
#endif
    M_result = empty_path;
    M_best_evaluation = current_evaluation;

    queue.push( std::pair< std::vector< ActionStatePair >, double >
                ( empty_path, current_evaluation ) );


    //
    // Main loop
    // 中文：主循环
    //
    for(;;)
    {
        //
        // Retrieve the highest-valued action chain
        // 中文：取出估值最高的动作链
        //
        if ( queue.empty() )
        {
            break;
        }

        std::vector< ActionStatePair > series = queue.top().first;
        queue.pop();


        //
        // Get the predicted state for this action chain
        // 中文：取该动作链对应的预测状态
        //
        const PredictState * state;
        if ( series.empty() )
        {
            state = &current_state;
        }
        else
        {
            state = &((*(series.rbegin())).state());
        }


        //
        // Generate subsequent action candidates (when below chain length limit and last step not final action)
        // 中文：生成后续动作候选（未达链长上限且上一步非最终动作时）
        //
        std::vector< ActionStatePair > candidates;
        if ( series.size() < M_max_chain_length
             && ( series.empty()
                  || ! ( *( series.rbegin() ) ).action().isFinalAction() ) )
        {
            M_action_generator->generate( &candidates, *state, wm, series );
#ifdef ACTION_CHAIN_DEBUG
            dlog.addText( Logger::ACTION_CHAIN,
                          ">>>> generate (%s[%d]) candidate_size=%d <<<<<",
                          ( series.empty() ? "empty" : series.rbegin()->action().description() ),
                          ( series.empty() ? -1 : series.rbegin()->action().index() ),
                          candidates.size() );
#endif
        }


        //
        // Evaluate each candidate and push candidate chain into priority queue
        // 中文：评估每个候选，并将候选链压入优先队列
        //
        for ( std::vector< ActionStatePair >::const_iterator it = candidates.begin();
              it != candidates.end();
              ++ it )
        {
            ++M_chain_count;
            std::vector< ActionStatePair > candidate_series = series;
            candidate_series.push_back( *it );

            double ev = (*M_evaluator)( (*it).state(), candidate_series );
            ++(*n_evaluated);
#ifdef ACTION_CHAIN_DEBUG
            write_chain_log( wm, M_chain_count, candidate_series, ev );
#endif
#ifdef DEBUG_PAINT_EVALUATED_POINTS
            S_evaluated_points.push_back( std::pair< Vector2D, double >
                                          ( it->state().ball().pos(), ev ) );
#endif

            if ( ev > M_best_evaluation )
            {
#ifdef ACTION_CHAIN_DEBUG
                dlog.addText( Logger::ACTION_CHAIN,
                              "<<<< update best result." );
#endif
                M_best_chain_count = M_chain_count;
                M_best_evaluation = ev;
                M_result = candidate_series;
            }

            if ( M_max_evaluate_limit != -1
                 && *n_evaluated >= static_cast< unsigned int >( M_max_evaluate_limit ) )
            {
#ifdef ACTION_CHAIN_DEBUG
                dlog.addText( Logger::ACTION_CHAIN,
                              "***** over max evaluation count *****" );
#endif
                return;
            }

            queue.push( std::pair< std::vector< ActionStatePair >, double >
                        ( candidate_series, ev ) );
        }
    }
}

/*-------------------------------------------------------------------*/
/*!
 * 功能：调试用 —— 打印当前世界模型中我方球员（self / 各队友）的可见状态。
 * 参数：wm - 本地世界模型（仅在开启 ACTION_CHAIN_DEBUG 时产生日志）。
 */
void
ActionChainGraph::debugPrintCurrentState( const WorldModel & wm )
{
#ifndef ACTION_CHAIN_DEBUG
    static_cast< void >( wm );
#else
    dlog.addText( Logger::ACTION_CHAIN, "=====" );

    for ( int n = 1; n <= ServerParam::i().maxPlayer(); ++n )
    {
        if ( n == wm.self().unum() )
        {
            dlog.addText( Logger::ACTION_CHAIN,
                          "n = %d, self", n );
        }
        else
        {
            const AbstractPlayerObject * t = wm.ourPlayer( n );

            if ( t )
            {
                dlog.addText( Logger::ACTION_CHAIN,
                              "n = %d, OK", n );
            }
            else
            {
                dlog.addText( Logger::ACTION_CHAIN,
                              "n = %d, null", n );
            }
        }
    }
    dlog.addText( Logger::ACTION_CHAIN, "=====" );


    AbstractPlayerCont::const_iterator end = wm.allTeammates().end();
    for ( AbstractPlayerCont::const_iterator it = wm.allTeammates().begin();
          it != end;
          ++it )
    {
        if ( (*it)->isSelf() )
        {
            dlog.addText( Logger::ACTION_CHAIN,
                          "teammate %d, self", (*it)->unum() );
        }
        else
        {
            dlog.addText( Logger::ACTION_CHAIN,
                          "teammate %d", (*it)->unum() );
        }
    }

    dlog.addText( Logger::ACTION_CHAIN, "=====" );
#endif
}

/*-------------------------------------------------------------------*/
/*!
 * 功能：调试用 —— 把整条动作链（hold/dribble/pass/shoot/move）以可视化线段与
 *       文字消息的形式发送给调试客户端，便于在监视器上观察决策结果。
 * 参数：
 *   agent - 球员智能体（提供调试客户端）
 *   path  - 已选定的动作链（一系列 ActionStatePair）
 */
void
ActionChainGraph::debug_send_chain( PlayerAgent * agent,
                                    const std::vector< ActionStatePair > & path )
{
    const double DIRECT_PASS_DIST = 3.0;

    const PredictState current_state( agent->world() );

    for ( size_t i = 0; i < path.size(); ++i )
    {
        std::string action_string = "?";
        std::string target_string = "";

        const CooperativeAction & action = path[i].action();
        const PredictState * s0;
        const PredictState * s1;

        if ( i == 0 )
        {
            s0 = &current_state;
            s1 = &(path[0].state());
        }
        else
        {
            s0 = &(path[i - 1].state());
            s1 = &(path[i].state());
        }


        switch( action.category() )
        {
        case CooperativeAction::Hold:
            {
                action_string = "hold";
                break;
            }

        case CooperativeAction::Dribble:
            {
                action_string = "dribble";

                agent->debugClient().addLine( s0->ball().pos(), s1->ball().pos() );
                break;
            }


        case CooperativeAction::Pass:
            {
                action_string = "pass";

                std::stringstream buf;
                buf << action.targetPlayerUnum();
                target_string = buf.str();

                if ( i == 0
                     && s0->ballHolderUnum() == agent->world().self().unum() )
                {
                    agent->debugClient().setTarget( action.targetPlayerUnum() );

                    if ( s0->ourPlayer( action.targetPlayerUnum() )->pos().dist( s1->ball().pos() )
                         > DIRECT_PASS_DIST )
                    {
                        agent->debugClient().addLine( s0->ball().pos(), s1->ball().pos() );
                    }
                }
                else
                {
                    agent->debugClient().addLine( s0->ball().pos(), s1->ball().pos() );
                }

                break;
            }

        case CooperativeAction::Shoot:
            {
                action_string = "shoot";

                agent->debugClient().addLine( s0->ball().pos(),
                                              Vector2D( ServerParam::i().pitchHalfLength(),
                                                        0.0 ) );

                break;
            }

        case CooperativeAction::Move:
            {
                action_string = "move";
                break;
            }
        default:
            {
                action_string = "?";

                break;
            }
        }

        if ( action.description() )
        {
            action_string += '|';
            action_string += action.description();
            if ( ! target_string.empty() )
            {
                action_string += ':';
                action_string += target_string;
            }
        }

        agent->debugClient().addMessage( "%s", action_string.c_str() );

        dlog.addText( Logger::ACTION_CHAIN,
                      "chain %d %s, time = %lu",
                      i, action_string.c_str(), s1->spendTime() );
    }
}

/*-------------------------------------------------------------------*/
/*!
 * 功能：调试用 —— 把动作链写入日志（带默认前缀的便捷重载）。
 * 参数：world/ count/ path/ eval —— 同下方完整版本。
 */
void
ActionChainGraph::write_chain_log( const WorldModel & world,
                                   const int count,
                                   const std::vector< ActionStatePair > & path,
                                   const double & eval )
{
    write_chain_log( "", world, count, path, eval );
}

/*-------------------------------------------------------------------*/
/*!
 * 功能：调试用 —— 把整条动作链（含每一步的动作类别、持球者、目标点、耗时）详细
 *       写入 ACTION_CHAIN 日志，便于离线分析搜索结果。
 * 参数：
 *   pre_log_message - 日志前缀文字（可空）
 *   world           - 本地世界模型（用于构造初始状态）
 *   count           - 链编号/计数
 *   path            - 动作链
 *   eval            - 该链的评估值
 */
void
ActionChainGraph::write_chain_log( const std::string & pre_log_message,
                                   const WorldModel & world,
                                   const int count,
                                   const std::vector< ActionStatePair > & path,
                                   const double & eval )
{
    if ( ! pre_log_message.empty() )
    {
        dlog.addText( Logger::ACTION_CHAIN, pre_log_message.c_str() );
    }

    dlog.addText( Logger::ACTION_CHAIN,
                  "%d: evaluation=%f",
                  count,
                  eval );

    const PredictState current_state( world );

    for ( size_t i = 0; i < path.size(); ++i )
    {
        const CooperativeAction & a = path[i].action();
        const PredictState * s0;
        const PredictState * s1;

        if ( i == 0 )
        {
            s0 = &current_state;
            s1 = &(path[0].state());
        }
        else
        {
            s0 = &(path[i - 1].state());
            s1 = &(path[i].state());
        }


        switch ( a.category() ) {
        case CooperativeAction::Hold:
            {
                dlog.addText( Logger::ACTION_CHAIN,
                              "__ %d: hold (%s) t=%d",
                              i, a.description(), s1->spendTime() );
                break;
            }

        case CooperativeAction::Dribble:
            {
                dlog.addText( Logger::ACTION_CHAIN,
                              "__ %d: dribble (%s[%d]) t=%d unum=%d target=(%.2f %.2f)",
                              i, a.description(), a.index(), s1->spendTime(),
                              s0->ballHolderUnum(),
                              a.targetPoint().x, a.targetPoint().y );
                break;
            }

        case CooperativeAction::Pass:
            {
                dlog.addText( Logger::ACTION_CHAIN,
                              "__ %d: pass (%s[%d]) t=%d from[%d](%.2f %.2f)-to[%d](%.2f %.2f)",
                              i, a.description(), a.index(), s1->spendTime(),
                              s0->ballHolderUnum(),
                              s0->ball().pos().x, s0->ball().pos().y,
                              s1->ballHolderUnum(),
                              a.targetPoint().x, a.targetPoint().y );
                break;
            }

        case CooperativeAction::Shoot:
            {
                dlog.addText( Logger::ACTION_CHAIN,
                              "__ %d: shoot (%s) t=%d unum=%d",
                              i, a.description(), s1->spendTime(),
                              s0->ballHolderUnum() );

                break;
            }

        case CooperativeAction::Move:
            {
                dlog.addText( Logger::ACTION_CHAIN,
                              "__ %d: move (%s)",
                              i, a.description(), s1->spendTime() );
                break;
            }

        default:
            {
                dlog.addText( Logger::ACTION_CHAIN,
                              "__ %d: ???? (%s)",
                              i, a.description(), s1->spendTime() );
                break;
            }
        }
    }
}
