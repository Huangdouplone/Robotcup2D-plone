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

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "sample_coach.h"

#include <rcsc/coach/coach_command.h>
#include <rcsc/coach/coach_config.h>
#include <rcsc/coach/coach_debug_client.h>
#include <rcsc/common/basic_client.h>
#include <rcsc/common/logger.h>
#include <rcsc/common/player_param.h>
#include <rcsc/common/server_param.h>
#include <rcsc/common/player_type.h>
#include <rcsc/common/audio_memory.h>
#include <rcsc/common/say_message_parser.h>
#include <rcsc/param/param_map.h>
#include <rcsc/param/cmd_line_parser.h>

#include <rcsc/coach/global_world_model.h>

#include <cstdio>
#include <vector>
#include <utility>
#include <algorithm>
#include <sstream>
#include <iostream>
#include <functional>
#include "team_logo.xpm"
#include <fstream>
// File output
// 中文：文件输出
#include <iomanip>
// Format control
// 中文：格式控制
#include <cmath>
// Math functions (sqrt, pow)
// 中文：数学函数（开方、幂）

using namespace rcsc;


struct RealSpeedMaxCmp
    : public std::binary_function< const PlayerType *,
                                   const PlayerType *,
                                   bool > {

    result_type operator()( first_argument_type lhs,
                            second_argument_type rhs ) const
      {
          if ( std::fabs( lhs->realSpeedMax() - rhs->realSpeedMax() ) < 0.005 )
          {
              return lhs->cyclesToReachMaxSpeed() < rhs->cyclesToReachMaxSpeed();
          }

          return lhs->realSpeedMax() > rhs->realSpeedMax();
      }

};

/*-------------------------------------------------------------------*/
/*!

  \brief constructor: register audio memory and all say-message parsers
  中文：构造函数：注册音频记忆与全部 say 消息解析器
*/
SampleCoach::SampleCoach()
    : CoachAgent()
{
    //
    // Register audio memory and say message parser
    // 中文：注册音频记忆与 say 消息解析器
    //

    boost::shared_ptr< AudioMemory > audio_memory( new AudioMemory );

    M_worldmodel.setAudioMemory( audio_memory );

    addSayMessageParser( SayMessageParser::Ptr( new BallMessageParser( audio_memory ) ) );
    addSayMessageParser( SayMessageParser::Ptr( new PassMessageParser( audio_memory ) ) );
    addSayMessageParser( SayMessageParser::Ptr( new InterceptMessageParser( audio_memory ) ) );
    addSayMessageParser( SayMessageParser::Ptr( new GoalieMessageParser( audio_memory ) ) );
    addSayMessageParser( SayMessageParser::Ptr( new GoalieAndPlayerMessageParser( audio_memory ) ) );
    addSayMessageParser( SayMessageParser::Ptr( new OffsideLineMessageParser( audio_memory ) ) );
    addSayMessageParser( SayMessageParser::Ptr( new DefenseLineMessageParser( audio_memory ) ) );
    addSayMessageParser( SayMessageParser::Ptr( new WaitRequestMessageParser( audio_memory ) ) );
    addSayMessageParser( SayMessageParser::Ptr( new PassRequestMessageParser( audio_memory ) ) );
    addSayMessageParser( SayMessageParser::Ptr( new DribbleMessageParser( audio_memory ) ) );
    addSayMessageParser( SayMessageParser::Ptr( new BallGoalieMessageParser( audio_memory ) ) );
    addSayMessageParser( SayMessageParser::Ptr( new OnePlayerMessageParser( audio_memory ) ) );
    addSayMessageParser( SayMessageParser::Ptr( new TwoPlayerMessageParser( audio_memory ) ) );
    addSayMessageParser( SayMessageParser::Ptr( new ThreePlayerMessageParser( audio_memory ) ) );
    addSayMessageParser( SayMessageParser::Ptr( new SelfMessageParser( audio_memory ) ) );
    addSayMessageParser( SayMessageParser::Ptr( new TeammateMessageParser( audio_memory ) ) );
    addSayMessageParser( SayMessageParser::Ptr( new OpponentMessageParser( audio_memory ) ) );
    addSayMessageParser( SayMessageParser::Ptr( new BallPlayerMessageParser( audio_memory ) ) );
    addSayMessageParser( SayMessageParser::Ptr( new StaminaMessageParser( audio_memory ) ) );
    addSayMessageParser( SayMessageParser::Ptr( new RecoveryMessageParser( audio_memory ) ) );

    // addSayMessageParser( SayMessageParser::Ptr( new FreeMessageParser< 9 >( audio_memory ) ) );
    // addSayMessageParser( SayMessageParser::Ptr( new FreeMessageParser< 8 >( audio_memory ) ) );
    // addSayMessageParser( SayMessageParser::Ptr( new FreeMessageParser< 7 >( audio_memory ) ) );
    // addSayMessageParser( SayMessageParser::Ptr( new FreeMessageParser< 6 >( audio_memory ) ) );
    // addSayMessageParser( SayMessageParser::Ptr( new FreeMessageParser< 5 >( audio_memory ) ) );
    // addSayMessageParser( SayMessageParser::Ptr( new FreeMessageParser< 4 >( audio_memory ) ) );
    // addSayMessageParser( SayMessageParser::Ptr( new FreeMessageParser< 3 >( audio_memory ) ) );
    // addSayMessageParser( SayMessageParser::Ptr( new FreeMessageParser< 2 >( audio_memory ) ) );
    // addSayMessageParser( SayMessageParser::Ptr( new FreeMessageParser< 1 >( audio_memory ) ) );

    //
    //
    //

    for ( int i = 0; i < 11; ++i )
    {
        M_opponent_player_types[i] = Hetero_Default;
    }

}

/*-------------------------------------------------------------------*/
/*!

  \brief destructor
  中文：析构函数
*/
SampleCoach::~SampleCoach()
{

}

