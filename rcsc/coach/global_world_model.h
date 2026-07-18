// -*-c++-*-

/*!
  \file global_world_model.h
  \brief noiseless world model class Header File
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

#ifndef RCSC_COACH_GLOBAL_WORLD_MODEL_H
#define RCSC_COACH_GLOBAL_WORLD_MODEL_H

#include <rcsc/coach/global_object.h>
#include <rcsc/coach/player_type_analyzer.h>
#include <rcsc/game_mode.h>
#include <rcsc/game_time.h>
#include <rcsc/types.h>

#include <boost/shared_ptr.hpp>

#include <iostream>
#include <string>

namespace rcsc {

class AudioMemory;
class GlobalVisualSensor;

/*!
  \class GlobalWorldModel
  \brief world world for coach
 */
class GlobalWorldModel {
private:

    //! client protocol version
    // 中文：客户端协议版本
    int M_client_version;

    //! heard info memory
    // 中文：已听到信息的记忆
    boost::shared_ptr< AudioMemory > M_audio_memory;

    //
    // game info
    // 中文：比赛信息
    //

    //! last updated time
    // 中文：上一次更新的时间
    GameTime M_time;
    //! last see_global(look) received time
    // 中文：上一次收到 see_global（look）的时刻
    GameTime M_see_time;

    //! team side id. if agent is a trainer, the team side becomes NEUTRAL.
    // 中文：球队阵营 ID。若智能体为训练员，则阵营为 NEUTRAL（中立）。
    SideID M_our_side;

    std::string M_team_name_left; //!< left team name string
    // 中文：左队队名字符串
    std::string M_team_name_right; //!< right teamname string
    // 中文：右队队名字符串

    //! last updated playmode
    // 中文：上一次更新的比赛模式
    GameMode M_game_mode;

    GameTime M_training_time; //!< training start/end time for keepaway
    // 中文：keepaway 训练的开始/结束时间

    //
    // objects
    // 中文：对象
    //

    GlobalBallObject M_ball; //!< ball instance
    // 中文：球实例
    std::list< GlobalPlayerObject > M_players; //!< container of player instance
    // 中文：球员实例容器
    std::vector< const GlobalPlayerObject * > M_players_left; //!< pointer array of left team players
    // 中文：左队球员指针数组
    std::vector< const GlobalPlayerObject * > M_players_right; //!< pointer array of right team players
    // 中文：右队球员指针数组


    //
    // player type management
    // 中文：球员类型管理
    //

    //! player type analyzer instance
    // 中文：球员类型分析器实例
    PlayerTypeAnalyzer M_player_type_analyzer;

    //! available player type set for player substitution by online coach
    // 中文：在线教练可用于换人的球员类型集合
    std::vector< int > M_available_player_type_id;

    int M_substitute_count_left; //!< number of player substitution in left team
    // 中文：左队球员替换次数
    int M_substitute_count_right; //!< number of player substitution in right team
    // 中文：右队球员替换次数

    int M_player_type_id_left[11]; //!< left team player type id
    // 中文：左队球员类型 ID
    int M_player_type_id_right[11]; //!< right team player type id
    // 中文：右队球员类型 ID

    //! counter of each used player type for left team
    // 中文：左队各使用球员类型的计数器
    std::vector< int > M_player_type_used_count_left;
    //! counter of each used player type for right team
    // 中文：右队各使用球员类型的计数器
    std::vector< int > M_player_type_used_count_right;

    //
    // card information
    // 中文：牌信息
    //

    bool M_yellow_card_left[11]; //!< left team's yellow card
    // 中文：左队黄牌数
    bool M_yellow_card_right[11]; //!< right team's yellow card
    // 中文：右队黄牌数
    bool M_red_card_left[11]; //!< left team's red card
    // 中文：左队红牌数
    bool M_red_card_right[11]; //!< right team's red card
    // 中文：右队红牌数

    //
    // coach language management
    // 中文：教练语言管理
    //

