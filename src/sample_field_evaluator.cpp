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

// ============================================================
//  中文说明：本文件是「场域评估器」(Field Evaluator)
//  【作用】动作链 (ActionChain) 在搜索「下一脚该传/带/射」时，
//          会对每个「预测状态」(PredictState) 打分，分高者优先执行。
//  【评估维度】
//     ① 基础推进分  —— 球 x 越靠前(进攻方向)分越高
//     ② 射门/进对方球门 —— 重奖（鼓励终结）
//     ③ 支援结构分  —— 附近有「合适战术角色」的队友则加分
//     ④ 前向传球通道 —— 传球线路无对手封堵则加分
//     ⑤ 对手压迫惩罚 —— 持球者被多名对手包围则减分
//     ⑥ 战术角色偏好 —— 按持球者 TacticalRole 做倾向性加权
//  【设计要点】纯几何/角色启发式打分（非 ML）；
//          已针对「盲目回传」做前向加权修正；
//          已用 state.theirPlayers() 替代堆分配以优化性能。
// ============================================================

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "sample_field_evaluator.h"

#include "field_analyzer.h"
#include "simple_pass_checker.h"
#include "predict_state.h"
#include "action_chain_graph.h"

#include <rcsc/player/player_evaluator.h>
#include <rcsc/common/server_param.h>
#include <rcsc/common/logger.h>
#include <rcsc/math_util.h>

#include <iostream>
#include <algorithm>
#include <cmath>
#include <cfloat>

// #define DEBUG_PRINT

using namespace rcsc;

static const int VALID_PLAYER_THRESHOLD = 8;

/*-------------------------------------------------------------------*/
/*!
  \brief 静态函数：对单个「预测状态」打分（本评估器的核心算法）
  \note 由 operator() 调用，最终返回该状态的得分。
*/
static double evaluate_state( const PredictState & state );


/*-------------------------------------------------------------------*/
/*!
  \brief 构造函数（无需初始化成员，空实现）
*/
SampleFieldEvaluator::SampleFieldEvaluator()
{

}

/*-------------------------------------------------------------------*/
/*!
  \brief 析构函数（空实现）
*/
SampleFieldEvaluator::~SampleFieldEvaluator()
{

}

/*-------------------------------------------------------------------*/
/*!
  \brief 评估入口：接收一个预测状态(及其动作路径)，返回该状态的总评分。
  \note 当前实现直接转发给 evaluate_state() 计算。
*/
double
SampleFieldEvaluator::operator()( const PredictState & state,
                                  const std::vector< ActionStatePair > & path ) const
{
    double final_state_evaluation = evaluate_state( state );
  
    
       return   final_state_evaluation;


}