/*-------------------------------------------------------------------*/
/*!

  \brief coach initialization: base init + team graphic setup
  中文：教练初始化：基类初始化 + 队伍贴图（Xpm 瓦片）装载
*/
bool
SampleCoach::initImpl( CmdLineParser & cmd_parser )
{
    bool result =CoachAgent::initImpl( cmd_parser );

#if 0
    ParamMap my_params;
    if ( cmd_parser.count( "help" ) )
    {
       my_params.printHelp( std::cout );
       return false;
    }
    cmd_parser.parse( my_params );
#endif

    if ( cmd_parser.failed() )
    {
        std::cerr << "coach: ***WARNING*** detected unsupported options: ";
        cmd_parser.print( std::cerr );
        std::cerr << std::endl;
    }

    if ( ! result )
    {
        return false;
    }

    //////////////////////////////////////////////////////////////////
    // Add your code here.
    // 中文：在此添加你的代码。
    //////////////////////////////////////////////////////////////////

    if ( config().useTeamGraphic() )
    {
        if ( config().teamGraphicFile().empty() )
        {
           M_team_graphic.createXpmTiles( team_logo_xpm );
        }
        else
        {
            M_team_graphic.readXpmFile( config().teamGraphicFile().c_str() );
        }
    }

    return true;
}

/*!

  \brief coach per-cycle entry
  中文：教练每周期主入口

  顺序：周期调试信息 → JSON 比赛日志（事件检测/快照/落盘）→
  换人调度 → 球员类型广播。
*/
void
SampleCoach::actionImpl()
{
    // ---- original: periodic debug info ----
    // 中文：---- 原有功能：周期调试信息 ----
    debugClient().addMessage( "Cycle=%ld", world().time().cycle() );

    if ( world().time().cycle() == 0
         && config().useTeamGraphic()
         && M_team_graphic.tiles().size() != teamGraphicOKSet().size() )
    {
        sendTeamGraphic();
    }

    // ================================================================
    // JSON match log: record each cycle + event markers
    // 中文：JSON 比赛日志：每 cycle 记录 + 事件标记
    // ================================================================
    // 打开日志：cycle 0 或首次进入 BeforeKickOff（新比赛开始）
    // 中文：支持延迟连接——不仅 cycle 0，看到 BeforeKickOff 也触发打开
    if ( ! M_logger.opened )
    {
        if ( world().time().cycle() == 0
             || world().gameMode().type() == GameMode::BeforeKickOff )
        {
            M_logger.open( config().teamName() );
        }
    }

    if ( M_logger.opened )
    {
        MatchLogger::EventType event = MatchLogger::EV_NONE;
        std::string event_str, event_detail;
        char possession = 'N';

        // Detect events (goal, lost ball, shoot, etc.); detectEvent also computes possession
        // 中文：检测事件（进球、丢球、射门等），detectEvent 同时计算球权
        M_logger.detectEvent( *this, event, event_str, event_detail, possession );

        // Write snapshot (internally filters BeforeKickOff and duplicate AfterGoal_)
        // 中文：写快照（内部会过滤 BeforeKickOff 和重复 AfterGoal_）
        M_logger.writeSnapshot( *this, event, event_str, event_detail, possession );

        // 重要事件（进球/射门）立即 flush，防止丢失关键时刻
        // 中文：重要事件立即落盘
        if ( event == MatchLogger::EV_GOAL || event == MatchLogger::EV_SHOT )
        {
            M_logger.log.flush();
            M_logger.M_last_flush_cycle = world().time().cycle();
        }

        // Match end detection
        // 中文：比赛结束检测
        if ( M_logger.isGameOver( *this ) )
        {
            M_logger.close( world().time().cycle() );
        }
    }

    // ---- original: substitutions, send player types ----
    // 中文：---- 原有功能：换人、发送球员类型 ----
    doSubstitute();
    sayPlayerTypes();
}

/*-------------------------------------------------------------------*/
/*!

  \brief server param hook (unused)
  中文：服务器参数钩子（本队未使用，留空）
*/
void
SampleCoach::handleServerParam()
{

}

/*-------------------------------------------------------------------*/
/*!

  \brief player param hook (unused)
  中文：球员参数钩子（本队未使用，留空）
*/
void
SampleCoach::handlePlayerParam()
{

}

/*-------------------------------------------------------------------*/
/*!

  \brief player type param hook (unused)
  中文：球员类型参数钩子（本队未使用，留空）
*/
void
SampleCoach::handlePlayerType()
{

}

/*-------------------------------------------------------------------*/
/*!

  \brief substitution dispatcher: first-substitution then fatigue management
  中文：换人总调度：开局首次换人 + 比赛中疲劳换人两条路径
*/
void
SampleCoach::doSubstitute()
{
    static bool S_first_substituted = false;

    if ( ! S_first_substituted
         && world().time().cycle() == 0
         && world().time().stopped() > 10 )
    {
        doFirstSubstitute();
        S_first_substituted = true;

        return;
    }

    if ( world().time().cycle() > 0
         && world().gameMode().type() != GameMode::PlayOn
         && ! world().gameMode().isPenaltyKickMode() )
    {
        doSubstituteTiredPlayers();

        return;
    }
}