    //! last play_on start cycle
    // 中文：上一次 play_on 开始的周期
    long M_last_playon_start;

    //! the number of allowd freeform message
    // 中文：允许的 freeform 消息数量
    int M_freeform_allowed_count;

    //! the number of send out freeform message
    // 中文：发送的 freeform 消息数量
    int M_freeform_send_count;


    //! not used
    // 中文：未使用
    GlobalWorldModel( const GlobalWorldModel & );
    //! not used
    // 中文：未使用
    GlobalWorldModel & operator=( const GlobalWorldModel & );
public:
    /*!
      \brief init member variables
     */
    GlobalWorldModel();

    /*!
      \brief init with team side info);
      \param side side character
      \param client_version client protocol version
     */
    void init( const SideID side,
               const int client_version );

    /*!
      \brief set new audio memory
      \param memory pointer to the memory instance. This must be
      a dynamically allocated object.
     */
    void setAudioMemory( boost::shared_ptr< AudioMemory > memory );

    /*!
      \brief get audio memory
      \return co
     */
    const
    AudioMemory & audioMemory() const
      {
          return *M_audio_memory;
      }

    /*!
      \brief init variables using received server_param information.
      This method is called just after server_param message.
     */
    void setServerParam();

    /*!
      \brief init variables using received player_param information.
      This method is called just after player_param message.
     */
    void setPlayerParam();


    /*!
      \brief set team name
      \param side team side
      \param name team name string
     */
    void setTeamName( const SideID side,
                      const std::string & name );

    /*!
      \brief update player type info.
      this method is called when change_player_type message is received.
      \param side player's side
      \param unum player's uniform number
      \param type new player type id
     */
    void setPlayerType( const SideID side,
                        const int unum,
                        const int type );

    /*!
      \brief set yellow card information
      \param side punished player's side
      \param unum punished player's unum
     */
    void setYellowCard( const SideID side,
                        const int unum );

    /*!
      \brief set red card information
      \param side punished player's side
      \param unum punished player's unum
     */
    void setRedCard( const SideID side,
                     const int unum );

    /*!
      \brief update playmode using heard referee info
      \param game_mode analyzed referee info
      \param current current game time
     */
    void updateGameMode( const GameMode & game_mode,
                         const GameTime & current );

    /*!
      \brief update status using analyzed visual info
      \param see_global analyzed visual info
      \param current current game time
     */
    void updateAfterSeeGlobal( const GlobalVisualSensor & see_global,
                               const GameTime & current );

    /*!
      \brief update status using audio info
      \param current current game time
     */
    void updateJustBeforeDecision( const GameTime & current );

private:

    /*!
      \brief update team names using seen info
      \param see_global analyzed visual info
     */
    void updateTeamNames( const GlobalVisualSensor & see_global );

    /*!
      \brief update player object instance
      \param see_global analyzed visual info
     */
    void updatePlayers( const GlobalVisualSensor & see_global );

    /*!
      \brief update player type for recognized players
     */
    void updatePlayerType();

    /*!
      \brief update teammate stamina status using heared data
     */
    void updateTeammateStamina();

public:

    /*!
      \brief set training start/end time
      \param t game time
     */
    void setTrainingTime( const GameTime & t )
      {
          M_training_time = t;
      }

    /*!
      \brief increment freeform send count
     */
    void incFreeformSendCount()
      {
          ++M_freeform_send_count;
      }

    /*!
      \brief get a client protocol version.
      \return client protocol version number.
     */
    int clientVersion() const
      {
          return M_client_version;
      }

    /*!
      \brief get our team side
      \return side Id
     */
    SideID ourSide() const
      {
          return M_our_side;
      }

    /*!
      \brief get opponent team side
      \return side Id
     */
    SideID theirSide() const
      {
          return ( M_our_side == LEFT ? RIGHT : LEFT );
      }

    /*!
      \brief get left team name
      \return team name string
     */
    const std::string & teamNameLeft() const
      {
          return M_team_name_left;
      }

