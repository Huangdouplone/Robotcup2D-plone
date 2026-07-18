// -*-c++-*-

/*!
  \file player_type_analyzer.h
  \brief player type analyzer class Header File
*/

/*
 *Copyright:

 Copyright (C) Hidehisa AKIYAMA

 This code is free software; you can redistribute it and/or
 modify it under the terms of the GNU Lesser General Public
 License as published by the Free Software Foundation; either
 version 3 of the License, or (at your option) any later version.

 This library is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 Lesser General Public License for more details.

 You should have received a copy of the GNU Lesser General Public
 License along with this library; if not, write to the Free Software
 Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA

 *EndCopyright:
 */

/////////////////////////////////////////////////////////////////////

#ifndef RCSC_COACH_PLAYER_TYPE_ANALYZER_H
#define RCSC_COACH_PLAYER_TYPE_ANALYZER_H

#include <rcsc/coach/global_object.h>

#include <rcsc/geom/vector_2d.h>
#include <rcsc/game_time.h>
#include <rcsc/types.h>

namespace rcsc {

class GlobalPlayerObject;
class GlobalWorldModel;

/*!
  \class PlayerTypeAnalyzer
  \brief analyzer for opponent team players' player type
 */
class PlayerTypeAnalyzer {
private:

    struct Data {
        bool turned_; //!< player performed turn
        // 中文：球员已执行转身
        bool kicked_; //!< player perfomed kick
        // 中文：球员已执行踢球
        bool tackling_; //!< player perfoming tackle
        // 中文：球员正在执行抢断
        bool maybe_referee_; //!< player may be moved by referee
        // 中文：球员可能被裁判移动
        bool maybe_collide_; //!< player may be collided with others
        // 中文：球员可能与其他球员相撞
        bool maybe_kick_;  //!< player may kick the ball
        // 中文：球员可能踢到球
        Vector2D pos_; //!< last pos
        // 中文：上一次位置
        Vector2D vel_; //!< last vel
        // 中文：上一次速度
        double body_; //!< last body direction
        // 中文：上一次身体朝向

        //! if invalid data is detected, positive value is set
        // 中文：若检测到无效数据，则设置为正值
        std::vector< int > invalid_flags_;

        int type_; //!< estimated type Id
        // 中文：估计的类型编号

        Data();
        void setDefaultType();
        void setUnknownType();
    };

    const GlobalWorldModel & M_world;

    GameTime M_updated_time; //!< last update time
    // 中文：上一次更新时间
    PlayMode M_playmode; //!< current game mode
    // 中文：当前比赛模式

    GlobalBallObject M_prev_ball; //!< last ball data
    // 中文：上一次球的数据
    Data M_teammate_data[11]; //!< data for analysis
    // 中文：分析用数据
    Data M_opponent_data[11]; //!< data for analysis
    // 中文：分析用数据

    std::vector< int > M_opponent_type_used_count;

    //! not used
    // 中文：未使用
    PlayerTypeAnalyzer();
    //! not used
    // 中文：未使用
    PlayerTypeAnalyzer( const PlayerTypeAnalyzer & );
    //! not used
    // 中文：未使用
    PlayerTypeAnalyzer & operator=( const PlayerTypeAnalyzer & );
public:
    /*!
      \brief default constructor
      \param world const reference to the world model instance
     */
    explicit
    PlayerTypeAnalyzer( const GlobalWorldModel & world );

    /*!
      \brief get the last updated time
      \return const reference to the variable
     */
    const
    GameTime & updatedTime() const
      {
          return M_updated_time;
      }

    /*!
      \brief analyze world model.
     */
    void update();


    /*!
      \brief reset all data for the specified player.
      \param unum uniform number

      This method is called when coach receives the change_player_type message
     */
    void reset( const int unum );

   /*!
      \brief get opponent player's player type Id
      \param unum target teammate uniform number
      \return estimated player type Id. if unum is illegal, Unknown Id is returned.
    */
    int playerTypeId( const int unum ) const
      {
          if ( unum < 1 || 11 < unum )
          {
              std::cerr << "PlayerTypeAnalyzer::playerTypeId() Illegal unum "
                        << unum << std::endl;
              return Hetero_Unknown;
          }
          return M_opponent_data[ unum - 1 ].type_;
      }

private:

    /*!
      \brief reset last seen data
     */
    void updateLastData();

    /*!
      \brief analyzer player set
     */
    void analyze();

    /*!
      \brief update turn flag
     */
    void checkTurn();

    /*!
      \brief update tackle flag
     */
    void checkTackle();

    /*!
      \brief update referee flags
     */
    void checkReferee();

    /*!
      \brief update collision flags
     */
    void checkCollisions();

    /*!
      \brief update kickable area weights
     */
    void checkKick();

    /*!
      \brief update player decay weights
     */
    void checkPlayerDecay();

    /*!
      \brief update player speed max weights
     */
    void checkPlayerSpeedMax();

    /*!
      \brief check turn moment range
     */
    void checkTurnMoment();
};

}

#endif