/*-------------------------------------------------------------------*/
/*!

  \brief first substitution at cycle 0: assign hetero player types
  中文：开局首次换人：为 11 名球员分配异构球员类型

  候选类型打印到 stderr 供核对，边路球员优先选型。
*/
void
SampleCoach::doFirstSubstitute()
{
    PlayerTypePtrCont candidates;

    std::fprintf( stderr,
                  "id speed step inc  power  stam"
                  //" decay"
                  //" moment"
                  //" dprate"
                  "  karea"
                  //"  krand"
                  //" effmax effmin"
                  "\n" );

    for ( int id = 0; id < PlayerParam::i().playerTypes(); ++id )
    {
        const PlayerType * param = PlayerTypeSet::i().get( id );

        if ( ! param )
        {
            std::cerr << config().teamName() << " coach: "
                      << " could not get the player type " << id << std::endl;
            continue;
        }

        if ( id == Hetero_Default
             && PlayerParam::i().allowMultDefaultType() )
        {
            for ( int i = 0; i <= MAX_PLAYER; ++i )
            {
                candidates.push_back( param );
            }
        }

        for ( int i = 0; i < PlayerParam::i().ptMax(); ++i )
        {
            candidates.push_back( param );
        }

        std::fprintf( stderr,
                      " %d %.3f  %2d  %.1f %5.1f %5.1f"
                      //" %.3f"
                      //"  %4.1f"
                      //"  %.5f"
                      "  %.3f"
                      //"  %.2f"
                      //"  %.3f  %.3f"
                      "\n",
                      id,
                      param->realSpeedMax(),
                      param->cyclesToReachMaxSpeed(),
                      param->staminaIncMax(),
                      param->getDashPowerToKeepMaxSpeed(),
                      param->getOneStepStaminaComsumption(),
                      //param->playerDecay(),
                      //param->inertiaMoment(),
                      //param->dashPowerRate(),
                      param->kickableArea()
                      //param->kickRand(),
                      //param->effortMax(), param->effortMin()
                      );
    }

    std::vector< int > ordered_unum;
    ordered_unum.reserve( 11 );

#if 0
    // Side back first
    // 中文：边后卫优先
    ordered_unum.push_back( 11 );
    // center forward
    // 中文：中锋
    ordered_unum.push_back( 2 );
    // center back
    // 中文：中后卫
    ordered_unum.push_back( 3 );
    // center back
    // 中文：中后卫
    ordered_unum.push_back( 4 );
    // side back
    // 中文：边后卫
    ordered_unum.push_back( 5 );
    // side back
    // 中文：边后卫
    ordered_unum.push_back( 10 );
    // side half
    // 中文：边前卫
    ordered_unum.push_back( 9 );
    // side half
    // 中文：边前卫
    ordered_unum.push_back( 6 );
    // center half
    // 中文：中前卫
    ordered_unum.push_back( 7 );
    // defensive half
    // 中文：防守半场
    ordered_unum.push_back( 8 );
    // defensive half
    // 中文：防守半场
#else
    // Wing player first
    // 中文：边路球员优先
    ordered_unum.push_back( 11 );
    // center forward
    // 中文：中锋
    ordered_unum.push_back( 2 );
    // center back
    // 中文：中后卫
    ordered_unum.push_back( 3 );
    // center back
    // 中文：中后卫
    ordered_unum.push_back( 10 );
    // side half
    // 中文：边前卫
    ordered_unum.push_back( 9 );
    // side half
    // 中文：边前卫
    ordered_unum.push_back( 6 );
    // center half
    // 中文：中前卫
    ordered_unum.push_back( 4 );
    // side back
    // 中文：边后卫
    ordered_unum.push_back( 5 );
    // side back
    // 中文：边后卫
    ordered_unum.push_back( 7 );
    // defensive half
    // 中文：防守半场
    ordered_unum.push_back( 8 );
    // defensive half
    // 中文：防守半场
#endif


    //
    // Goalkeeper:
    // 中文：守门员：
    // The goalkeeper is currently always assigned the default type.
    // 中文：守门员目前始终分配为默认类型。
    //

    if ( config().version() >= 14.0 )
    {
        substituteTo( 1, Hetero_Default );
        // goalie
        // 中文：门将
    }
    {
        PlayerTypePtrCont::iterator it = candidates.begin();
        for ( ; it != candidates.end(); ++it )
        {
            if ( (*it)->id() == Hetero_Default )
            {
                break;
            }
        }

        if ( it != candidates.end() )
        {
            candidates.erase( it );
        }
    }

    //
    // Replace on-field player
    // 中文：更换场上球员
    //

    for ( std::vector< int >::iterator unum = ordered_unum.begin();
          unum != ordered_unum.end();
          ++unum )
    {
        const GlobalPlayerObject * p = world().teammate( *unum );
        if ( ! p )
        {
            std::cerr << config().teamName() << " coach: "
                      << " teammate " << *unum << " does not exist."
                      << " skip first substitution." << std::endl;
            dlog.addText( Logger::TEAM,
                          __FILE__": teammate %d does not exist. skip first substitution.",
                          *unum );
            continue;
        }

        int type = getBestTypeForPosition( *unum, candidates );
        if ( type != Hetero_Unknown )
        {
            substituteTo( *unum, type );
        }
    }
}

/*-------------------------------------------------------------------*/
/*!

  \brief replace tired players during dead-ball windows
  中文：在死球窗口期替换疲劳球员（受换人次数上限约束）
*/
void
SampleCoach::doSubstituteTiredPlayers()
{
    int substitute_count = world().ourSubstituteCount();

    if ( substitute_count >= PlayerParam::i().subsMax() )
    {
        // Exceeded max substitution count
        // 中文：超过最大换人次数
        return;
    }

    const ServerParam & SP = ServerParam::i();
    const int half_time = SP.actualHalfTime();

    // Fix: substitution used to be considered only in the last 500 cycles of
    // normal time — by then a team that ran itself empty in the first half
    // could not be rescued. Now it is considered from the start of the second
    // half, and the most exhausted field players get the subs first.
    // 中文：修复：原先只在常规时间最后 500 周期才考虑换人 —— 上半场就把体力
    // 跑空的球队此时已无药可救。现在下半场一开始就考虑，且把名额优先
    // 给最疲劳的球员（最差先换）。
    if ( world().time().cycle() < half_time + 1 )
    {
        return;
    }

    dlog.addText( Logger::TEAM,
                  __FILE__": consider to substitute tired teammates." );

    //
    // Create candidate teammates, worst fatigue first, never the goalkeeper
    // 中文：创建候选队友，疲劳最严重者优先，且不换门将
    //
    std::vector< std::pair< double, int > > tired_teammates; // (recovery, unum)

    for ( std::vector< const GlobalPlayerObject * >::const_iterator
              t = world().teammates().begin(),
              end = world().teammates().end();
          t != end;
          ++t )
    {
        if ( (*t)->unum() == 1 )
        {
            // Never substitute the goalkeeper
            // 中文：门将不参与疲劳换人
            continue;
        }

        if ( (*t)->recovery() < ServerParam::i().recoverInit() - 0.002 )
        {
            tired_teammates.push_back( std::make_pair( (*t)->recovery(),
                                                       (*t)->unum() ) );
        }
    }

    if ( tired_teammates.empty() )
    {
        dlog.addText( Logger::TEAM,
                      __FILE__": no tired teammates." );
        return;
    }

    // Most exhausted first, so the limited subs go to the worst legs
    // 中文：最疲劳的排最前，让有限的名额给最需要的球员
    std::sort( tired_teammates.begin(), tired_teammates.end() );

    std::vector< int > tired_teammate_unum;
    for ( std::vector< std::pair< double, int > >::const_iterator
              it = tired_teammates.begin(),
              end = tired_teammates.end();
          it != end;
          ++it )
    {
        tired_teammate_unum.push_back( it->second );
    }

    //
    // Create candidate player types
    // 中文：创建候选球员类型
    //
    PlayerTypePtrCont candidates;

    for ( std::vector< int >::const_iterator
              id = world().availablePlayerTypeId().begin(),
              end = world().availablePlayerTypeId().end();
          id != end;
          ++id )
    {
        const PlayerType * param = PlayerTypeSet::i().get( *id );
        if ( ! param )
        {
            std::cerr << config().teamName() << " coach: "
                      << world().time()
                      << " : Could not get player type. id=" << *id << std::endl;
            continue;
        }

        candidates.push_back( param );
    }

    //
    // Attempt substitution
    // 中文：尝试换人
    //


    for ( std::vector< int >::iterator unum = tired_teammate_unum.begin();
          unum != tired_teammate_unum.end();
          ++unum )
    {
        int type = getBestTypeForPosition( *unum, candidates );
        if ( type != Hetero_Unknown )
        {
            substituteTo( *unum, type );
            if ( ++substitute_count >= PlayerParam::i().subsMax() )
            {
                // Exceeded max substitution count
                // 中文：超过最大换人次数
                break;
            }
        }
    }
}