    /*!
      \brief get right team name
      \return team name string
     */
    const std::string & teamNameRight() const
      {
          return M_team_name_right;
      }

    /*!
      \brief get our team name
      \return team name string
     */
    const std::string & ourTeamName() const
      {
          return ( ourSide() == LEFT
                   ? M_team_name_left
                   : M_team_name_right );
      }

    /*!
      \brief get our team name
      \return team name string
     */
    const std::string & theirTeamName() const
      {
          return ( ourSide() == LEFT
                   ? M_team_name_right
                   : M_team_name_left );
      }

    /*!
      \brief get last updated time
      \return const reference to the game time object
     */
    const GameTime & time() const
      {
          return M_time;
      }

    /*!
      \brief get last see global time
      \return const reference to the game time object
     */
    const GameTime & seeTime() const
      {
          return M_see_time;
      }

    /*!
      \brief get latest playmode info
      \return const reference to the GameMode object
     */
    const GameMode & gameMode() const
      {
          return M_game_mode;
      }

    /*!
      \brief get training start/end time
      \return game time object
     */
    const GameTime & trainingTime() const
      {
          return M_training_time;
      }

    /*!
      \brief get the latest ball data
      \return const reference to the ball data
     */
    const GlobalBallObject & ball() const
      {
          return M_ball;
      }

    /*!
      \brief get the current ball position status
      \return ball status type
     */
    BallStatus getBallStatus() const;

    /*!
      \brief
      get all players
      \return const reference to the data container
     */
    const std::list< GlobalPlayerObject > & players() const
      {
          return M_players;
      }

    /*!
      \brief get left players' pointer
      \return const reference to the data container
     */
    const std::vector< const GlobalPlayerObject * > & playersLeft() const
      {
          return M_players_left;
      }

    /*!
      \brief get right players' pointer
      \return const reference to the data container
     */
    const std::vector< const GlobalPlayerObject * > & playersRight() const
      {
          return M_players_right;
      }

    /*!
      \brief get teammate players' pointer
      \return const reference to the data container
     */
    const std::vector< const GlobalPlayerObject * > & teammates() const
      {
          return ( ourSide() == LEFT
                   ? playersLeft()
                   : playersRight() );
      }

    /*!
      \brief get opponent players' pointer
      \return const reference to the data container
     */
    const std::vector< const GlobalPlayerObject * > & opponents() const
      {
          return ( ourSide() == LEFT
                   ? playersRight()
                   : playersLeft() );
      }

    /*!
      \brief get the specified teammate.
      \param unum input uniform number.
      \return pointer to the object. if not found, NULL is returned.
     */
    const GlobalPlayerObject * teammate( const int unum ) const;

    /*!
      \brief get the specified teammate.
      \param unum input uniform number.
      \return pointer to the object. if not found, NULL is returned.
     */
    const GlobalPlayerObject * opponent( const int unum ) const;


    //
    // player type information
    // 中文：球员类型信息
    //

    /*!
      \brief get the current available player type id set for player substitution.
      \return array of player type id. id may be duplicated.
     */
    const std::vector< int > & availablePlayerTypeId() const
      {
          return M_available_player_type_id;
      }

    /*!
      \brief check if online coach can substitute the specified teammate
      \param unum target player's uniform number
      \param type new player type
      \return checked result
     */
    bool canSubstitute( const int unum,
                        const int type ) const;

    /*!
      \brief get the number of change_player_type message after kickoff
      \return the number of change_player_type message after kickoff
     */
    int substituteCount( const SideID side ) const
      {
          return ( side == LEFT
                   ? M_substitute_count_left
                   : M_substitute_count_right );
      }

    /*!
      \brief get the number of our change_player_type message after kickoff
      \return the number of our change_player_type message after kickoff
     */
    int ourSubstituteCount() const
      {
          return substituteCount( ourSide() );
      }

    /*!
      \brief get the number of their change_player_type message after kickoff
      \return the number of their change_player_type message after kickoff
     */
    int theirSubstituteCount() const
      {
          return substituteCount( theirSide() );
      }


