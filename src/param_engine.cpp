// -*-c++-*-

/*
 *Copyright:

 Copyright (C) 2026 FM Plone Team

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

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "param_engine.h"

#include "opponent_model.h"

#include <rcsc/player/world_model.h>
#include <rcsc/common/server_param.h>
#include <rcsc/common/logger.h>

#include <algorithm>
#include <cmath>

using namespace rcsc;

/*-------------------------------------------------------------------*/
/*!
  \brief private constructor (singleton)
  中文：私有构造函数（单例）
*/
ParamEngine::ParamEngine()
{
    // initialize with default parameters
}

/*-------------------------------------------------------------------*/
/*!
  \brief singleton accessor
  中文：单例访问
*/
ParamEngine &
ParamEngine::instance()
{
    static ParamEngine s_instance;
    return s_instance;
}

/*-------------------------------------------------------------------*/
/*!
  \brief update parameters based on game state
  中文：根据比赛状态更新参数
*/
void
ParamEngine::update( const WorldModel & wm )
{
    // Only update every 50 cycles to reduce computation
    // 中文：仅每 50 周期更新一次以减少计算量
    if ( wm.time().cycle() % 50 != 0 )
    {
        return;
    }

    const OpponentModel::BehaviorProfile & opp_profile = OpponentModel::instance().teamProfile();

    // Current score (WorldModel has no ourScore()/opponentScore(); use gameMode)
    // 中文：当前比分（WorldModel 无 ourScore()/opponentScore()，用 gameMode 计算）
    const int our_score = ( wm.ourSide() == LEFT )
        ? wm.gameMode().scoreLeft() : wm.gameMode().scoreRight();
    const int opp_score = ( wm.ourSide() == LEFT )
        ? wm.gameMode().scoreRight() : wm.gameMode().scoreLeft();

    // Dynamic aggression: based on score difference and opponent press frequency
    // 中文：动态激进度：基于比分差和对手逼抢频率
    {
        const int score_diff = our_score - opp_score;

        double target_aggression = 0.5;

        // If leading, play more conservatively
        // 中文：如果领先，踢得更保守
        if ( score_diff > 0 )
        {
            target_aggression -= 0.1 * score_diff;
        }
        // If trailing, play more aggressively
        // 中文：如果落后，踢得更激进
        else if ( score_diff < 0 )
        {
            target_aggression += 0.1 * (-score_diff);
        }

        // If opponent presses a lot, reduce aggression (avoid turnovers)
        // 中文：如果对手逼抢频繁，降低激进度（避免失误）
        if ( opp_profile.press_frequency > 0.7 )
        {
            target_aggression -= 0.15;
        }

        // Clamp to [0.2, 0.8]
        // 中文：钳制到 [0.2, 0.8]
        target_aggression = std::max( 0.2, std::min( 0.8, target_aggression ) );

        // Exponential moving average (alpha = 0.2)
        // 中文：指数移动平均（alpha = 0.2）
        const double alpha = 0.2;
        M_current.aggression = alpha * target_aggression + ( 1.0 - alpha ) * M_current.aggression;
    }

    // Dynamic defense line: based on opponent attack preference
    // 中文：动态防线：基于对手进攻偏好
    {
        double target_anchor = 0.5;

        // If opponent attacks aggressively, drop defense line deeper
        // 中文：如果对手进攻激进，防线后撤
        if ( opp_profile.attack_preference > 0.6 )
        {
            target_anchor -= 0.15;
        }
        // If opponent is conservative, push defense line up
        // 中文：如果对手保守，防线前压
        else if ( opp_profile.attack_preference < 0.4 )
        {
            target_anchor += 0.1;
        }

        target_anchor = std::max( 0.3, std::min( 0.7, target_anchor ) );

        const double alpha = 0.2;
        M_current.defense_line_anchor = alpha * target_anchor
            + ( 1.0 - alpha ) * M_current.defense_line_anchor;
    }

    // Dynamic press distance: based on opponent defense line depth
    // 中文：动态逼抢距离：基于对手防线深度
    {
        double target_press_dist = 8.0;

        // Opponent defenders live in POSITIVE x (their own half, +x defends
        // their goal at +52.5). Fusion fix (2026-08-17): the old thresholds
        // (< -20 "deep", > -10 "high") were written in the wrong frame — a
        // normal opponent line (x = +5..+35) ALWAYS matched "> -10", so the
        // engine permanently subtracted press distance and the "deep line"
        // branch never fired. Corrected frame, original intent kept:
        //   deep line (x > +25, opponents sit deep) -> press more (radius +3);
        //   high line (x < +5, opponents push up)   -> press cautiously
        //     (radius -2; a beaten press leaves space in behind).
        // 中文：融合修复：对手防线位于正 x（他们防守 +52.5 的球门）。旧阈值
        // （<-20 为"深"、>-10 为"高"）坐标系写反——正常对手防线（x=+5..+35）
        // 恒满足 >-10，引擎永远减逼抢、"深防线"分支永不触发。修正坐标系、
        // 保留原意图：深防线（x>+25）→ 逼抢半径 +3；高防线（x<+5）→ -2 谨慎。
        if ( opp_profile.defense_line_depth > 25.0 )
        {
            target_press_dist += 3.0;
        }
        else if ( opp_profile.defense_line_depth < 5.0 )
        {
            target_press_dist -= 2.0;
        }

        // Player-level refinement (2026-08-05 audit fix: reuse of the previously
        // zero-caller OpponentModel::playerProfile()). Uses the individual press
        // profile of the opponent nearest to the ball to fine-tune press distance.
        // 中文：球员级细化（2026-08-05 审计修复：复用此前零调用的
        // OpponentModel::playerProfile()）。以离球最近对手的个人逼抢画像
        // 微调逼抢距离（±1m，仍受下方 [5,12] 钳制）。
        if ( wm.ball().posValid() )
        {
            const Vector2D ball_pos = wm.ball().pos();
            const PlayerObject * nearest_opp = static_cast< const PlayerObject * >( 0 );
            double min_d2 = std::pow( 20.0, 2 );
            // Only consider opponents within 20m of the ball
            // 中文：仅考虑球 20m 内的对手
            const PlayerCont & opponents = wm.opponents();
            for ( PlayerCont::const_iterator o = opponents.begin();
                  o != opponents.end();
                  ++o )
            {
                if ( o->posCount() > 10 ) continue;  // 中文：低置信度跳过
                const double d2 = o->pos().dist2( ball_pos );
                if ( d2 < min_d2 )
                {
                    min_d2 = d2;
                    nearest_opp = &(*o);
                }
            }

            if ( nearest_opp )
            {
                const OpponentModel::BehaviorProfile & p
                    = OpponentModel::instance().playerProfile( nearest_opp->unum() );
                if ( p.press_frequency > 0.6 )
                {
                    target_press_dist -= 1.0;
                    // This opponent presses actively individually: close down faster
                    // 中文：该对手个人逼抢积极：更快贴近
                }
                else if ( p.press_frequency < 0.3 )
                {
                    target_press_dist += 1.0;
                    // This opponent rarely presses: keep distance, save stamina
                    // 中文：该对手个人少逼抢：保持距离节省体力
                }
            }
        }

        target_press_dist = std::max( 5.0, std::min( 12.0, target_press_dist ) );

        const double alpha = 0.2;
        M_current.press_distance = alpha * target_press_dist
            + ( 1.0 - alpha ) * M_current.press_distance;
    }

    // Dynamic shoot distance: based on game state
    // 中文：动态射门距离：基于比赛状态
    {
        double target_shoot_dist = 22.0;

        // In last 10 minutes, take more shots from distance
        // 中文：最后 10 分钟，多尝试远射
        // halfTime() returns seconds; convert to cycles (×10) and multiply by halves
        // 中文：halfTime() 返回秒，转换为周期（×10）并乘以半场数
        const int normal_time = ServerParam::i().halfTime() * 10
            * ServerParam::i().nrNormalHalfs();
        const int remaining_cycles = normal_time - wm.time().cycle();
        if ( remaining_cycles < 600 )  // last 10 minutes (600 cycles)
        {
            target_shoot_dist += 5.0;
        }

        // If trailing, take more shots
        // 中文：如果落后，多射门
        if ( our_score < opp_score )
        {
            target_shoot_dist += 3.0;
        }

        target_shoot_dist = std::max( 18.0, std::min( 30.0, target_shoot_dist ) );

        const double alpha = 0.2;
        M_current.shoot_distance = alpha * target_shoot_dist
            + ( 1.0 - alpha ) * M_current.shoot_distance;
    }

#ifdef DEBUG_PRINT
    dlog.addText( Logger::TEAM,
                  "(ParamEngine) aggression=%.2f defense_anchor=%.2f press_dist=%.1f shoot_dist=%.1f",
                  M_current.aggression,
                  M_current.defense_line_anchor,
                  M_current.press_distance,
                  M_current.shoot_distance );
#endif
}

/*-------------------------------------------------------------------*/
/*!
  \brief reset to default parameters
  中文：重置为默认参数
*/
void
ParamEngine::reset()
{
    M_current = ParamSet();
}