/*-------------------------------------------------------------------*/
/*!

  \brief send a substitution command for one player to a type id
  中文：向服务器发送单个球员换人指令（unum → type）
*/
void
SampleCoach::substituteTo( const int unum,
                           const int type )
{
    if ( world().time().cycle() > 0
         && world().ourSubstituteCount() >= PlayerParam::i().subsMax() )
    {
        std::cerr << "***Warning*** "
                  << config().teamName() << " coach: over the substitution max."
                  << " cannot change the player " << unum
                  << " to type " << type
                  << std::endl;
        return;
    }

    std::vector< int >::const_iterator
        it = std::find( world().availablePlayerTypeId().begin(),
                        world().availablePlayerTypeId().end(),
                        type );
    if ( it == world().availablePlayerTypeId().end() )
    {
        std::cerr << "***ERROR*** "
                  << config().teamName() << " coach: "
                  << " cannot change the player " << unum
                  << " to type " << type
                  << std::endl;
        return;
    }

    doChangePlayerType( unum, type );

    std::cout << config().teamName() << " coach: "
              << "change player " << unum
              << " to type " << type
              << std::endl;
}

/*-------------------------------------------------------------------*/
/*!

  \brief pick the fastest candidate player type
  中文：从候选集中选出最大速度最高的球员类型 id
*/
int
SampleCoach::getFastestType( PlayerTypePtrCont & candidates )
{
    if ( candidates.empty() )
    {
        return Hetero_Unknown;
    }

    // Sort by max speed
    // 中文：按最大速度排序
    std::sort( candidates.begin(),
               candidates.end(),
               RealSpeedMaxCmp() );

//     std::cerr << "getFastestType candidate = ";
//     for ( PlayerTypePtrCont::iterator it = candidates.begin();
//           it != candidates.end();
//           ++it )
//     {
//         std::cerr << (*it)->id() << ' ';
//     }
//     std::cerr << std::endl;

    PlayerTypePtrCont::iterator best_type = candidates.end();
    double max_speed = 0.0;
    int min_cycle = 100;
    for ( PlayerTypePtrCont::iterator it = candidates.begin();
          it != candidates.end();
          ++it )
    {
        if ( (*it)->realSpeedMax() < max_speed - 0.01 )
        {
            break;
        }

        if ( (*it)->cyclesToReachMaxSpeed() < min_cycle )
        {
            best_type = it;
            max_speed = (*best_type)->realSpeedMax();
            min_cycle = (*best_type)->cyclesToReachMaxSpeed();
            continue;
        }

        if ( (*it)->cyclesToReachMaxSpeed() == min_cycle )
        {
            if ( (*it)->getOneStepStaminaComsumption()
                 < (*best_type)->getOneStepStaminaComsumption() )
            {
                best_type = it;
                max_speed = (*best_type)->realSpeedMax();
            }
        }
    }

    if ( best_type != candidates.end() )
    {
        int id = (*best_type)->id();
        candidates.erase( best_type );
        return id;
    }

    return Hetero_Unknown;
}

/*-------------------------------------------------------------------*/
/*!
  Position category mapping from uniform number.
  Based on the 4-2-3-1 formation used by this team:
    1=GK, 2/3=CB, 4/5=SB, 6=DM, 7/8=OH, 9/10=SF, 11=CF
*/
int
SampleCoach::getPositionCategory( const int unum )
{
    switch ( unum )
    {
    case 1:  return 0; // GK
    case 2:  return 1; // CB
    case 3:  return 1; // CB
    case 4:  return 2; // SB
    case 5:  return 2; // SB
    case 6:  return 3; // DM
    case 7:  return 4;
    // OH (offensive half / attacking midfielder)
    // 中文：OH(进攻半场/攻击型中场)
    case 8:  return 4; // OH
    case 9:  return 5;
    // SF (side forward / winger)
    // 中文：SF(边锋/侧翼前锋)
    case 10: return 5; // SF
    case 11: return 6;
    // CF (center forward / striker)
    // 中文：CF（中锋 / 前锋）
    default: return 3;
    // fallback: midfield
    // 中文：回退：中场
    }
}

