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

/////////////////////////////////////////////////////////////////////

#ifndef SAMPLE_COACH_H
#define SAMPLE_COACH_H

#include <rcsc/coach/coach_agent.h>
#include <rcsc/types.h>

#include <vector>
#include <fstream>
#include <string>


namespace rcsc {
class PlayerType;
}


class SampleCoach
    : public rcsc::CoachAgent {
private:
    typedef std::vector< const rcsc::PlayerType * > PlayerTypePtrCont;


    int M_opponent_player_types[11];

    rcsc::TeamGraphic M_team_graphic;

public:

    SampleCoach();

    virtual
    ~SampleCoach();


protected:

    /*!
      You can override this method.
      But, CoachAgent::initImpl() must be called in this method.
    */
    virtual
    bool initImpl( rcsc::CmdLineParser & cmd_parser );

    //! main decision making
    virtual
    void actionImpl();

    /*!
      this method is automatically called just after receiving server_param message.
     */
    virtual
    void handleServerParam();

    /*!
      this method is automatically called just after receiving player_param message.
     */
    virtual
    void handlePlayerParam();

    /*!
      this method is automatically called just after receiving player_type message.
     */
    virtual
    void handlePlayerType();

private:

    void doSubstitute();

    void doFirstSubstitute();
    void doSubstituteTiredPlayers();

    void substituteTo( const int unum,
                       const int type );

    int getFastestType( PlayerTypePtrCont & candidates );

    /*!
      \brief select the best player type for a given position
      \param unum uniform number of the player
      \param candidates available player types (will be modified)
      \return selected type id, or Hetero_Unknown
    */
    int getBestTypeForPosition( const int unum,
                                PlayerTypePtrCont & candidates );

    /*!
      \brief get position category from uniform number
      \param unum uniform number
      \return position category index (0=GK, 1=CB, 2=SB, 3=DM, 4=OH, 5=SF, 6=CF)
    */
    static int getPositionCategory( const int unum );

    /*!
      \brief score a player type for a position category
      \param type player type to evaluate
      \param pos_cat position category index
      \return fitness score (higher = better fit)
    */
    static double scoreTypeForPosition( const rcsc::PlayerType * type,
                                        const int pos_cat );

    void sayPlayerTypes();

    void sendTeamGraphic();

    // ================================================================
    // 增强 JSON 比赛日志
    // ================================================================
    struct MatchLogger {
        std::ofstream log;
        bool opened = false;
        bool first_snapshot = true;
        bool kickoff_seen = false;
        int  event_record_count = 0;
        rcsc::GameMode::Type prev_mode = rcsc::GameMode::PlayOn;
        rcsc::GameMode::Type last_written_mode = rcsc::GameMode::PlayOn;
        char prev_possession = 'N';  // 'O'=our, 'P'=opp, 'N'=neutral

        enum EventType { EV_NONE=0, EV_GOAL, EV_SHOT, EV_POSS_LOST,
                         EV_POSS_GAIN, EV_SET_PLAY };

        void open( const std::string& team_name );
        void close( int final_cycle );
        bool detectEvent( const rcsc::CoachAgent& agent,
                          EventType& out_event,
                          std::string& out_str,
                          std::string& out_detail,
                          char& out_possession );
        void writeSnapshot( const rcsc::CoachAgent& agent,
                            EventType event,
                            const std::string& event_str,
                            const std::string& event_detail,
                            char possession );
        void writePlayersArray( std::ofstream& os,
                                const rcsc::CoachAgent& agent,
                                bool our_team );
        bool isGameOver( const rcsc::CoachAgent& agent );
    };

    MatchLogger M_logger;
};

#endif