/*-------------------------------------------------------------------*/
/*!
  \brief 核心评分算法实现：按 ①~⑥ 六个维度累加得分。
  \note 详见函数体内各代码段中文注释。
*/
static
double
evaluate_state( const PredictState & state )
{
    const ServerParam & SP = ServerParam::i();

    const AbstractPlayerObject * holder = state.ballHolder();

#ifdef DEBUG_PRINT
    dlog.addText( Logger::ACTION_CHAIN,
                  "========= (evaluate_state) ==========" );
#endif

    //
    // 若持球者无效，返回极差的评分
    //
    if ( ! holder )
    {
#ifdef DEBUG_PRINT
        dlog.addText( Logger::ACTION_CHAIN,
                      "(eval) XXX null holder" );
#endif
        return - DBL_MAX / 2.0;
    }

    const int holder_unum = holder->unum();


    //
    // 球已进入对方球门
    //
    if ( state.ball().pos().x > + ( SP.pitchHalfLength() - 0.1 )
         && state.ball().pos().absY() < SP.goalHalfWidth() + 2.0 )
    {
#ifdef DEBUG_PRINT
        dlog.addText( Logger::ACTION_CHAIN,
                      "(eval) *** in opponent goal" );
#endif
        return +1.0e+7;
    }

    //
    // 球已进入我方球门
    //
    if ( state.ball().pos().x < - ( SP.pitchHalfLength() - 0.1 )
         && state.ball().pos().absY() < SP.goalHalfWidth() )
    {
#ifdef DEBUG_PRINT
        dlog.addText( Logger::ACTION_CHAIN,
                      "(eval) XXX in our goal" );
#endif

        return -1.0e+7;
    }


    //
    // 球出界
    //
    if ( state.ball().pos().absX() > SP.pitchHalfLength()
         || state.ball().pos().absY() > SP.pitchHalfWidth() )
    {
#ifdef DEBUG_PRINT
        dlog.addText( Logger::ACTION_CHAIN,
                      "(eval) XXX out of pitch" );
#endif

        return - DBL_MAX / 2.0;
    }


    //
    // 设置基础评分
    //
    // ① 基础推进分：球 x 越靠前(进攻方向 +x) 越好
    // 基础分：球 x 坐标（越靠前越好）
    // 修复：放大前向推进，以抵消“安全回传”的偏向。
    // 此前“point = ball.x”每前进 1 米加 1 分；现在
    // 改用 2 倍系数，使动作链更偏好前向传球而非横向
    // 及向后传球。
    //
    double point = state.ball().pos().x * 2.0;

    // 接近对方球门时的奖励分
    point += std::max( 0.0,
                       40.0 - ServerParam::i().theirTeamGoalPos().dist( state.ball().pos() ) );

    // 处于本方防守三区的惩罚（抑制回传
    // 导致球滞留我方半场的行为）
    if ( state.ball().pos().x < -25.0 )
    {
        point -= ( -25.0 - state.ball().pos().x ) * 1.5;
    }

#ifdef DEBUG_PRINT
    dlog.addText( Logger::ACTION_CHAIN,
                  "(eval) ball pos (%f, %f)",
                  state.ball().pos().x, state.ball().pos().y );

    dlog.addText( Logger::ACTION_CHAIN,
                  "(eval) initial value (%f)", point );
#endif

    //
    // 对“可射门 / 越位线附近自由状态”加分
    //
    // 优化：改用 state.theirPlayers()（返回常量引用，无
    // 堆分配、无容器拷贝），取代
    // state.getPlayerCont( new OpponentOrUnknownPlayerPredicate( state.ourSide() ) )
    // 后者会分配一个谓词对象，并将所有对手拷贝进一个新
    // 容器（每次调用都会，单周期可达 500 次）。
    // theirPlayers() 返回 can_shoot_from 期望的确切类型
    // (const AbstractPlayerCont &)，且更准确：它仅包含
    // 已确认的对手，而非“unknown”球员。
    //
    if ( FieldAnalyzer::can_shoot_from
         ( holder->unum() == state.self().unum(),
           holder->pos(),
           state.theirPlayers(),
           VALID_PLAYER_THRESHOLD ) )
    {
        point += 1.0e+6;
#ifdef DEBUG_PRINT
        dlog.addText( Logger::ACTION_CHAIN,
                      "(eval) bonus for goal %f (%f)", 1.0e+6, point );
#endif

        if ( holder_unum == state.self().unum() )
        {
            point += 5.0e+5;
#ifdef DEBUG_PRINT
            dlog.addText( Logger::ACTION_CHAIN,
                          "(eval) bonus for goal self %f (%f)", 5.0e+5, point );
#endif
        }
    }

    //
    // ③ 支援结构分：附近有「合适战术角色」的队友则加分（按角色加权）
    // 支援结构：奖励附近有队友
    // 真实战术角色（经由 TacticalContext，而非硬编码的号码区间）
    //
    {
        double support_value = 0.0;
        const PredictPlayerPtrCont & our_players = state.ourPlayers();
        for ( size_t i = 0; i < our_players.size(); ++i )
        {
            if ( our_players[i]->unum() == holder_unum ) continue;
            if ( our_players[i]->unum() == 1 ) continue; // skip goalie

            const double dist = our_players[i]->pos().dist( holder->pos() );
            if ( dist >= 15.0 ) continue;

            const int mate_unum = our_players[i]->unum();
            const TacticalRole mate_role
                = ( mate_unum >= 1 && mate_unum <= 11 )
                  ? ActionChainGraph::S_teammate_roles[mate_unum]
                  : TACTICAL_NONE;

            // 角色感知的支援权重——越高代表越有价值的传球目标
            switch ( mate_role )
            {
            case TACTICAL_FINISH:
                // 最具威胁：处于得分位置、传球线路清晰
                support_value += 3.0;
                break;

            case TACTICAL_RUNNER:
            case TACTICAL_OVERLAP:
                // 动态插跑者拉开空当——极佳的前向传球目标
                support_value += 2.5;
                break;

            case TACTICAL_SUPPORT:
                // 活跃的传球选项，利于组织进攻
                support_value += 2.0;
                break;

            case TACTICAL_PRESSER:
            case TACTICAL_BALL_CHASER:
                // 前压的防守球员——他们已被牵制，
                // 传给他们会破坏其逼抢
                support_value += 0.5;
                break;

            case TACTICAL_COVER:
            case TACTICAL_MARK:
                // 拖后的后卫——糟糕的传球目标（应回传）
                support_value += 0.3;
                break;

            case TACTICAL_HOLD_POSITION:
            case TACTICAL_NONE:
            default:
                // 中性 / 未分配——位置兜底的权重
                // 按距离加权：越近 = 略优的选项
                support_value += ( 15.0 - dist ) / 15.0 * 1.0
                                 + std::max( 0.0, 0.5 );
                break;
            }
        }
        point += support_value * 2.0;

        // 孤立惩罚
        if ( support_value < 1.0 )
        {
            point -= 10.0;
        }

#ifdef DEBUG_PRINT
        dlog.addText( Logger::ACTION_CHAIN,
                      "(eval) support: weighted=%.1f bonus=%.1f (%.1f)",
                      support_value, support_value * 2.0, point );
#endif
    }

    //
    // ④ 前向传球通道分：队友处于前向、且传球线路无对手封堵则加分
    // 前向传球线路质量：奖励处于靠前位置的队友
    // 且从持球者到他们的传球线路畅通
    //
    // 优化：将对手引用提升到队友循环之外，并加入
    // 平方距离预筛，使远离传球线路的对手
    // 在昂贵的几何投影之前被跳过。旧代码
    // 在内部块中为每个队友都获取一次 state.opponents()
    // 并对全部 11 名对手无条件执行完整投影。
    //
    {
        const Vector2D goal = ServerParam::i().theirTeamGoalPos();
        const Vector2D holder_pos = holder->pos();
        const Vector2D to_goal = ( goal - holder_pos );
        const double to_goal_len = to_goal.r();

        if ( to_goal_len > 1.0 )
        {
            const Vector2D goal_dir = to_goal / to_goal_len;

            // 将对手引用提升到队友循环之外——这是一个
            // 常量引用，因此不产生拷贝，但一次性获取可避免
            // 重复的方法调用。
            const rcsc::PlayerCont & opps = state.opponents();

            const PredictPlayerPtrCont & our_players = state.ourPlayers();
            for ( size_t i = 0; i < our_players.size(); ++i )
            {
                if ( our_players[i]->unum() == holder_unum ) continue;
                if ( our_players[i]->unum() == 1 ) continue;

                const Vector2D mate_pos = our_players[i]->pos();
                const Vector2D to_mate = mate_pos - holder_pos;
                const double mate_dist = to_mate.r();

                if ( mate_dist < 5.0 || mate_dist > 30.0 ) continue;

                // 检查前向性：与球门方向做点积
                const double dot = ( to_mate.x * goal_dir.x + to_mate.y * goal_dir.y )
                                   / mate_dist;

                if ( dot > 0.5 && mate_pos.x > holder_pos.x + 3.0 )
                {
                    // 前向传球线路：检查是否被对手封堵
                    bool lane_clear = true;
                    const Vector2D lane_dir = to_mate / mate_dist;

                    // 预筛阈值：对手只有处于
                    // 距持球者 (mate_dist + 3.0) 范围内才能封堵线路。
                    const double lane_block_dist = mate_dist + 3.0;
                    const double lane_block_dist2 = lane_block_dist * lane_block_dist;

                    for ( rcsc::PlayerCont::const_iterator o = opps.begin();
                          o != opps.end(); ++o )
                    {
                        const Vector2D to_opp = o->pos() - holder_pos;

                        // 平方距离预筛：跳过过远的对手
                        // 使其无法处于传球线路中（避免对大多数对手
                        // 执行投影计算）。
                        if ( to_opp.r2() > lane_block_dist2 ) continue;

                        const double proj = to_opp.x * lane_dir.x + to_opp.y * lane_dir.y;

                        if ( proj > 0.0 && proj < mate_dist )
                        {
                            // 对手位于持球者与队友之间、处于该线路上
                            const Vector2D closest_on_lane = holder_pos + lane_dir * proj;
                            if ( closest_on_lane.dist( o->pos() ) < 3.0 )
                            {
                                lane_clear = false;
                                break;
                            }
                        }
                    }

                    if ( lane_clear )
                    {
                        point += 3.0 * dot;
                    }
                }
            }
        }
    }

    //
    // ⑤ 对手压迫惩罚：持球者被多名对手(<8m)包围则减分
    // 对手压迫：惩罚被对手包围的位置
    //
    {
        int nearby_opps = 0;
        const rcsc::PlayerCont & opps = state.opponents();
        for ( rcsc::PlayerCont::const_iterator o = opps.begin();
              o != opps.end(); ++o )
        {
            if ( o->pos().dist( holder->pos() ) < 8.0 )
            {
                ++nearby_opps;
            }
        }
        point -= nearby_opps * 3.0;

#ifdef DEBUG_PRINT
        dlog.addText( Logger::ACTION_CHAIN,
                      "(eval) pressure: nearby_opps=%d penalty=%.1f (%.1f)",
                      nearby_opps, nearby_opps * 3.0, point );
#endif
    }

    //
    // ⑥ 持球者战术角色偏好：按 ActionChainGraph::S_current_holder_role 做倾向加权
    // 角色感知的评分调整
    // 从 ActionChainGraph 的静态成员读取持球者的战术角色
    // 并施加评分偏向，使动作链偏好
    // 与持球者角色一致的动作。
    //
    {
        const TacticalRole role = ActionChainGraph::S_current_holder_role;

        switch ( role )
        {
        case TACTICAL_FINISH:
            // 终结者：强化球深入
            // 进攻三区（贴近球门）的状态。鼓励射门或
            // 突入禁区，而非回传倒脚。
            if ( state.ball().pos().x > 30.0 )
            {
                point += 5.0;
            }
            break;

        case TACTICAL_RUNNER:
            // 插跑者：强化球已明显
            // 离开当前持球者位置的状态。鼓励
            // 前向带球/传球，而非横向/安全传导。
            point += std::max( 0.0, state.ball().pos().x - holder->pos().x ) * 0.5;
            break;

        case TACTICAL_SUPPORT:
            // 支援者：强化有多名附近队友的状态
            // （安全的传球网络）。鼓励控球而非
            // 冒险的长传。
            {
                const PredictPlayerPtrCont & our_players = state.ourPlayers();
                int nearby_mates = 0;
                for ( size_t i = 0; i < our_players.size(); ++i )
                {
                    if ( our_players[i]->unum() == holder_unum ) continue;
                    if ( our_players[i]->unum() == 1 ) continue;
                    if ( our_players[i]->pos().dist( state.ball().pos() ) < 12.0 )
                    {
                        ++nearby_mates;
                    }
                }
                point += nearby_mates * 1.5;
            }
            break;

        case TACTICAL_HOLD_POSITION:
            // 保守者：对高风险位置轻微惩罚
            // （球深陷本方半场且被对手包围）。鼓励
            // 安全解围，而非从后场冒险带球。
            if ( state.ball().pos().x < -20.0 )
            {
                const rcsc::PlayerCont & opps = state.opponents();
                for ( rcsc::PlayerCont::const_iterator o = opps.begin();
                      o != opps.end(); ++o )
                {
                    if ( o->pos().dist( state.ball().pos() ) < 5.0 )
                    {
                        point -= 3.0;
                        break;
                    }
                }
            }
            break;

        default:
            // TACTICAL_NONE、TACTICAL_BALL_CHASER、TACTICAL_PRESSER、
            // TACTICAL_COVER、TACTICAL_OVERLAP、TACTICAL_MARK：
            // 无角色专属调整——使用基础评分。
            break;
        }
    }

    return point;
}