/*-------------------------------------------------------------------*/
/*!
  Score a player type for a given position category.

  Weight vectors derived from FM database position attribute profiles,
  mapped to rcssserver 19 heterogeneous player parameters.
  Each vector sums to 1.0; higher score = better positional fit.

  Parameters indexed:
    0: realSpeedMax      6: kickableMargin
    1: staminaIncMax     7: kickRand         (lower = better)
    2: kickPowerRate     8: foulDetectProb
    3: inertiaMoment     (lower = better)
    4: playerSize        9: effortMax
    5: playerDecay      10: catchAreaStretch
*/
double
SampleCoach::scoreTypeForPosition( const rcsc::PlayerType * type,
                                    const int pos_cat )
{
    if ( ! type || pos_cat < 0 || pos_cat > 6 )
    {
        return 0.0;
    }

    // Weight vector by position class [7 positions][11 params]
    // 中文：按位置类别的权重向量 [7 个位置][11 个参数]
    static const double W[7][11] = {
        //           spd   stam  kPR   inert size  decay kM    kR    fDP   eff   catch
        /* 0:GK  */ {0.15, 0.05, 0.05, 0.10, 0.00, 0.05, 0.00, 0.00, 0.00, 0.10, 0.50},
        /* 1:CB  */ {0.20, 0.25, 0.00, 0.05, 0.25, 0.00, 0.15, 0.00, 0.05, 0.05, 0.00},
        /* 2:SB  */ {0.25, 0.30, 0.10, 0.05, 0.00, 0.05, 0.10, 0.00, 0.00, 0.15, 0.00},
        /* 3:DM  */ {0.15, 0.25, 0.20, 0.10, 0.00, 0.10, 0.10, 0.05, 0.00, 0.05, 0.00},
        /* 4:OH  */ {0.20, 0.15, 0.25, 0.15, 0.00, 0.05, 0.10, 0.05, 0.00, 0.05, 0.00},
        /* 5:SF  */ {0.30, 0.15, 0.10, 0.20, 0.00, 0.10, 0.10, 0.05, 0.00, 0.00, 0.00},
        /* 6:CF  */ {0.30, 0.10, 0.25, 0.10, 0.10, 0.05, 0.05, 0.05, 0.00, 0.00, 0.00},
    };

    // Normalization reference (approx typical range per parameter)
    // 中文：归一化参考值（每个参数的近似典型范围）
    // These trade-off boundaries are based on rcssserver 19
    // 中文：这些基于 rcssserver 19 的权衡边界
    const double REF[11] = {
        1.3,   // 0: realSpeedMax     (~1.0 - 1.5)
        65.0,  // 1: staminaIncMax    (~35 - 80)
        0.030, // 2: kickPowerRate    (~0.020 - 0.035)
        12.0,  // 3: inertiaMoment    (~2 - 12, lower = better)
        0.4,   // 4: playerSize       (~0.15 - 0.50)
        0.5,   // 5: playerDecay      (~0.3 - 0.6)
        1.0,   // 6: kickableMargin   (~0.5 - 1.2)
        0.5,   // 7: kickRand         (~0.0 - 0.5, lower = better)
        0.5,   // 8: foulDetectProb   (~0.1 - 0.7)
        1.1,   // 9: effortMax        (~0.8 - 1.2)
        1.2,   // 10: catchAreaStretch(~1.0 - 1.3)
    };

    // Extract normalized value
    // 中文：提取归一化数值
    double v[11];
    v[0]  = type->realSpeedMax()           / REF[0];
    v[1]  = type->staminaIncMax()          / REF[1];
    v[2]  = type->kickPowerRate()          / REF[2];
    v[3]  = std::max( 0.0, ( REF[3] - type->inertiaMoment() ) / REF[3] );
    // lower = better
    // 中文：越小越好
    v[4]  = type->playerSize()             / REF[4];
    v[5]  = type->playerDecay()            / REF[5];
    v[6]  = type->kickableMargin()         / REF[6];
    v[7]  = std::max( 0.0, ( REF[7] - type->kickRand() ) / REF[7] );
    // lower = better
    // 中文：越小越好
    v[8]  = type->foulDetectProbability()  / REF[8];
    v[9]  = type->effortMax()              / REF[9];
    v[10] = type->catchAreaLengthStretch() / REF[10];

    // Compute weighted score
    // 中文：计算加权分数
    double score = 0.0;
    for ( int i = 0; i < 11; ++i )
    {
        score += W[pos_cat][i] * v[i];
    }

    return score;
}

/*-------------------------------------------------------------------*/
/*!
  Select the best player type for a specific position.
  Evaluates all candidates using position-specific weight vectors
  derived from FM database analysis, then picks the highest-scoring type.
*/
int
SampleCoach::getBestTypeForPosition( const int unum,
                                      PlayerTypePtrCont & candidates )
{
    if ( candidates.empty() )
    {
        return Hetero_Unknown;
    }

    const int pos_cat = getPositionCategory( unum );

    // Score all candidates
    // 中文：对所有候选评分
    double best_score = -1.0;
    PlayerTypePtrCont::iterator best_it = candidates.end();

    for ( PlayerTypePtrCont::iterator it = candidates.begin();
          it != candidates.end();
          ++it )
    {
        double s = scoreTypeForPosition( *it, pos_cat );

        std::fprintf( stderr,
                      "    [unum=%d cat=%d] type %d: score=%.4f"
                      " (spd=%.3f stam=%.1f kPR=%.4f inert=%.1f size=%.2f)"
                      "\n",
                      unum, pos_cat, (*it)->id(), s,
                      (*it)->realSpeedMax(),
                      (*it)->staminaIncMax(),
                      (*it)->kickPowerRate(),
                      (*it)->inertiaMoment(),
                      (*it)->playerSize() );

        if ( s > best_score )
        {
            best_score = s;
            best_it = it;
        }
    }

    if ( best_it != candidates.end() )
    {
        int id = (*best_it)->id();
        std::fprintf( stderr,
                      "  >> unum %d (cat %d) -> type %d (score=%.4f)\n",
                      unum, pos_cat, id, best_score );
        candidates.erase( best_it );
        return id;
    }

    return Hetero_Unknown;
}

/*-------------------------------------------------------------------*/
/*!

  \brief broadcast player-type assignments via freeform message
  中文：以 freeform 消息广播全队球员类型分配表
*/
void
SampleCoach::sayPlayerTypes()
{
    /*
      format:
      "(player_types (1 0) (2 1) (3 2) (4 3) (5 4) (6 5) (7 6) (8 -1) (9 0) (10 1) (11 2))"
      ->
      (say (freeform "(player_type ...)"))
    */

    static GameTime s_last_send_time( 0, 0 );

    if ( ! config().useFreeform() )
    {
        return;
    }

    if ( ! world().canSendFreeform() )
    {
        return;
    }

    int analyzed_count = 0;

    for ( int unum = 1; unum <= 11; ++unum )
    {
        const int id = world().theirPlayerTypeId( unum );

        if ( id != M_opponent_player_types[unum - 1] )
        {
            M_opponent_player_types[unum - 1] = id;

            if ( id != Hetero_Unknown )
            {
                ++analyzed_count;
            }
        }
    }

    if ( analyzed_count == 0 )
    {
        return;
    }

    std::string msg;
    msg.reserve( 128 );

    msg = "(player_types ";

    for ( int unum = 1; unum <= 11; ++unum )
    {
        char buf[8];
        snprintf( buf, 8, "(%d %d)",
                  unum, M_opponent_player_types[unum - 1] );
        msg += buf;
    }

    msg += ")";

    doSayFreeform( msg );

    s_last_send_time = world().time();

    std::cout << config().teamName()
              << " coach: "
              << world().time()
              << " sent freeform " << msg
              << std::endl;
}

