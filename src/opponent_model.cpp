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

#include "opponent_model.h"

#include <rcsc/player/world_model.h>
#include <rcsc/player/abstract_player_object.h>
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
OpponentModel::OpponentModel()
{
    // initialize with default profiles
}

/*-------------------------------------------------------------------*/
/*!
  \brief singleton accessor
  中文：单例访问
*/
OpponentModel &
OpponentModel::instance()
{
    static OpponentModel s_instance;
    return s_instance;
}

/*-------------------------------------------------------------------*/
/*!
  \brief update model from current world state
  中文：从当前世界状态更新模型
*/
void
OpponentModel::update( const WorldModel & wm )
{
    // Only update every 100 cycles to reduce computation
    // 中文：仅每 100 周期更新一次以减少计算量
    if ( wm.time().cycle() % 100 != 0 )
    {
        return;
    }

    // Team-level metrics
    // 中文：球队级指标
    double press_count = 0.0;
    double defense_line_sum = 0.0;
    int defender_count = 0;
    double attack_depth_sum = 0.0;
    int attacker_count = 0;

    // Ball position may be stale when not observed; gate press statistics on it.
    // 中文：球位可能陈旧（未被观察），逼抢统计须以球位有效为前提。
    const bool ball_pos_valid = wm.ball().posValid();

    // Fusion fix (2026-08-17): only sample "pressing" while the opponent does
    // NOT hold the ball. The old condition (our half + within 15m of ball)
    // counted the opponent's own ball carrier and support players as
    // "pressers" whenever they attacked in our half, inflating the whole
    // team's press_frequency and inverting the downstream adaptation.
    // 中文：融合修复：仅在对方不持球时采样"逼抢"。原条件（我方半场+距球
    // 15m）把对方持球者与接应者也算成逼抢者——对方在我们半场进攻时全队
    // 逼抢频率被抬高，下游自适应方向随之错乱。
    const bool press_sample_valid = ball_pos_valid && ! wm.existKickableOpponent();

    const PlayerCont & opponents = wm.opponents();
    for ( PlayerCont::const_iterator o = opponents.begin();
          o != opponents.end();
          ++o )
    {
        if ( o->unum() < 1 || o->unum() > 11 ) continue;
        if ( o->posCount() > 10 ) continue;  // low confidence

        const Vector2D opp_pos = o->pos();

        // Press frequency: count opponents in our half pressing
        // 中文：逼抢频率：统计在我方半场逼抢的对手
        if ( press_sample_valid && opp_pos.x < 0.0 && opp_pos.dist( wm.ball().pos() ) < 15.0 )
        {
            press_count += 1.0;
        }

        // Defense line depth: average X of defenders (unum 2-6)
        // 中文：防线深度：后卫（unum 2-6）平均 X
        if ( o->unum() >= 2 && o->unum() <= 6 )
        {
            defense_line_sum += opp_pos.x;
            ++defender_count;
        }

        // Attack preference: how far forward attackers are
        // 中文：进攻偏好：前锋前插深度
        if ( o->unum() >= 9 && o->unum() <= 11 )
        {
            attack_depth_sum += opp_pos.x;
            ++attacker_count;
        }

        // Player-level update
        // 中文：球员级更新
        BehaviorProfile & profile = M_player_profiles[ o->unum() ];
        profile.sample_count++;

        // Exponential moving average (alpha = 0.3)
        // 中文：指数移动平均（alpha = 0.3）
        const double alpha = 0.3;
        if ( press_sample_valid && opp_pos.x < 0.0 && opp_pos.dist( wm.ball().pos() ) < 15.0 )
        {
            profile.press_frequency = alpha * 1.0 + ( 1.0 - alpha ) * profile.press_frequency;
        }
        else
        {
            profile.press_frequency = alpha * 0.0 + ( 1.0 - alpha ) * profile.press_frequency;
        }
    }

    // Update team profile
    // 中文：更新球队画像
    M_team_profile.sample_count++;
    const double alpha = 0.3;

    if ( defender_count > 0 )
    {
        const double avg_defense_x = defense_line_sum / defender_count;
        M_team_profile.defense_line_depth = alpha * avg_defense_x
            + ( 1.0 - alpha ) * M_team_profile.defense_line_depth;
    }

    if ( attacker_count > 0 )
    {
        const double avg_attack_x = attack_depth_sum / attacker_count;
        // Normalize to 0-1 from OUR frame: opponent forwards pushing DEEP into
        // our half (x negative, far) = aggressive = 1; sitting back near their
        // own goal (x positive, large) = conservative = 0.
        // Fusion fix (2026-08-17): the old formula (avg+52.5)/105 scored a
        // team attacking deep into our half as CONSERVATIVE — the coordinate
        // frame was inverted for the opponent side.
        // 中文：融合修复：以我方坐标系归一化——对手前锋深入我方半场（x 为负
        // 且绝对值大）= 激进 = 1；缩回本方球门附近（x 为正大）= 保守 = 0。
        // 原公式 (avg+52.5)/105 把深入我方半场的进攻算成"保守"，坐标系反了。
        const double normalized = ( ServerParam::i().pitchHalfLength() - avg_attack_x )
            / ( 2.0 * ServerParam::i().pitchHalfLength() );
        M_team_profile.attack_preference = alpha * normalized
            + ( 1.0 - alpha ) * M_team_profile.attack_preference;
    }

    // Press frequency: normalize by total opponents
    // 中文：逼抢频率：按对手总数归一化
    const double press_ratio = ( opponents.size() > 0 )
        ? press_count / opponents.size()
        : 0.0;
    M_team_profile.press_frequency = alpha * press_ratio
        + ( 1.0 - alpha ) * M_team_profile.press_frequency;

#ifdef DEBUG_PRINT
    dlog.addText( Logger::TEAM,
                  "(OpponentModel) press=%.2f defense_line=%.1f attack_pref=%.2f",
                  M_team_profile.press_frequency,
                  M_team_profile.defense_line_depth,
                  M_team_profile.attack_preference );
#endif
}

/*-------------------------------------------------------------------*/
/*!
  \brief get player-level behavior profile
  中文：获取球员级行为画像
*/
const OpponentModel::BehaviorProfile &
OpponentModel::playerProfile( int unum ) const
{
    static const BehaviorProfile s_default;
    std::map< int, BehaviorProfile >::const_iterator it = M_player_profiles.find( unum );
    if ( it != M_player_profiles.end() )
    {
        return it->second;
    }
    return s_default;
}

/*-------------------------------------------------------------------*/
/*!
  \brief reset all models
  中文：重置所有模型
*/
void
OpponentModel::reset()
{
    M_team_profile = BehaviorProfile();
    M_player_profiles.clear();
}