    /*!
      \brief get the player type Id
      \param side target player's side
      \param unum target player's uniform number
      \return player type id
     */
    int playerTypeId( const SideID side,
                      const int unum ) const;

    /*!
      \brief get teammate's player type Id
      \param unum target player's uniform number
      \return player type id
     */
    int ourPlayerTypeId( const int unum ) const
      {
          return playerTypeId( ourSide(), unum );
      }

    /*!
      \brief get opponent's player type Id
      \param unum target player's uniform number
      \return player type id
     */
    int theirPlayerTypeId( const int unum ) const
      {
          return playerTypeId( theirSide(), unum );
      }

    /*!
      \brief get container of each player type's used count
      \param side team side
      \return container of each player type's used count
     */
    const std::vector< int > & playerTypeUsedCount( const SideID side ) const
      {
          return ( side == LEFT
                   ? M_player_type_used_count_left
                   : M_player_type_used_count_right );
      }

    /*!
      \brief get our team's container of each player type's used count
      \return container of each player type's used count
     */
    const std::vector< int > & ourPlayerTypeUsedCount() const
      {
          return playerTypeUsedCount( ourSide() );
      }

    /*!
      \brief get their team's container of each player type's used count
      \return container of each player type's used count
     */
    const std::vector< int > & theirPlayerTypeUsedCount() const
      {
          return playerTypeUsedCount( theirSide() );
      }


    //
    // card information
    // 中文：牌信息
    //

    /*!
      \brief get yellow card status
      \param side team side
      \param unum uniform number
      \return yellow card status
     */
    bool isYellowCarded( const SideID side,
                         const int unum ) const;


    /*!
      \brief get red card status
      \param side team side
      \param unum uniform number
      \return red card status
     */
    bool isRedCarded( const SideID side,
                      const int unum ) const;

    /*!
      \brief get teammate's yellow card status
      \param unum uniform number
      \return yellow card status
     */
    bool isTeammateYellowCarded( const int unum ) const
      {
          return isYellowCarded( ourSide(), unum );
      }

    /*!
      \brief get teammate's red card status
      \param unum uniform number
      \return red card status
     */
    bool isTeammateRedCarded( const int unum ) const
      {
          return isRedCarded( ourSide(), unum );
      }

    /*!
      \brief get opponent's yellow card status
      \param unum uniform number
      \return yellow card status
     */
    bool isOpponentYellowarded( const int unum ) const
      {
          return isYellowCarded( theirSide(), unum );
      }


    /*!
      \brief get opponent's red card status
      \param unum uniform number
      \return red card status
     */
    bool isOpponentRedCarded( const int unum ) const
      {
          return isRedCarded( theirSide(), unum );
      }


    //
    // coach language info
    // 中文：教练语言信息
    //

    /*!
      \brief get the playon period
      \return cycle value
     */
    long lastPlayOnStart() const
      {
          return M_last_playon_start;
      }

    /*!
      \brief get the allowed freeform message count
      \return the number of the allowd message count
     */
    int freeformAllowedCount() const
      {
          return M_freeform_allowed_count;
      }

    /*!
      \brief get the freeform message send count
      \return the number of the message send count
     */
    int freeformSendCount() const
      {
          return M_freeform_send_count;
      }

    /*!
      \brief check if coach can sent the freeform message now.
      \return the check result
     */
    bool canSendFreeform() const;


    /*!
      \brief check if kickable player exists or not
      \return true if kickable plaeyr exists
     */
    bool existKickablePlayer() const;

    /*!
      \brief get player pointer nearest to the specified point
      \param point target point
      \return const pointer to the player object
     */
    const GlobalPlayerObject * getPlayerNearestTo( const Vector2D & point ) const;

    /*!
      \brief put all data to the output stream
      \param os reference to the output stream
      \return reference to the output stream
     */
    std::ostream & print( std::ostream & os ) const;

};

}

#endif