/*-------------------------------------------------------------------*/
/*!

  \brief send remaining team-graphic tiles (xpm) to the monitor
  中文：向监视器分批发送尚未确认的队伍贴图瓦片
*/
void
SampleCoach::sendTeamGraphic()
{
    int count = 0;
    for ( TeamGraphic::Map::const_reverse_iterator tile = M_team_graphic.tiles().rbegin();
          tile != M_team_graphic.tiles().rend();
          ++tile )
    {
        if ( teamGraphicOKSet().find( tile->first ) == teamGraphicOKSet().end() )
        {
            if ( ! doTeamGraphic( tile->first.first,
                                  tile->first.second,
                                  M_team_graphic ) )
            {
                break;
            }
            ++count;
        }
    }

    if ( count > 0 )
    {
        std::cout << config().teamName()
                  << " coach: "
                  << world().time()
                  << " send team_graphic " << count << " tiles"
                  << std::endl;
    }
}

//////////////////////////////////////////////////////////////////////
// MatchLogger implementation
// 中文：MatchLogger 实现
//////////////////////////////////////////////////////////////////////

SampleCoach::MatchLogger::~MatchLogger()
{
    // 中文：析构兜底——如果进程正常退出但 close() 未被调用，
    // 自动补全 JSON 闭合标签，防止文件截断。
    if ( opened )
    {
        log << "\n  ],\n";
        log << "  \"totalCycles\": " << M_last_written_cycle << ",\n";
        log << "  \"note\": \"closed by destructor (abnormal exit)\"\n";
        log << "}\n";
        log.flush();
        log.close();
        opened = false;
        std::cerr << " coach: [MatchLogger] WARNING: destructor closed unclosed log"
                  << std::endl;
    }
}

void
SampleCoach::MatchLogger::open( const std::string& team_name )
{
    log.open( "match_log.json" );
    if ( log.is_open() )
    {
        log << "{\n";
        log << "  \"teamName\": \"" << team_name << "\",\n";
        log << "  \"snapshots\": [\n";
        opened = true;
        M_last_flush_cycle = 0;
        M_last_written_cycle = -1;
        log.flush();  // 中文：确保文件头立即写入磁盘
        std::cout << team_name
                  << " coach: JSON match log started -> match_log.json"
                  << std::endl;
    }
}

void
SampleCoach::MatchLogger::close( int final_cycle )
{
    if ( ! opened ) return;
    log << "\n  ],\n";
    log << "  \"totalCycles\": " << final_cycle << "\n";
    log << "}\n";
    log.flush();  // 中文：确保闭合标签写入磁盘
    log.close();
    opened = false;
    std::cout << " coach: JSON match log finished at cycle " << final_cycle << std::endl;
}

