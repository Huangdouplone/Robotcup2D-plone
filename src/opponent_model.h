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

#ifndef OPPONENT_MODEL_H
#define OPPONENT_MODEL_H

#include <rcsc/geom/vector_2d.h>

#include <map>
#include <vector>

namespace rcsc {
class WorldModel;
}

/*!
  \class OpponentModel
  \brief opponent behavior modeling (WrightEagle Phase 4.1)
  中文：对手行为建模（WrightEagle 融合主线 Phase 4.1）
*/
class OpponentModel {
public:

    /*!
      \brief opponent behavior profile
      中文：对手行为画像
    */
    struct BehaviorProfile {
        double press_frequency;      // 逼抢频率 (0-1)
        double defense_line_depth;   // 防线深度 (x coordinate)
        double attack_preference;    // 进攻偏好 (0=保守, 1=激进)
        int sample_count;            // 采样次数

        BehaviorProfile()
            : press_frequency( 0.5 )
            , defense_line_depth( 0.0 )
            , attack_preference( 0.5 )
            , sample_count( 0 )
          { }
    };

private:

    //! opponent team model
    // 中文：对手球队模型
    BehaviorProfile M_team_profile;

    //! per-opponent models (keyed by unum)
    // 中文：每个对手模型（按 unum 索引）
    std::map< int, BehaviorProfile > M_player_profiles;

    // private constructor (singleton)
    OpponentModel();

    // no copy
    OpponentModel( const OpponentModel & );
    OpponentModel & operator=( const OpponentModel & );

public:

    /*!
      \brief singleton accessor
      中文：单例访问
    */
    static
    OpponentModel & instance();

    /*!
      \brief update model from current world state
      中文：从当前世界状态更新模型
    */
    void update( const rcsc::WorldModel & wm );

    /*!
      \brief get team-level behavior profile
      中文：获取球队级行为画像
    */
    const BehaviorProfile & teamProfile() const { return M_team_profile; }

    /*!
      \brief get player-level behavior profile
      中文：获取球员级行为画像
    */
    const BehaviorProfile & playerProfile( int unum ) const;

    /*!
      \brief reset all models
      中文：重置所有模型
    */
    void reset();
};

#endif
