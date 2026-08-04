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

/*
 * 文件：sample_coach.h
 * 作用：声明教练（Coach）运行模式的入口类 SampleCoach。
 * 所属子系统：coach 模式（全局观战的“全知”实体）。
 * 关键类/函数：SampleCoach（继承 rcsc::CoachAgent）。
 *   - initImpl()/actionImpl()：初始化与每周期主决策。
 *   - handleServerParam()/handlePlayerParam()/handlePlayerType()：收到服务器参数消息后回调。
 *   - doSubstitute* / getBestTypeForPosition* / scoreTypeForPosition：根据位置
 *     自动选择/轮换最优球员类型（hetero type）。
 *   - MatchLogger 结构体：增强的 JSON 比赛日志（已含中文注释）。
 * 关键设计点：教练属于被允许的全知实体，可访问全场 GlobalWorldModel；
 *   本队球员严禁此类全知单例（去中心化架构）。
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
      \brief 可重写此方法进行初始化，但必须在其中调用 CoachAgent::initImpl()。
      \param cmd_parser 命令行参数解析器。
     */
    virtual
    bool initImpl( rcsc::CmdLineParser & cmd_parser );

    // ! main decision (called every cycle)
    // 中文：! 主决策（每个周期调用）
    virtual
    void actionImpl();

    /*!
      \brief 收到 server_param 消息后自动调用。
     */
    virtual
    void handleServerParam();

    /*!
      \brief 收到 player_param 消息后自动调用。
     */
    virtual
    void handlePlayerParam();

    /*!
      \brief 收到 player_type 消息后自动调用。
     */
    virtual
    void handlePlayerType();

private:

    void doSubstitute();
    // Main entry for substitution
    // 中文：换人总入口
    void doFirstSubstitute();
    // Initial type switch (kickoff).
    // 中文：首发换型
    void doSubstituteTiredPlayers();
    // Substitute fatigued player
    // 中文：替换疲劳球员

    void substituteTo( const int unum,
                       const int type );

    int getFastestType( PlayerTypePtrCont & candidates );

    /*!
      \brief 为给定位置挑选最优的球员类型（hetero type）。
      \param unum 球员号码。
      \param candidates 可用球员类型集合（会被修改：移除已选类型）。
      \return 选中的类型 id；若无法决定则返回 Hetero_Unknown。
     */
    int getBestTypeForPosition( const int unum,
                                PlayerTypePtrCont & candidates );

    /*!
      \brief 根据球员号码确定其位置类别。
      \param unum 球员号码。
      \return 位置类别索引（0=GK, 1=CB, 2=SB, 3=DM, 4=OH, 5=SF, 6=CF）。
     */
    static int getPositionCategory( const int unum );

    /*!
      \brief 评估某球员类型对某一位置类别的适配度。
      \param type 待评估的球员类型。
      \param pos_cat 位置类别索引。
      \return 适配度评分（越高越合适）。
     */
    static double scoreTypeForPosition( const rcsc::PlayerType * type,
                                        const int pos_cat );

    void sayPlayerTypes();
    // Broadcast own player type via say
    // 中文：通过 say 播报己方球员类型
    void sendTeamGraphic();
    // Send team graphic (TeamGraphic)
    // 中文：发送队标（TeamGraphic）

    // ================================================================
    // Enhance JSON match log
    // 中文：增强 JSON 比赛日志
    // ================================================================
    struct MatchLogger {
        std::ofstream log;
        bool opened = false;
        bool first_snapshot = true;
        bool kickoff_seen = false;
        int  event_record_count = 0;
        int  M_last_flush_cycle = 0;  // 中文：上次 flush 的周期号
        int  M_last_written_cycle = -1;  // 中文：上次写入快照的周期号（去重用）
        rcsc::GameMode::Type prev_mode = rcsc::GameMode::PlayOn;
        rcsc::GameMode::Type last_written_mode = rcsc::GameMode::PlayOn;
        char prev_possession = 'N';
        // 'O'=our, 'P'=opp, 'N'=neutral
        // 中文：'O'=我方，'P'=对手，'N'=中立

        enum EventType { EV_NONE=0, EV_GOAL, EV_SHOT, EV_POSS_LOST,
                         EV_POSS_GAIN, EV_SET_PLAY };

        ~MatchLogger();  // 中文：析构兜底——进程退出时自动闭合 JSON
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