bool
SampleCoach::MatchLogger::detectEvent( const rcsc::CoachAgent& agent,
                                       EventType& out_event,
                                       std::string& out_str,
                                       std::string& out_detail,
                                       char& out_possession )
{
    const GlobalWorldModel& wm = agent.world();
    GameMode::Type cur_mode = wm.gameMode().type();
    out_event = EV_NONE;
    out_str.clear();
    out_detail.clear();

    // 1. goal detection
    // 中文：1. 进球检测
    if ( cur_mode == GameMode::AfterGoal_ && prev_mode != GameMode::AfterGoal_ )
    {
        out_event = EV_GOAL;
        out_str = "goal";
        SideID goal_side = wm.gameMode().side();
        out_detail = ( goal_side == wm.ourSide() ) ? "our_goal" : "opp_goal";
        prev_mode = cur_mode;
        out_possession = 'N';
        return true;
    }

    // 2. possession detection
    // 中文：2. 球权检测
    double min_our_dist = 1e10, min_opp_dist = 1e10;
    for ( int i = 1; i <= 11; ++i )
    {
        const GlobalPlayerObject* p = wm.teammate( i );
        if ( p ) min_our_dist = std::min( min_our_dist, p->pos().dist( wm.ball().pos() ) );
        const GlobalPlayerObject* op = wm.opponent( i );
        if ( op ) min_opp_dist = std::min( min_opp_dist, op->pos().dist( wm.ball().pos() ) );
    }

    char cur_possession = 'N';
    const double POSSESSION_THRESH = 3.0;
    if ( min_our_dist < POSSESSION_THRESH && min_our_dist < min_opp_dist - 0.5 )
        cur_possession = 'O';
    else if ( min_opp_dist < POSSESSION_THRESH && min_opp_dist < min_our_dist - 0.5 )
        cur_possession = 'P';
    else if ( wm.ball().vel().r() > 1.0 )
    {
        double bvx = wm.ball().vel().x, bx = wm.ball().pos().x;
        if ( bvx < -2.0 && bx < -25 ) cur_possession = 'P';
        if ( bvx >  2.0 && bx >  25 ) cur_possession = 'O';
    }

    bool changed = false;
    if ( cur_possession != prev_possession && cur_possession != 'N' && prev_possession != 'N' )
    {
        if ( prev_possession == 'O' && cur_possession == 'P' )
        {
            out_event = EV_POSS_LOST; out_str = "possession_lost"; out_detail = "ball_lost";
            changed = true;
        }
        else if ( prev_possession == 'P' && cur_possession == 'O' )
        {
            out_event = EV_POSS_GAIN; out_str = "possession_gain"; out_detail = "ball_won";
            changed = true;
        }
    }
    prev_possession = cur_possession;
    out_possession = cur_possession;

    // 3. shoot detection (only when no other event)
    // 中文：3. 射门检测（仅在无其他事件时）
    // 收紧条件：球速 > 2.5 且距球门 < 35m 且朝向球门方向
    // 避免把普通传球/解围误判为射门（旧阈值 1.8 导致 400-500 假射门/场）
    if ( out_event == EV_NONE )
    {
        double ball_speed = wm.ball().vel().r();
        if ( ball_speed > 2.5 )
        {
            double bx = wm.ball().pos().x;
            double by = wm.ball().pos().y;
            double bvx = wm.ball().vel().x;

            // distance to nearest goal (left=52.5, right=52.5)
            // 中文：距最近球门的距离
            double dist_to_goal_l = std::sqrt( std::pow( bx + 52.5, 2 ) + std::pow( by, 2 ) );
            double dist_to_goal_r = std::sqrt( std::pow( bx - 52.5, 2 ) + std::pow( by, 2 ) );
            double min_dist_to_goal = std::min( dist_to_goal_l, dist_to_goal_r );

            // angle check: ball moving toward the nearer goal
            // 中文：角度检查——球朝向较近的球门方向
            bool toward_goal = false;
            if ( dist_to_goal_l < dist_to_goal_r && bvx < -0.5 )
                toward_goal = true;  // closer to left goal, moving left
            else if ( dist_to_goal_r <= dist_to_goal_l && bvx > 0.5 )
                toward_goal = true;  // closer to right goal, moving right

            if ( min_dist_to_goal < 35.0 && toward_goal )
            {
                out_event = EV_SHOT;
                out_str = "shot";
                out_detail = ( bvx > 0 ) ? "our_shot" : "opp_shot";
                changed = true;
            }
        }
    }

    // 4. set-play detection (edge-triggered: only on mode transition)
    // 中文：4. 定位球检测（边沿触发：仅在模式跳变时记录一次）
    // 旧逻辑每个 cycle 都触发，导致定位球期间产生大量重复事件
    // 新逻辑：仅当 prev_mode 不是定位球模式且 cur_mode 是定位球模式时触发
    if ( out_event == EV_NONE
         && cur_mode != GameMode::PlayOn
         && cur_mode != GameMode::BeforeKickOff
         && cur_mode != GameMode::AfterGoal_
         && cur_mode != GameMode::TimeOver
         && cur_mode != GameMode::FirstHalfOver )
    {
        // check if prev_mode was a "non-set-play" state
        // 中文：检查 prev_mode 是否不是定位球状态
        bool prev_was_set_play = ( prev_mode == GameMode::FreeKick_
                                   || prev_mode == GameMode::FreeKickFault_
                                   || prev_mode == GameMode::GoalKick_
                                   || prev_mode == GameMode::CornerKick_
                                   || prev_mode == GameMode::KickIn_
                                   || prev_mode == GameMode::OffSide_
                                   || prev_mode == GameMode::IndFreeKick_
                                   || prev_mode == GameMode::KickOff_
                                   || prev_mode == GameMode::PenaltyKick_ );

        // only fire on transition into set-play
        // 中文：仅在进入定位球状态时触发
        if ( ! prev_was_set_play )
        {
            switch ( cur_mode )
            {
                case GameMode::FreeKick_:      out_event = EV_SET_PLAY; out_str = "set_play"; out_detail = "free_kick"; changed = true; break;
                case GameMode::FreeKickFault_: out_event = EV_SET_PLAY; out_str = "set_play"; out_detail = "free_kick_fault"; changed = true; break;
                case GameMode::GoalKick_:      out_event = EV_SET_PLAY; out_str = "set_play"; out_detail = "goal_kick"; changed = true; break;
                case GameMode::CornerKick_:    out_event = EV_SET_PLAY; out_str = "set_play"; out_detail = "corner_kick"; changed = true; break;
                case GameMode::KickIn_:        out_event = EV_SET_PLAY; out_str = "set_play"; out_detail = "kick_in"; changed = true; break;
                case GameMode::OffSide_:       out_event = EV_SET_PLAY; out_str = "set_play"; out_detail = "offside"; changed = true; break;
                case GameMode::IndFreeKick_:   out_event = EV_SET_PLAY; out_str = "set_play"; out_detail = "indirect_free_kick"; changed = true; break;
                case GameMode::KickOff_:       out_event = EV_SET_PLAY; out_str = "set_play"; out_detail = "kick_off"; changed = true; break;
                default: break;
            }
        }
    }

    prev_mode = cur_mode;
    return changed;
}

void
SampleCoach::MatchLogger::writeSnapshot( const rcsc::CoachAgent& agent,
                                         EventType event,
                                         const std::string& event_str,
                                         const std::string& event_detail,
                                         char possession )
{
    const GlobalWorldModel& wm = agent.world();
    SideID our_side = wm.ourSide();
    GameMode::Type cur_mode = wm.gameMode().type();
    const int cur_cycle = wm.time().cycle();

    // ---- cycle dedup guard ----
    // 中文：---- 周期去重守卫 ----
    // 哨响后服务端在裁判重定位期间持续发送时钟冻结的 see_global，
    // 导致同一 cycle 被反复调用 writeSnapshot。去重：跳过已写入的周期。
    if ( cur_cycle <= M_last_written_cycle )
    {
        return;
    }

    // ---- filtering logic ----
    // 中文：---- 过滤逻辑 ----

    // Skip BeforeKickOff (wait for match to actually start)
    // 中文：跳过 BeforeKickOff（等比赛真正开始）
    if ( cur_mode == GameMode::BeforeKickOff )
    {
        return;
    }

    // Record first kick-off
    // 中文：记录第一次开球
    if ( ! kickoff_seen && cur_mode == GameMode::KickOff_ )
    {
        kickoff_seen = true;
    }

    // If kick-off not yet seen, don't write
    // 中文：如果还没看到开球，不写
    if ( ! kickoff_seen )
    {
        return;
    }

    // AfterGoal_: write only the first cycle after a goal (reduce duplicates during celebration)
    // 中文：AfterGoal_ 只写进球后第一个 cycle（减少庆祝期间重复）
    if ( cur_mode == GameMode::AfterGoal_
         && last_written_mode == GameMode::AfterGoal_ )
    {
        prev_mode = cur_mode;
        last_written_mode = cur_mode;
        return;
    }

    // ---- write snapshot ----
    // 中文：---- 写快照 ----

    if ( ! first_snapshot ) log << ",\n";
    first_snapshot = false;

    log << "  {\n";
    log << "    \"cycle\": " << wm.time().cycle() << ",\n";

    // Match state
    // 中文：比赛状态
    const char* mode_str = "PlayOn";
    switch ( cur_mode )
    {
        case GameMode::TimeOver:       mode_str = "TimeOver"; break;
        case GameMode::KickOff_:       mode_str = "KickOff_"; break;
        case GameMode::KickIn_:        mode_str = "KickIn_"; break;
        case GameMode::FreeKick_:      mode_str = "FreeKick_"; break;
        case GameMode::CornerKick_:    mode_str = "CornerKick_"; break;
        case GameMode::GoalKick_:      mode_str = "GoalKick_"; break;
        case GameMode::AfterGoal_:     mode_str = "AfterGoal_"; break;
        case GameMode::OffSide_:       mode_str = "OffSide_"; break;
        case GameMode::PenaltyKick_:   mode_str = "PenaltyKick_"; break;
        case GameMode::FirstHalfOver:  mode_str = "FirstHalfOver"; break;
        case GameMode::IndFreeKick_:   mode_str = "IndFreeKick_"; break;
        default: break;
    }
    log << "    \"mode\": \"" << mode_str << "\",\n";

    // Possessing side
    // 中文：控球方
    const char* poss_str = "none";
    if ( possession == 'O' ) poss_str = "our";
    else if ( possession == 'P' ) poss_str = "opp";
    log << "    \"possession\": \"" << poss_str << "\",\n";

    // Score
    // 中文：比分
    int our_score = ( our_side == RIGHT ) ? wm.gameMode().scoreRight() : wm.gameMode().scoreLeft();
    int opp_score = ( our_side == RIGHT ) ? wm.gameMode().scoreLeft() : wm.gameMode().scoreRight();
    log << "    \"score\": { \"our\": " << our_score << ", \"opp\": " << opp_score << " },\n";

    // Events
    // 中文：事件
    if ( event != EV_NONE )
    {
        log << "    \"event\": \"" << event_str << "\",\n";
        log << "    \"eventDetail\": \"" << event_detail << "\",\n";
    }

    // Ball
    // 中文：球
    log << "    \"ball\": { \"x\": " << std::fixed << std::setprecision( 2 )
        << wm.ball().pos().x
        << ", \"y\": " << wm.ball().pos().y
        << ", \"vx\": " << wm.ball().vel().x
        << ", \"vy\": " << wm.ball().vel().y << " },\n";

    // Ball-holder detection (player within kickable range of ball)
    // 中文：持球者检测（距离球 < 可踢范围的球员）
    {
        int holder_unum = 0;
        const char* holder_team = "none";
        double min_dist = 1.2;
        // Approximate kickable_area
        // 中文：近似 kickable_area

        for ( int i = 1; i <= 11; ++i )
        {
            const GlobalPlayerObject* tm = wm.teammate( i );
            if ( tm )
            {
                double d = tm->pos().dist( wm.ball().pos() );
                if ( d < min_dist )
                {
                    min_dist = d;
                    holder_unum = tm->unum();
                    holder_team = "our";
                }
            }
            const GlobalPlayerObject* op = wm.opponent( i );
            if ( op )
            {
                double d = op->pos().dist( wm.ball().pos() );
                if ( d < min_dist )
                {
                    min_dist = d;
                    holder_unum = op->unum();
                    holder_team = "opp";
                }
            }
        }

        if ( holder_unum > 0 )
        {
            log << "    \"ballHolder\": { \"team\": \"" << holder_team
                << "\", \"unum\": " << holder_unum << " },\n";
        }
    }

    // Player positions (all 22 players recorded each cycle)
    // 中文：球员位置（每 cycle 都记录全部22人）
    log << "    \"ourPlayers\": [\n";
    writePlayersArray( log, agent, true );
    log << "    ],\n";
    log << "    \"oppPlayers\": [\n";
    writePlayersArray( log, agent, false );
    log << "    ]\n";
    log << "  }";

    // 中文：每写完一个完整快照后立即 flush，防止进程异常退出时数据丢失
    // 每 100 个 cycle 强制 flush 一次（减少 I/O 开销）
    if ( cur_cycle - M_last_flush_cycle >= 100 || cur_cycle % 500 == 0 )
    {
        log.flush();
        M_last_flush_cycle = cur_cycle;
    }

    M_last_written_cycle = cur_cycle;
    last_written_mode = cur_mode;
}

void
SampleCoach::MatchLogger::writePlayersArray( std::ofstream& os,
                                             const rcsc::CoachAgent& agent,
                                             bool our_team )
{
    const GlobalWorldModel& wm = agent.world();
    bool first = true;

    for ( int unum = 1; unum <= 11; ++unum )
    {
        const GlobalPlayerObject* p = our_team ? wm.teammate( unum ) : wm.opponent( unum );
        if ( ! p ) continue;

        if ( ! first ) os << ",\n";
        first = false;

        os << "      { \"u\": " << p->unum()
           << ", \"x\": " << std::fixed << std::setprecision( 2 ) << p->pos().x
           << ", \"y\": " << p->pos().y
           << ", \"b\": " << static_cast<int>( p->body().degree() );

        // Recovery value (stamina recovery rate observable by coach)
        // 中文：恢复值（教练可观测的体力恢复率）
        if ( our_team )
        {
            os << ", \"r\": " << std::setprecision( 3 ) << p->recovery();
        }

        // Action flag
        // 中文：动作标记
        if ( p->kicked() )
        {
            os << ", \"k\": 1";
        }
        if ( p->isTackling() )
        {
            os << ", \"t\": 1";
        }

        os << " }";
    }
    os << "\n";
}

bool
SampleCoach::MatchLogger::isGameOver( const rcsc::CoachAgent& agent )
{
    const GlobalWorldModel& wm = agent.world();
    const int cycle = wm.time().cycle();
    const GameMode::Type mode = wm.gameMode().type();

    // 1. TimeOver = 全场结束（最可靠的信号）
    // 中文：TimeOver = 全场结束
    if ( mode == GameMode::TimeOver )
    {
        return true;
    }

    // 2. FirstHalfOver + 下半场已过半（防止中场休息误判为结束）
    // 中文：FirstHalfOver 仅在上半场结束时触发，不应关闭日志
    // （半场结束后还有下半场，日志应继续）

    // 3. 安全网：超过 6500 周期强制结束（标准比赛 6000 周期 + 加时赛余量）
    // 中文：安全网：超过 6500 周期强制结束
    if ( cycle > 6500 )
    {
        return true;
    }

    // 4. 比赛结束后裁判停止发 think：cycle 停滞 + 长时间无新数据
    // 中文：cycle 停滞检测：如果 cycle > 6000 且处于非活跃模式
    if ( cycle > 6000
         && mode != GameMode::PlayOn
         && mode != GameMode::BeforeKickOff
         && mode != GameMode::KickOff_ )
    {
        return true;
    }

    return false;
}
