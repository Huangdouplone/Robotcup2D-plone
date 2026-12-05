// -*-c++-*-

/*!
  \file strategy.cpp
  \brief 全队策略管理器源文件
*/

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
 * 文件：strategy.cpp
 * 作用：Strategy 类的实现，负责全队阵型加载、角色分配、战术情境判断。
 * 所属子系统：策略层（Strategy），介于全局决策与球员角色层之间。
 * 关键类/函数：
 *   - Strategy::init()：初始化策略管理器，读取配置目录下的阵型文件。
 *   - Strategy::read()：读取指定配置目录中的所有阵型文件。
 *   - Strategy::update()：每周期更新当前情境（SituationType）与球员位置/角色分配。
 *   - Strategy::createRole()：根据球员号码创建对应的战术角色（SoccerRole 子类）。
 *   - Strategy::getPosition() / getPositionType()：查询球员的阵型位置与左右倾向。
 *   - Strategy::getTacticalRole()：查询动态战术角色（由 TacticalContext 评估）。
 *   - Strategy::getDefensiveCenter() / get_ball_area()：静态工具函数，计算防守重心与球区域。
 * 关键设计点：
 *   - 单例模式：全局唯一策略管理器，通过 Strategy::i() 访问。
 *   - 多套阵型：根据比赛情境（开球、正常、进攻、防守、定位球等）切换不同阵型。
 *   - 角色工厂：通过注册的 SoccerRole 创建器，将阵型中的角色名映射到具体角色类。
 *   - 去中心化：Strategy 本身不持有任何全局状态（除单例外），所有决策基于传入的 WorldModel。
 *   - 球员位置缓存：每周期更新 M_positions / M_position_types，供角色层查询。
 */

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "strategy.h"

#include "soccer_role.h"


#ifndef USE_GENERIC_FACTORY
#include "role_sample.h"

#include "role_center_back.h"
#include "role_center_forward.h"
#include "role_defensive_half.h"
#include "role_goalie.h"
#include "role_offensive_half.h"
#include "role_side_back.h"
#include "role_side_forward.h"
#include "role_side_half.h"

#include "role_keepaway_keeper.h"
#include "role_keepaway_taker.h"

#include <rcsc/formation/formation_static.h>
#include <rcsc/formation/formation_dt.h>
#endif

#include <rcsc/player/intercept_table.h>
#include <rcsc/player/world_model.h>

#include <rcsc/common/logger.h>
#include <rcsc/common/server_param.h>
#include <rcsc/common/file_codec.h>
#include <rcsc/param/cmd_line_parser.h>
#include <rcsc/param/param_map.h>
#include <rcsc/game_mode.h>

#include <set>
#include <fstream>
#include <sstream>
#include <iostream>
#include <cstdio>

#include "fm_params.h"
#include "stamina_manager.h"
#include "tactical_helpers.h"

using namespace rcsc;

/*-------------------------------------------------------------------*/
/*!
  \brief 将球员号码映射到 FM 位置类别 (4-2-3-1 阵型)
*/
static int
getPositionCategoryFromUnum( const int unum )
{
    if ( unum == 1 ) return fm::POS_GK;
    if ( unum == 2 || unum == 3 ) return fm::POS_CB;
    if ( unum == 4 || unum == 5 ) return fm::POS_SB;
    if ( unum == 6 ) return fm::POS_DM;
    if ( unum == 7 || unum == 8 ) return fm::POS_OH;
    if ( unum == 9 || unum == 10 ) return fm::POS_SF;
    if ( unum == 11 ) return fm::POS_CF;
    return fm::POS_OH; // default
}

const std::string Strategy::BEFORE_KICK_OFF_CONF = "before-kick-off.conf";
const std::string Strategy::NORMAL_FORMATION_CONF = "normal-formation.conf";
const std::string Strategy::DEFENSE_FORMATION_CONF = "defense-formation.conf";
const std::string Strategy::OFFENSE_FORMATION_CONF = "offense-formation.conf";
const std::string Strategy::GOAL_KICK_OPP_FORMATION_CONF = "goal-kick-opp.conf";
const std::string Strategy::GOAL_KICK_OUR_FORMATION_CONF = "goal-kick-our.conf";
const std::string Strategy::GOALIE_CATCH_OPP_FORMATION_CONF = "goalie-catch-opp.conf";
const std::string Strategy::GOALIE_CATCH_OUR_FORMATION_CONF = "goalie-catch-our.conf";
const std::string Strategy::KICKIN_OUR_FORMATION_CONF = "kickin-our-formation.conf";
const std::string Strategy::SETPLAY_OPP_FORMATION_CONF = "setplay-opp-formation.conf";
const std::string Strategy::SETPLAY_OUR_FORMATION_CONF = "setplay-our-formation.conf";
const std::string Strategy::INDIRECT_FREEKICK_OPP_FORMATION_CONF = "indirect-freekick-opp-formation.conf";
const std::string Strategy::INDIRECT_FREEKICK_OUR_FORMATION_CONF = "indirect-freekick-our-formation.conf";
// 中文：直接任意球专用阵型文件名（注意：文件名用 "direct-freekick-" 前缀，与间接任意球 "indirect-freekick-" 区分）
const std::string Strategy::DIRECT_FREEKICK_OUR_FORMATION_CONF = "direct-freekick-our-formation.conf";
const std::string Strategy::DIRECT_FREEKICK_OPP_FORMATION_CONF = "direct-freekick-opp-formation.conf";
// 中文：对方界外球专用阵型文件名
const std::string Strategy::KICKIN_OPP_FORMATION_CONF = "kickin-opp-formation.conf";
const std::string Strategy::CORNERKICK_OUR_FORMATION_CONF = "corner-kick-our-formation.conf";
const std::string Strategy::CORNERKICK_OPP_FORMATION_CONF = "corner-kick-opp-formation.conf";


/*-------------------------------------------------------------------*/
/*!
  \brief constructor: init role/formation factories and per-player tables
  中文：构造函数：初始化角色/阵型工厂与全队号码表
*/
Strategy::Strategy()
    : M_goalie_unum( Unum_Unknown ),
      M_current_situation( Normal_Situation ),
      M_situation_change_count( 0 ),
      // v5.1: hysteresis counter
      // 中文：v5.1：磁滞计数器
      M_role_number( 11, 0 ),
      M_position_types( 11, Position_Center ),
      M_positions( 11 )
{
#ifndef USE_GENERIC_FACTORY
    //
    // role
    // 中文：角色
    //

    M_role_factory[RoleGoalie::name()] = &RoleGoalie::create;
    M_role_factory[RoleCenterBack::name()] = &RoleCenterBack::create;
    M_role_factory[RoleSideBack::name()] = &RoleSideBack::create;
    M_role_factory[RoleDefensiveHalf::name()] = &RoleDefensiveHalf::create;
    M_role_factory[RoleOffensiveHalf::name()] = &RoleOffensiveHalf::create;
    M_role_factory[RoleSideHalf::name()] = &RoleSideHalf::create;
    M_role_factory[RoleSideForward::name()] = &RoleSideForward::create;
    M_role_factory[RoleCenterForward::name()] = &RoleCenterForward::create;

    // Keepaway training
    // 中文：保持距离训练（keepaway）
    M_role_factory[RoleKeepawayKeeper::name()] = &RoleKeepawayKeeper::create;
    M_role_factory[RoleKeepawayTaker::name()] = &RoleKeepawayTaker::create;

    //
    // Formation
    // 中文：阵型
    //

    M_formation_factory[FormationStatic::name()] = &FormationStatic::create;
    M_formation_factory[FormationDT::name()] = &FormationDT::create;
#endif

    for ( size_t i = 0; i < M_role_number.size(); ++i )
    {
        M_role_number[i] = i + 1;
    }
}

/*-------------------------------------------------------------------*/
/*!
  \brief singleton accessor
  中文：单例访问
*/
Strategy &
Strategy::instance()
{
    static Strategy s_instance;
    return s_instance;
}

/*-------------------------------------------------------------------*/
/*!
  \brief parse command line options into the HELIOS_base param map
  中文：解析命令行选项到 HELIOS_base 参数表
*/
bool
Strategy::init( CmdLineParser & cmd_parser )
{
    ParamMap param_map( "HELIOS_base options" );

    // std::string fconf;
    //param_map.add()
    //    ( "fconf", "", &fconf, "另一个阵型文件" );

    //
    //
    //

    if ( cmd_parser.count( "help" ) > 0 )
    {
        param_map.printHelp( std::cout );
        return false;
    }

    //
    //
    //

    cmd_parser.parse( param_map );

    return true;
}

/*-------------------------------------------------------------------*/
/*!
  \brief load ALL formation conf files (normal/defense/offense/set plays/...)
  中文：加载全部阵型配置文件（普通/防守/进攻/各类定位球专用阵型）

  普通阵型加载失败则整体失败；专用阵型失败由 readOptionalFormation
  兜底回退，不阻断启动。
*/
bool
Strategy::read( const std::string & formation_dir )
{
    static bool s_initialized = false;

    if ( s_initialized )
    {
        std::cerr << __FILE__ << ' ' << __LINE__ << ": already initialized."
                  << std::endl;
        return false;
    }

    std::string configpath = formation_dir;
    if ( ! configpath.empty()
         && configpath[ configpath.length() - 1 ] != '/' )
    {
        configpath += '/';
    }

    // Before kick-off
    // 中文：开球前
    M_before_kick_off_formation = readFormation( configpath + BEFORE_KICK_OFF_CONF );
    if ( ! M_before_kick_off_formation )
    {
        std::cerr << "Failed to read before_kick_off formation" << std::endl;
        return false;
    }

    ///////////////////////////////////////////////////////////
    M_normal_formation = readFormation( configpath + NORMAL_FORMATION_CONF );
    if ( ! M_normal_formation )
    {
        std::cerr << "Failed to read normal formation" << std::endl;
        return false;
    }

    M_defense_formation = readFormation( configpath + DEFENSE_FORMATION_CONF );
    if ( ! M_defense_formation )
    {
        std::cerr << "Failed to read defense formation" << std::endl;
        return false;
    }

    M_offense_formation = readFormation( configpath + OFFENSE_FORMATION_CONF );
    if ( ! M_offense_formation )
    {
        std::cerr << "Failed to read offense formation" << std::endl;
        return false;
    }

    readOptionalFormation( M_goal_kick_opp_formation,
                            configpath + GOAL_KICK_OPP_FORMATION_CONF,
                            "goal kick opp" );

    readOptionalFormation( M_goal_kick_our_formation,
                            configpath + GOAL_KICK_OUR_FORMATION_CONF,
                            "goal kick our" );

    readOptionalFormation( M_goalie_catch_opp_formation,
                            configpath + GOALIE_CATCH_OPP_FORMATION_CONF,
                            "goalie catch opp" );

    readOptionalFormation( M_goalie_catch_our_formation,
                            configpath + GOALIE_CATCH_OUR_FORMATION_CONF,
                            "goalie catch our" );

    readOptionalFormation( M_kickin_our_formation,
                            configpath + KICKIN_OUR_FORMATION_CONF,
                            "kick-in our" );

    readOptionalFormation( M_setplay_opp_formation,
                            configpath + SETPLAY_OPP_FORMATION_CONF,
                            "setplay opp" );

    readOptionalFormation( M_setplay_our_formation,
                            configpath + SETPLAY_OUR_FORMATION_CONF,
                            "setplay our" );

    readOptionalFormation( M_indirect_freekick_opp_formation,
                            configpath + INDIRECT_FREEKICK_OPP_FORMATION_CONF,
                            "indirect free-kick opp" );

    readOptionalFormation( M_indirect_freekick_our_formation,
                            configpath + INDIRECT_FREEKICK_OUR_FORMATION_CONF,
                            "indirect free-kick our" );

    //
    // Direct free kick (our/opp) — 激活原孤儿文件 direct-freekick-*.conf
    // 中文：直接任意球专用阵型（加载安全兜底，失败回退到通用 setplay）
    //
    readOptionalFormation( M_direct_freekick_our_formation,
                            configpath + DIRECT_FREEKICK_OUR_FORMATION_CONF,
                            "direct free-kick our" );

    readOptionalFormation( M_direct_freekick_opp_formation,
                            configpath + DIRECT_FREEKICK_OPP_FORMATION_CONF,
                            "direct free-kick opp" );

    //
    // Opponent kick-in — 激活原孤儿文件 kickin-opp-formation.conf
    // 中文：对方界外球专用阵型（加载安全兜底，失败回退到通用 setplay_opp）
    //
    readOptionalFormation( M_kickin_opp_formation,
                            configpath + KICKIN_OPP_FORMATION_CONF,
                            "kick-in opp" );

    //
    // corner kick (our attacking corner / opponent corner)
    // 中文：角球（我方进攻角球 / 对方角球）
    // Note: active formation dir is data/formations-dt/ (see data/start config_dir).
    // 中文：注意：活动阵型目录是 data/formations-dt/（参见 data/start config_dir）。
    // Valid DT-format file corner-kick-our-formation.conf /
    // 中文：有效的 DT 格式文件 corner-kick-our-formation.conf /
    // corner-kick-opp-formation.conf already exists; they are merely
    // 中文：corner-kick-opp-formation.conf 已经存在；它们只是
    // Never loaded before. Load them now so CornerKick_ can use the dedicated
    // 中文：从未被加载过。我们现在加载它们，以便 CornerKick_ 使用专用的
    // corner-kick formation, instead of falling back to kick-in formation.
    // 中文：角球阵型，而不是回退到踢入阵型。
    //
    readOptionalFormation( M_cornerkick_our_formation,
                            configpath + CORNERKICK_OUR_FORMATION_CONF,
                            "corner kick our" );

    readOptionalFormation( M_cornerkick_opp_formation,
                            configpath + CORNERKICK_OPP_FORMATION_CONF,
                            "corner kick opp" );


    s_initialized = true;
    return true;
}

/*-------------------------------------------------------------------*/
/*!
  \brief read one formation file: parse type, verify roles and goalie unum
  中文：读取单个阵型文件：解析类型、校验角色名与门将号码

  逐号码校验角色名可实例化；Savior/Goalie 角色行用于确定并
  校验 M_goalie_unum 的一致性，任何一项失败即放弃该阵型。
*/
Formation::Ptr
Strategy::readFormation( const std::string & filepath )
{
    Formation::Ptr f;

    // 发布伪装 v2（§49）：formations-dt 阵型 conf 经 load_text_file
    // 透明解码（PLCF 编码/明文双兼容），此后按文本流解析，行为不变。
    std::string formation_content;
    if ( ! rcsc::load_text_file( filepath, formation_content ) )
    {
        std::cerr << __FILE__ << ':' << __LINE__ << ':'
                  << " ***ERROR*** failed to open file [" << filepath << "]"
                  << std::endl;
        return f;
    }

    std::istringstream fin( formation_content );

    std::string temp, type;
    fin >> temp >> type;
    // Read training method type name
    // 中文：读取训练方法类型名称
    fin.seekg( 0 );

    f = createFormation( type );

    if ( ! f )
    {
        std::cerr << __FILE__ << ':' << __LINE__ << ':'
                  << " ***ERROR*** failed to create formation [" << filepath << "]"
                  << std::endl;
        return f;
    }

    //
    // Read data from file
    // 中文：从文件读取数据
    //
    if ( ! f->read( fin ) )
    {
        std::cerr << __FILE__ << ':' << __LINE__ << ':'
                  << " ***ERROR*** failed to read formation [" << filepath << "]"
                  << std::endl;
        f.reset();
        return f;
    }


    //
    // Check role name
    // 中文：检查角色名称
    //
    for ( int unum = 1; unum <= 11; ++unum )
    {
        const std::string role_name = f->getRoleName( unum );
        if ( role_name == "Savior"
             || role_name == "Goalie" )
        {
            if ( M_goalie_unum == Unum_Unknown )
            {
                M_goalie_unum = unum;
            }

            if ( M_goalie_unum != unum )
            {
                std::cerr << __FILE__ << ':' << __LINE__ << ':'
                          << " ***ERROR*** Illegal goalie's uniform number"
                          << " read unum=" << unum
                          << " expected=" << M_goalie_unum
                          << std::endl;
                f.reset();
                return f;
            }
        }


#ifdef USE_GENERIC_FACTORY
        SoccerRole::Ptr role = SoccerRole::create( role_name );
        if ( ! role )
        {
            std::cerr << __FILE__ << ':' << __LINE__ << ':'
                      << " ***ERROR*** Unsupported role name ["
                      << role_name << "] is appered in ["
                      << filepath << "]" << std::endl;
            f.reset();
            return f;
        }
#else
        if ( M_role_factory.find( role_name ) == M_role_factory.end() )
        {
            std::cerr << __FILE__ << ':' << __LINE__ << ':'
                      << " ***ERROR*** Unsupported role name ["
                      << role_name << "] is appered in ["
                      << filepath << "]" << std::endl;
            f.reset();
            return f;
        }
#endif
    }

    return f;
}

/*-------------------------------------------------------------------*/
/*!
  \brief instantiate a formation object by its type name
  中文：按类型名实例化阵型对象（Static/DT 等工厂分发）
*/
Formation::Ptr
Strategy::createFormation( const std::string & type_name ) const
{
    Formation::Ptr f;

#ifdef USE_GENERIC_FACTORY
    f = Formation::create( type_name );
#else
    FormationFactory::const_iterator creator = M_formation_factory.find( type_name );
    if ( creator == M_formation_factory.end() )
    {
        std::cerr << __FILE__ << ": " << __LINE__
                  << " ***ERROR*** unsupported formation type ["
                  << type_name << "]"
                  << std::endl;
        return f;
    }
    f = creator->second();
#endif

    if ( ! f )
    {
        std::cerr << __FILE__ << ": " << __LINE__
                  << " ***ERROR*** unsupported formation type ["
                  << type_name << "]"
                  << std::endl;
    }

    return f;
}

/*-------------------------------------------------------------------*/
/*!
  \brief 非关键阵型加载失败时的安全兜底。
  中文：定位球/角球/界外球/门将接球等专用阵型若读取失败，不终止球队，
  而是回退到已加载成功的普通阵型并输出告警日志。
*/
bool
Strategy::readOptionalFormation( rcsc::Formation::Ptr & holder,
                                 const std::string & filepath,
                                 const char * label )
{
    holder = readFormation( filepath );
    if ( ! holder )
    {
        std::cerr << "[FORMATION WARNING] " << label
                  << " [" << filepath << "] failed to load; "
                  << "falling back to NORMAL formation so the team keeps running."
                  << std::endl;
        holder = M_normal_formation; // 安全兜底（普通阵型此前已成功加载）
    }
    return true; // 非关键阵型永不致命
}

/*-------------------------------------------------------------------*/
/*!
  \brief per-cycle main update (once per cycle)
  中文：每周期主更新（每周期一次）

  顺序：更新仿生体力状态 → 情境判定（磁滞）→ 全员基准位计算。
*/
void
Strategy::update( const WorldModel & wm )
{
    static GameTime s_update_time( -1, 0 );

    if ( s_update_time == wm.time() )
    {
        return;
    }
    s_update_time = wm.time();

    // v4.0: update biomimetic stamina state (once per player per cycle)
    // 中文：v4.0: 更新仿生体力状态（每球员每周期一次）
    StaminaManager::updatePlayer( wm );

    updateSituation( wm );
    updatePosition( wm );
}

/*-------------------------------------------------------------------*/
/*!
  \brief swap the formation role numbers of two players
  中文：交换两名球员的阵型角色编号（号码互换的底层操作）
*/
void
Strategy::exchangeRole( const int unum0,
                        const int unum1 )
{
    if ( unum0 < 1 || 11 < unum0
         || unum1 < 1 || 11 < unum1 )
    {
        std::cerr << __FILE__ << ':' << __LINE__ << ':'
                  << "(exchangeRole) Illegal uniform number. "
                  << unum0 << ' ' << unum1
                  << std::endl;
        dlog.addText( Logger::TEAM,
                      __FILE__":(exchangeRole) Illegal unum. %d %d",
                      unum0, unum1 );
        return;
    }

    if ( unum0 == unum1 )
    {
        std::cerr << __FILE__ << ':' << __LINE__ << ':'
                  << "(exchangeRole) same uniform number. "
                  << unum0 << ' ' << unum1
                  << std::endl;
        dlog.addText( Logger::TEAM,
                      __FILE__":(exchangeRole) same unum. %d %d",
                      unum0, unum1 );
        return;
    }

    int role0 = M_role_number[unum0 - 1];
    int role1 = M_role_number[unum1 - 1];

    dlog.addText( Logger::TEAM,
                  __FILE__":(exchangeRole) unum=%d(role=%d) <-> unum=%d(role=%d)",
                  unum0, role0,
                  unum1, role1 );

    M_role_number[unum0 - 1] = role1;
    M_role_number[unum1 - 1] = role0;
}

/*-------------------------------------------------------------------*/
/*!

  \brief true when the role number is 2-5 (marker-type defenders)
  中文：角色编号为 2-5（中卫/边卫等盯人型）时返回 true
*/
bool
Strategy::isMarkerType( const int unum ) const
{
    int number = roleNumber( unum );

    if ( number == 2
         || number == 3
         || number == 4
         || number == 5 )
    {
        return true;
    }

    return false;
}

/*-------------------------------------------------------------------*/
/*!
  \brief create the role object for a player by formation role name
  中文：按阵型角色名为球员创建角色对象

  角色名查工厂失败时按号码返回后备角色（1 门将、2/3 中卫、
  4/5 边卫、6 后腰、7/8 前腰、9/10 边锋、11 中锋），避免球员掉线。
*/
SoccerRole::Ptr
Strategy::createRole( const int unum,
                      const WorldModel & world ) const
{
    const int number = roleNumber( unum );

    SoccerRole::Ptr role;

    if ( number < 1 || 11 < number )
    {
        std::cerr << __FILE__ << ": " << __LINE__
                  << " ***ERROR*** Invalid player number " << number
                  << std::endl;
        return role;
    }

    Formation::Ptr f = getFormation( world );
    if ( ! f )
    {
        std::cerr << __FILE__ << ": " << __LINE__
                  << " ***ERROR*** faled to create role. Null formation" << std::endl;
        return role;
    }

    const std::string role_name = f->getRoleName( number );

#ifdef USE_GENERIC_FACTORY
    role = SoccerRole::create( role_name );
#else
    RoleFactory::const_iterator factory = M_role_factory.find( role_name );
    if ( factory != M_role_factory.end() )
    {
        role = factory->second();
    }
#endif

    if ( ! role )
    {
        // Defensive fix: on failure, return fallback role to avoid disconnect.
        // 中文：防御性修复：角色创建失败时尝试返回后备角色，避免球员掉线
        std::cerr << __FILE__ << ": " << __LINE__
                  << " ***ERROR*** unsupported role name ["
                  << role_name << "] for unum=" << unum
                  << " number=" << number
                  << " cycle=" << world.time().cycle()
                  << " mode=" << world.gameMode().type()
                  << ". Attempting fallback..."
                  << std::endl;

        // Return default backup role by number
        // 中文：根据号码返回默认后备角色
        // This is much better than returning null and causing the player to drop out
        // 中文：这比返回 null 导致球员掉线要好得多
        if ( number == 1 )
        {
            role = SoccerRole::Ptr( new RoleGoalie() );
        }
        else if ( number == 2 || number == 3 )
        {
            role = SoccerRole::Ptr( new RoleCenterBack() );
        }
        else if ( number == 4 || number == 5 )
        {
            role = SoccerRole::Ptr( new RoleSideBack() );
        }
        else if ( number == 6 )
        {
            role = SoccerRole::Ptr( new RoleDefensiveHalf() );
        }
        else if ( number == 7 || number == 8 )
        {
            role = SoccerRole::Ptr( new RoleOffensiveHalf() );
        }
        else if ( number == 9 || number == 10 )
        {
            role = SoccerRole::Ptr( new RoleSideForward() );
        }
        else if ( number == 11 )
        {
            role = SoccerRole::Ptr( new RoleCenterForward() );
        }

        if ( role )
        {
            std::cerr << __FILE__ << ": " << __LINE__
                      << " Fallback role created for unum=" << unum
                      << " number=" << number
                      << std::endl;
        }
        else
        {
            std::cerr << __FILE__ << ": " << __LINE__
                      << " ***FATAL*** Could not create fallback role for unum=" << unum
                      << " number=" << number
                      << std::endl;
        }
    }
    return role;
}

/*-------------------------------------------------------------------*/
/*!
  \brief classify the situation each cycle with a 5-cycle hysteresis
  中文：逐周期情境判定（攻/防/常规），5 周期磁滞防边界翻转

  死球直接覆盖为定位球情境；PlayOn 中基于双方最快到球周期
  差值（±2 周期）产生新状态，连续 5 周期不一致才真正切换。
*/
void
Strategy::updateSituation( const WorldModel & wm )
{
    // 修复：不再每周期无条件重置为 Normal —— 那会让下方的磁滞比较
    // 永远拿 Normal 当"上一状态"，Defense/Offense 阵型切换实际失效。
    // 正确做法：仅在非 PlayOn 时直接覆盖；PlayOn 中保留上周期状态做磁滞。
    // 中文：fix: don't reset to Normal every cycle — hysteresis needs the
    // previous state, otherwise Defense/Offense formations never stick.
    if ( wm.gameMode().type() != GameMode::PlayOn )
    {
        M_situation_change_count = 0;

        if ( wm.gameMode().isPenaltyKickMode() )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": Situation PenaltyKick" );
            M_current_situation = PenaltyKick_Situation;
        }
        else if ( wm.gameMode().isOurSetPlay( wm.ourSide() ) )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": Situation OurSetPlay" );
            M_current_situation = OurSetPlay_Situation;
        }
        else
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": Situation OppSetPlay" );
            M_current_situation = OppSetPlay_Situation;
        }
        return;
    }

    // PlayOn 刚开始时，上一状态可能是定位球情境，不能带入磁滞比较
    // 中文：at PlayOn start the previous situation is a set-play type;
    // normalize it before hysteresis comparison
    if ( M_current_situation != Normal_Situation
         && M_current_situation != Defense_Situation
         && M_current_situation != Offense_Situation )
    {
        M_current_situation = Normal_Situation;
        M_situation_change_count = 0;
    }

    int self_min = wm.interceptTable()->selfReachCycle();
    int mate_min = wm.interceptTable()->teammateReachCycle();
    int opp_min = wm.interceptTable()->opponentReachCycle();
    int our_min = std::min( self_min, mate_min );

    // v5.1: Situation hysteresis — only switch after 5 consecutive cycles of new state
    // 中文：v5.1: Situation 滞回 — 新状态连续 5 周期才切换，消除边界翻转
    SituationType new_sit;
    if ( opp_min <= our_min - 2 )
        new_sit = Defense_Situation;
    else if ( our_min <= opp_min - 2 )
        new_sit = Offense_Situation;
    else
        new_sit = Normal_Situation;

    if ( new_sit != M_current_situation )
    {
        ++M_situation_change_count;
        if ( M_situation_change_count >= 5 )
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": Situation %s (after %d cycles)",
                          ( new_sit == Defense_Situation ? "Defense"
                            : new_sit == Offense_Situation ? "Offense" : "Normal" ),
                          M_situation_change_count );
            M_current_situation = new_sit;
            M_situation_change_count = 0;
        }
    }
    else
    {
        M_situation_change_count = 0;
    }
}

/*-------------------------------------------------------------------*/
/*!
  \brief recompute all players' formation home positions
  中文：重算全队 11 人的阵型基准位（home position）

  球位取双方最快到球周期的惯性预测点，并做场地钳位
  （进球后球可能在场外，防止下游 NaN）。
*/
void
Strategy::updatePosition( const WorldModel & wm )
{
    static GameTime s_update_time( 0, 0 );
    if ( s_update_time == wm.time() )
    {
        return;
    }
    s_update_time = wm.time();

    Formation::Ptr f = getFormation( wm );
    if ( ! f )
    {
        std::cerr << wm.teamName() << ':' << wm.self().unum() << ": "
                  << wm.time()
                  << " ***ERROR*** could not get the current formation" << std::endl;
        return;
    }

    int ball_step = 0;
    if ( wm.gameMode().type() == GameMode::PlayOn
         || wm.gameMode().type() == GameMode::GoalKick_ )
    {
        ball_step = std::min( 1000, wm.interceptTable()->teammateReachCycle() );
        ball_step = std::min( ball_step, wm.interceptTable()->opponentReachCycle() );
        ball_step = std::min( ball_step, wm.interceptTable()->selfReachCycle() );
    }

    Vector2D ball_pos = wm.ball().inertiaPoint( ball_step );

    // --- Field clamp: after a goal the ball may be off-field (x<-52.5); prevent downstream NaN/crash ---
    // 中文：─── 场地钳位：进球后球可能在场外 (x<-52.5)，防止下游 NaN/crash ───
    const double max_x = ServerParam::i().pitchHalfLength() + 3.0;
    const double max_y = ServerParam::i().pitchHalfWidth()  + 3.0;
    if ( ball_pos.absX() > max_x )
        ball_pos.x = ( ball_pos.x > 0 ? max_x : -max_x );
    if ( ball_pos.absY() > max_y )
        ball_pos.y = ( ball_pos.y > 0 ? max_y : -max_y );

    dlog.addText( Logger::TEAM,
                  __FILE__": HOME POSITION: ball pos=(%.1f %.1f) step=%d",
                  ball_pos.x, ball_pos.y,
                  ball_step );

    M_positions.clear();
    f->getPositions( ball_pos, M_positions );

    if ( ServerParam::i().useOffside() )
    {
        double max_x = wm.offsideLineX();
        if ( ServerParam::i().kickoffOffside()
             && ( wm.gameMode().type() == GameMode::BeforeKickOff
                  || wm.gameMode().type() == GameMode::AfterGoal_ ) )
        {
            max_x = 0.0;
        }
        else
        {
            int mate_step = wm.interceptTable()->teammateReachCycle();
            if ( mate_step < 50 )
            {
                Vector2D trap_pos = wm.ball().inertiaPoint( mate_step );
                if ( trap_pos.x > max_x ) max_x = trap_pos.x;
            }

            max_x -= 1.0;
        }

        for ( int unum = 1; unum <= 11; ++unum )
        {
            if ( M_positions[unum-1].x > max_x )
            {
                dlog.addText( Logger::TEAM,
                              "____ %d offside. home_pos_x %.2f -> %.2f",
                              unum,
                              M_positions[unum-1].x, max_x );
                M_positions[unum-1].x = max_x;
            }
        }
    }

    M_position_types.clear();
    for ( int unum = 1; unum <= 11; ++unum )
    {
        PositionType type = Position_Center;
        if ( f->isSideType( unum ) )
        {
            type = Position_Left;
        }
        else if ( f->isSymmetryType( unum ) )
        {
            type = Position_Right;
        }

        M_position_types.push_back( type );

        dlog.addText( Logger::TEAM,
                      "__ %d home pos (%.2f %.2f) type=%d",
                      unum,
                      M_positions[unum-1].x, M_positions[unum-1].y,
                      type );
        dlog.addCircle( Logger::TEAM,
                        M_positions[unum-1], 0.5,
                        "#000000" );
    }
}


/*-------------------------------------------------------------------*/
/*!
  \brief query the positional type (GK/Side/Center) of a player
  中文：查询球员的位置类型（门将/边路/中路），非法号码回退 Position_Center
*/
PositionType
Strategy::getPositionType( const int unum ) const
{
    const int number = roleNumber( unum );

    if ( number < 1 || 11 < number )
    {
        std::cerr << __FILE__ << ' ' << __LINE__
                  << ": Illegal number : " << number
                  << std::endl;
        return Position_Center;
    }

    try
    {
        return M_position_types.at( number - 1 );
    }
    catch ( std::exception & e )
    {
        std::cerr<< __FILE__ << ':' << __LINE__ << ':'
                 << " Exception caught! " << e.what()
                 << std::endl;
        return Position_Center;
    }
}

/*-------------------------------------------------------------------*/
/*!
  \brief query the formation home position of a player
  中文：查询球员的阵型基准位，非法号码返回 INVALIDATED
*/
Vector2D
Strategy::getPosition( const int unum ) const
{
    const int number = roleNumber( unum );

    if ( number < 1 || 11 < number )
    {
        std::cerr << __FILE__ << ' ' << __LINE__
                  << ": Illegal number : " << number
                  << std::endl;
        return Vector2D::INVALIDATED;
    }

    try
    {
        return M_positions.at( number - 1 );
    }
    catch ( std::exception & e )
    {
        std::cerr<< __FILE__ << ':' << __LINE__ << ':'
                 << " Exception caught! " << e.what()
                 << std::endl;
        return Vector2D::INVALIDATED;
    }
}

/*-------------------------------------------------------------------*/
/*!
  \brief 查询指定球员的动态战术角色

  委托给 TacticalContext 单例进行评估。
  可在 role_*.cpp 的 doMove 中通过 Strategy::i().getTacticalRole() 调用，
  也可直接使用 TacticalContext::instance().evaluate()。
*/
TacticalRole
Strategy::getTacticalRole( const int unum,
                           const WorldModel & wm ) const
{
    if ( unum < 1 || 11 < unum )
    {
        return TACTICAL_HOLD_POSITION;
    }

    return TacticalContext::instance().evaluate( wm, unum );
}

/*-------------------------------------------------------------------*/
/*!
  \brief pick the formation for the current game mode / situation
  中文：按当前比赛模式与攻防情境选择阵型

  PlayOn 按情境取防守/进攻/普通阵型；各类定位球优先专用阵型，
  缺失时按预注册的回退链兜底（如对方界外球→setplay_opp）。
*/
Formation::Ptr
Strategy::getFormation( const WorldModel & wm ) const
{
    //
    // Match in play
    // 中文：比赛进行中
    //
    if ( wm.gameMode().type() == GameMode::PlayOn )
    {
        switch ( M_current_situation ) {
        case Defense_Situation:
            return M_defense_formation;
        case Offense_Situation:
            return M_offense_formation;
        default:
            break;
        }
        return M_normal_formation;
    }

    //
    // Kick in
    // 中文：踢入
    //
    if ( wm.gameMode().type() == GameMode::KickIn_ )
    {
        if ( wm.ourSide() == wm.gameMode().side() )
        {
            return M_kickin_our_formation;
        }
        else
        {
            // 中文：对方界外球 — 优先用专用阵型，若未加载成功则回退到通用 setplay_opp
            return ( M_kickin_opp_formation
                     ? M_kickin_opp_formation
                     : M_setplay_opp_formation );
        }
    }

    //
    // corner kick (dedicated corner formation, no fallback to kick-in)
    // 中文：角球（专用角球阵型，不再回退到踢入阵型）
    //
    if ( wm.gameMode().type() == GameMode::CornerKick_ )
    {
        if ( wm.ourSide() == wm.gameMode().side() )
        {
            return M_cornerkick_our_formation;
        }
        else
        {
            return M_cornerkick_opp_formation;
        }
    }

    //
    // Direct free kick (our/opp) — 激活原孤儿文件 direct-freekick-*.conf
    // 中文：直接任意球 — 优先用专用阵型，若未加载成功则回退
    //
    if ( wm.gameMode().type() == GameMode::FreeKick_ )
    {
        if ( wm.ourSide() == wm.gameMode().side() )
        {
            // 中文：我方直接任意球 — 专用阵型优先，回退到 setplay_our
            return ( M_direct_freekick_our_formation
                     ? M_direct_freekick_our_formation
                     : M_setplay_our_formation );
        }
        else
        {
            // 中文：对方直接任意球 — 专用阵型优先，回退到 setplay_opp
            return ( M_direct_freekick_opp_formation
                     ? M_direct_freekick_opp_formation
                     : M_setplay_opp_formation );
        }
    }

    //
    // Our indirect free kick
    // 中文：我方间接任意球
    //
    if ( ( wm.gameMode().type() == GameMode::BackPass_
           && wm.gameMode().side() == wm.theirSide() )
         || ( wm.gameMode().type() == GameMode::IndFreeKick_
              && wm.gameMode().side() == wm.ourSide() ) )
    {
        return M_indirect_freekick_our_formation;
    }

    //
    // Opponent indirect free kick
    // 中文：对方间接任意球
    //
    if ( ( wm.gameMode().type() == GameMode::BackPass_
           && wm.gameMode().side() == wm.ourSide() )
         || ( wm.gameMode().type() == GameMode::IndFreeKick_
              && wm.gameMode().side() == wm.theirSide() ) )
    {
        return M_indirect_freekick_opp_formation;
    }

    //
    // After foul
    // 中文：犯规之后
    //
    if ( wm.gameMode().type() == GameMode::FoulCharge_
         || wm.gameMode().type() == GameMode::FoulPush_ )
    {
        if ( wm.gameMode().side() == wm.ourSide() )
        {
            //
            // Opponent (indirect) free kick
            // 中文：对方（间接）任意球
            //
            // 中文：合规化——我方禁区归属（外扩 1m）用 Rect2D::contains 替代线常量比较（语义等价）
            if ( ServerParam::i().ourPenaltyArea().contains( wm.ball().pos(), 1.0 ) )
            {
                return M_indirect_freekick_opp_formation;
            }
            else
            {
                return M_setplay_opp_formation;
            }
        }
        else
        {
            //
            // Our (indirect) free kick
            // 中文：我方（间接）任意球
            //
            // 中文：合规化——对方禁区归属用 Rect2D::contains 替代线常量比较（语义等价）
            if ( ServerParam::i().theirPenaltyArea().contains( wm.ball().pos() ) )
            {
                return M_indirect_freekick_our_formation;
            }
            else
            {
                return M_setplay_our_formation;
            }
        }
    }

    //
    // Goal kick
    // 中文：球门球
    //
    if ( wm.gameMode().type() == GameMode::GoalKick_ )
    {
        if ( wm.gameMode().side() == wm.ourSide() )
        {
            return M_goal_kick_our_formation;
        }
        else
        {
            return M_goal_kick_opp_formation;
        }
    }

    //
    // GK receives ball.
    // 中文：门将接球
    //
    if ( wm.gameMode().type() == GameMode::GoalieCatch_ )
    {
        if ( wm.gameMode().side() == wm.ourSide() )
        {
            return M_goalie_catch_our_formation;
        }
        else
        {
            return M_goalie_catch_opp_formation;
        }
    }

    //
    // Before kick-off
    // 中文：开球前
    //
    if ( wm.gameMode().type() == GameMode::BeforeKickOff
         || wm.gameMode().type() == GameMode::AfterGoal_ )
    {
        return M_before_kick_off_formation;
    }

    //
    // Other set plays
    // 中文：其他定位球
    //
    if ( wm.gameMode().isOurSetPlay( wm.ourSide() ) )
    {
        return M_setplay_our_formation;
    }

    if ( wm.gameMode().type() != GameMode::PlayOn )
    {
        return M_setplay_opp_formation;
    }

    //
    // Unknown
    // 中文：未知
    //
    switch ( M_current_situation ) {
    case Defense_Situation:
        return M_defense_formation;
    case Offense_Situation:
        return M_offense_formation;
    default:
        break;
    }

    return M_normal_formation;
}

/*-------------------------------------------------------------------*/
/*!
  \brief ball area classification from the predicted ball position
  中文：基于球惯性预测点的场地区域判定
*/
Strategy::BallArea
Strategy::get_ball_area( const WorldModel & wm )
{
    int ball_step = 1000;
    ball_step = std::min( ball_step, wm.interceptTable()->teammateReachCycle() );
    ball_step = std::min( ball_step, wm.interceptTable()->opponentReachCycle() );
    ball_step = std::min( ball_step, wm.interceptTable()->selfReachCycle() );

    return get_ball_area( wm.ball().inertiaPoint( ball_step ) );
}

/*-------------------------------------------------------------------*/
/*!
  \brief ball area classification from a raw coordinate
  中文：按坐标把场地划分为区域（ own/opp 半场、边路、禁区带等）
*/
Strategy::BallArea
Strategy::get_ball_area( const Vector2D & ball_pos )
{
    dlog.addLine( Logger::TEAM,
                  52.5, -17.0, -52.5, -17.0,
                  "#999999" );
    dlog.addLine( Logger::TEAM,
                  52.5, 17.0, -52.5, 17.0,
                  "#999999" );
    dlog.addLine( Logger::TEAM,
                  36.0, -34.0, 36.0, 34.0,
                  "#999999" );
    dlog.addLine( Logger::TEAM,
                  -1.0, -34.0, -1.0, 34.0,
                  "#999999" );
    dlog.addLine( Logger::TEAM,
                  -30.0, -17.0, -30.0, 17.0,
                  "#999999" );
    dlog.addLine( Logger::TEAM,
                  //-36.5, -34.0, -36.5, 34.0,
                  -35.5, -34.0, -35.5, 34.0,
                  "#999999" );

    if ( ball_pos.x > 36.0 )
    {
        if ( ball_pos.absY() > ServerParam::i().pitchHalfWidth() * 0.5 ) // 中文：合规化，靠边判定 17.0→pitchHalfWidth()*0.5（等价）
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": get_ball_area: Cross" );
            dlog.addRect( Logger::TEAM,
                          36.0, -34.0, 52.5 - 36.0, 34.0 - 17.0,
                          "#00ff00" );
            dlog.addRect( Logger::TEAM,
                          36.0, 17.0, 52.5 - 36.0, 34.0 - 17.0,
                          "#00ff00" );
            return BA_Cross;
        }
        else
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": get_ball_area: ShootChance" );
            dlog.addRect( Logger::TEAM,
                          36.0, -17.0, 52.5 - 36.0, 34.0,
                          "#00ff00" );
            return BA_ShootChance;
        }
    }
    else if ( ball_pos.x > -1.0 )
    {
        if ( ball_pos.absY() > ServerParam::i().pitchHalfWidth() * 0.5 ) // 中文：合规化，靠边判定 17.0→pitchHalfWidth()*0.5（等价）
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": get_ball_area: DribbleAttack" );
            dlog.addRect( Logger::TEAM,
                          -1.0, -34.0, 36.0 + 1.0, 34.0 - 17.0,
                          "#00ff00" );
            dlog.addRect( Logger::TEAM,
                          -1.0, 17.0, 36.0 + 1.0, 34.0 - 17.0,
                          "#00ff00" );
            return BA_DribbleAttack;
        }
        else
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": get_ball_area: OffMidField" );
            dlog.addRect( Logger::TEAM,
                          -1.0, -17.0, 36.0 + 1.0, 34.0,
                          "#00ff00" );
            return BA_OffMidField;
        }
    }
    else if ( ball_pos.x > -30.0 )
    {
        if ( ball_pos.absY() > ServerParam::i().pitchHalfWidth() * 0.5 ) // 中文：合规化，靠边判定 17.0→pitchHalfWidth()*0.5（等价）
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": get_ball_area: DribbleBlock" );
            dlog.addRect( Logger::TEAM,
                          -30.0, -34.0, -1.0 + 30.0, 34.0 - 17.0,
                          "#00ff00" );
            dlog.addRect( Logger::TEAM,
                          -30.0, 17.0, -1.0 + 30.0, 34.0 - 17.0,
                          "#00ff00" );
            return BA_DribbleBlock;
        }
        else
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": get_ball_area: DefMidField" );
            dlog.addRect( Logger::TEAM,
                          -30.0, -17.0, -1.0 + 30.0, 34.0,
                          "#00ff00" );
            return BA_DefMidField;
        }
    }
    // 2009-06-17 akiyama: boundary -36.5 changed to -35.5
    // 中文：2009-06-17 akiyama：边界 -36.5 改为 -35.5
    //else if ( ball_pos.x > -36.5 )
    else if ( ball_pos.x > -35.5 )
    {
        if ( ball_pos.absY() > ServerParam::i().pitchHalfWidth() * 0.5 ) // 中文：合规化，靠边判定 17.0→pitchHalfWidth()*0.5（等价）
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": get_ball_area: CrossBlock" );
            dlog.addRect( Logger::TEAM,
                          //-36.5, -34.0, 36.5 - 30.0, 34.0 - 17.0,
                          -35.5, -34.0, 35.5 - 30.0, 34.0 - 17.0,
                          "#00ff00" );
            dlog.addRect( Logger::TEAM,
                          -35.5, 17.0, 35.5 - 30.0, 34.0 - 17.0,
                          "#00ff00" );
            return BA_CrossBlock;
        }
        else
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": get_ball_area: Stopper" );
            dlog.addRect( Logger::TEAM,
                          //-36.5, -17.0, 36.5 - 30.0, 34.0,
                          -35.5, -17.0, 35.5 - 30.0, 34.0,
                          "#00ff00" );
            // 2009-06-17 akiyama: Stopper renamed to DefMidField
            // 中文：2009-06-17 akiyama：Stopper 改为 DefMidField
            //return BA_Stopper;
            return BA_DefMidField;
        }
    }
    else
    {
        if ( ball_pos.absY() > ServerParam::i().pitchHalfWidth() * 0.5 ) // 中文：合规化，靠边判定 17.0→pitchHalfWidth()*0.5（等价）
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": get_ball_area: CrossBlock" );
            dlog.addRect( Logger::TEAM,
                          -52.5, -34.0, 52.5 - 36.5, 34.0 - 17.0,
                          "#00ff00" );
            dlog.addRect( Logger::TEAM,
                          -52.5, 17.0, 52.5 - 36.5, 34.0 - 17.0,
                          "#00ff00" );
            return BA_CrossBlock;
        }
        else
        {
            dlog.addText( Logger::TEAM,
                          __FILE__": get_ball_area: Danger" );
            dlog.addRect( Logger::TEAM,
                          -52.5, -17.0, 52.5 - 36.5, 34.0,
                          "#00ff00" );
            return BA_Danger;
        }
    }

    dlog.addText( Logger::TEAM,
                  __FILE__": get_ball_area: unknown area" );
    return BA_None;
}

/*-------------------------------------------------------------------*/
/*!
  \brief 统一体力决策入口 — 委托给 StaminaManager v3.0

  自动检测紧急情况（禁区防守、防线穿透、越位、空球），
  所有位置特定逻辑由 StaminaProfile 管理。
*/
double
Strategy::get_normal_dash_power( const WorldModel & wm )
{
    const double max_power = ServerParam::i().maxDashPower();
    const double stamina = wm.self().stamina();
    const double stamina_max = ServerParam::i().staminaMax();
    const double stamina_rate = stamina / stamina_max;
    const int pos_cat = getPositionCategoryFromUnum( wm.self().unum() );

    // --- Physical limits: capacity empty ---
    // 中文：─── 物理极限: capacity empty ───
    if ( wm.self().staminaModel().capacityIsEmpty() )
    {
        return std::min( max_power,
                         wm.self().stamina() + wm.self().playerType().extraStamina() );
    }

    // --- Emergency detection ---
    // 中文：─── 紧急检测 ───
    bool is_urgent = false;

    // Fix: emergency bypasses used to return max_power with total disregard
    // for stamina. LINE_BREACH fires almost every cycle when defending with a
    // high line, silently draining the whole team across a match — a key
    // cause of the late-game "legs gone" collapse. Emergencies still push
    // hard, but now taper down as the tank empties.
    // 中文：修复：紧急旁路原先无视体力直接 max。防线压高时 LINE_BREACH 几乎
    // 每周期触发，整场悄悄抽干全队体力 —— 比赛后期跑不动的主要根因之一。
    // 紧急时仍保持高强度，但随体力下降收敛，不再无视油箱。
#ifdef FM_ENABLE_MOVE_FIX
    // S10-B2R: the front taper (urgent_power) is removed — the same 0.85/0.65
    // curve now lives inside StaminaManager's urgent branch, so every urgent
    // path (LINE_BREACH, OFFSIDE, FREE_BALL, ...) is guarded, and the two
    // early-return bypasses below fall through to the manager instead.
    // 中文：B2-R：前置 taper 移除——同一 0.85/0.65 曲线移入 StaminaManager
    // 的紧急分支，所有紧急路径统一守护；下方两处直返旁路改为落入管理器
#else
    double urgent_power = max_power;
    if ( stamina_rate < 0.45 ) urgent_power = max_power * 0.85;
    if ( stamina_rate < 0.25 ) urgent_power = max_power * 0.65;
    urgent_power = std::min( urgent_power,
                             wm.self().getSafetyDashPower( urgent_power ) );
#endif

    // urgent penalty-box defense
    // 中文：禁区防守紧急
    // 中文：合规化——"球在我方禁区"用 Rect2D::contains 替代裸坐标 -36.0/20.0（≈ourPenaltyArea，语义等价）
    if ( ServerParam::i().ourPenaltyArea().contains( wm.ball().pos() ) )
    {
        is_urgent = true;
        dlog.addText( Logger::TEAM,
                      __FILE__": (dash) DEF_EMERGENCY → max" );
#ifdef FM_ENABLE_MOVE_FIX
        // S10-B2R: goal-mouth defense keeps its full-power semantics, but is
        // clamped by the safe power so a spent defender never dashes through
        // the crash line. This path previously had NO taper and NO safety.
        // 中文：禁区防守保留满功率语义，但加安全功率钳制——此路径原先无
        // taper 也无 safety
        return std::min( max_power,
                         wm.self().getSafetyDashPower( max_power ) );
#else
        return max_power;
        // Penalty area defense 100% max -- ignore all stamina strategies
        // 中文：禁区防守 100% max — 无视所有体力策略（门前救险例外，保留满功率）
#endif
    }

    // Defense line breached; chase back.
    // 中文：防线被穿透回追
    if ( wm.ourDefenseLineX() > wm.self().pos().x
         && wm.ball().pos().x < wm.ourDefenseLineX() + 20.0 )
    {
        is_urgent = true;
#ifdef FM_ENABLE_MOVE_FIX
        // S10-B2R: fall through to StaminaManager — its urgent branch keeps
        // full power for healthy players and tapers a spent tank, and the
        // unified safety clamp at the exit guards the crash line.
        // 中文：B2-R：落入 StaminaManager——紧急分支对健康球员保持满功率、
        // 对见底油箱收敛，出口统一 safety 钳制崩溃线
        dlog.addText( Logger::TEAM,
                      __FILE__": (dash) LINE_BREACH → urgent (fall-through)" );
#else
        dlog.addText( Logger::TEAM,
                      __FILE__": (dash) LINE_BREACH → %.0f", urgent_power );
        return urgent_power;
#endif
    }

    // Offside position retreat
    // 中文：越位位置回撤
    if ( wm.self().pos().x > wm.offsideLineX() )
    {
        is_urgent = true;
#ifdef FM_ENABLE_MOVE_FIX
        // S10-B2R: fall through to StaminaManager (see LINE_BREACH above).
        // 中文：B2-R：落入 StaminaManager（同 LINE_BREACH）
        dlog.addText( Logger::TEAM,
                      __FILE__": (dash) OFFSIDE → urgent (fall-through)" );
#else
        dlog.addText( Logger::TEAM,
                      __FILE__": (dash) OFFSIDE → %.0f", urgent_power );
        return urgent_power;
#endif
    }

    // win loose ball
    // 中文：空球抢球
    if ( ! wm.existKickableTeammate()
         && ! wm.existKickableOpponent()
         && wm.ball().distFromSelf() < 20.0 )
    {
        is_urgent = true;
        dlog.addText( Logger::TEAM,
                      __FILE__": (dash) FREE_BALL → urgent" );
    }

    // Scoring chance
    // 中文：得分机会
    // 中文：合规化——"靠中"约束用场半宽比例替代裸数字 20.0（pitchHalfWidth()*0.59≈20.06，语义等价）
    if ( wm.ball().pos().x > 30.0
         && wm.ball().pos().absY() < ServerParam::i().pitchHalfWidth() * 0.59
         && wm.self().pos().x > 10.0
         && wm.ball().distFromSelf() < 25.0 )
    {
        is_urgent = true;
        dlog.addText( Logger::TEAM,
                      __FILE__": (dash) SCORING_CHANCE → urgent" );
    }

    // --- Delegate to StaminaManager v4.0 ---
    // 中文：─── 委托 StaminaManager v4.0 ───
    const double ratio = StaminaManager::getDashPowerRatio(
        pos_cat, wm, is_urgent
    );

    const double dash_power = max_power * ratio;

    dlog.addText( Logger::TEAM,
                  __FILE__": (dash) pos=%d rate=%.2f urgent=%d ratio=%.3f power=%.1f",
                  pos_cat, stamina_rate, is_urgent ? 1 : 0,
                  ratio, dash_power );

#ifdef FM_ENABLE_MOVE_FIX
    // S10-B2R: single safety clamp at the unified exit. Previously only the
    // front emergency bypasses had it; the cruise / pass-through / support
    // paths ran bare — the main route by which floor-hits accumulated, since
    // the B1b pass-through returns full power with no guard beneath it.
    // getSafetyDashPower only binds near the crash line (stamina_rate<~0.31),
    // so healthy players are untouched.
    // 中文：B2-R：统一出口单点 safety 钳制。原先只有前置紧急旁路有，巡航/
    // 让权/站位路径裸奔——这是触底累积的主通道(让权返回满功率下方无任何
    // 守护)。safety 仅在崩溃线附近(体力率<~0.31)生效,健康球员无感
    return std::min( dash_power,
                     wm.self().getSafetyDashPower( dash_power ) );
#else
    return dash_power;
#endif
}

/*-------------------------------------------------------------------*/
/*!
  \brief 带战术角色的体力决策 — 替代角色文件中的硬编码乘数

  BALL_CHASER → 100% max_power（紧急追球，无视体力策略）
  其他角色 → 基础功率 × StaminaManager::getRoleDashModifier()
*/
double
Strategy::get_normal_dash_power( const WorldModel & wm,
                                  TacticalRole role )
{
    const double max_power = ServerParam::i().maxDashPower();

    // BALL_CHASER always max (urgent chase ball)
    // 中文：BALL_CHASER 永远 max（紧急追球）
    // Fix: tapered by stamina like the other emergency bypasses — a chaser
    // running on an empty tank gains nothing from burning the last stamina.
    // 中文：修复：与其他紧急旁路一样按体力收敛 —— 油箱见底时烧光体力没有收益。
    if ( role == TACTICAL_BALL_CHASER )
    {
        const double stamina_rate = wm.self().stamina()
            / ServerParam::i().staminaMax();
        double chase_power = max_power;
        if ( stamina_rate < 0.45 ) chase_power = max_power * 0.85;
        if ( stamina_rate < 0.25 ) chase_power = max_power * 0.65;
        return std::min( chase_power,
                         wm.self().getSafetyDashPower( chase_power ) );
    }

    // v13 Design-A: Active roles (FINISH/RUNNER/OVERLAP) get near-sprint when stamina allows
    // 中文：v13 Design-A: 活跃角色（FINISH/RUNNER/OVERLAP）体力允许时接近冲刺
    // Solves "移动太慢": these roles were capped at NORMAL mode (0.70-0.82) for first 5000 cycles
    // 中文：解决"移动太慢"：这些角色在前 5000 周期被限制在 NORMAL 模式（0.70-0.82）
    if ( ( role == TACTICAL_FINISH || role == TACTICAL_RUNNER || role == TACTICAL_OVERLAP )
         && wm.self().stamina() / ServerParam::i().staminaMax() > 0.40 )
    {
#ifdef FM_ENABLE_MOVE_FIX
        // S10-B2R: this early-return path skipped the unified safety clamp —
        // add the same one-request clamp so a spent runner never dashes
        // through the crash line.
        // 中文：B2-R：此直返路径绕过了出口统一钳制——补同一 safety
        const double sprint_pw = max_power * 0.92;
        return std::min( sprint_pw,
                         wm.self().getSafetyDashPower( sprint_pw ) );
#else
        return max_power * 0.92;
#endif
    }

    // get base dash power
    // 中文：获取基础 dash power
    const double base = get_normal_dash_power( wm );

    // Apply role modifier
    // 中文：应用角色修饰符
    const int pos_cat = getPositionCategoryFromUnum( wm.self().unum() );
    const double stamina_rate = wm.self().stamina() / ServerParam::i().staminaMax();
    const double modifier = StaminaManager::getRoleDashModifier(
        pos_cat,
        static_cast< int >( role ),
        stamina_rate
    );

    const double dash_power = base * modifier;

    dlog.addText( Logger::TEAM,
                  __FILE__": (dash+role) role=%s pos=%d base=%.1f mod=%.2f → %.1f",
                  TacticalContext::roleName( role ),
                  pos_cat, base, modifier, dash_power );

    return std::min( max_power, std::max( max_power * 0.05, dash_power ) );
}

/*-------------------------------------------------------------------*/
/*!
  \brief 计算防守重心 — 防线整体应朝向的中心点

  X: 使用 tactical::getDefensiveLineX() 统一防线
  Y: 后卫阵型 Y 均值 + 球侧平移 (tactical::getDefensiveShiftY)

  所有后卫/DM 的 doMove 应以此为锚点对齐。
*/
Vector2D
Strategy::getDefensiveCenter( const WorldModel & wm )
{
    const double ball_x = wm.ball().pos().x;

    // X: unified defensive-line X (from tactical_helpers)
    // 中文：X: 统一防线 X (来自 tactical_helpers)
    double center_x = tactical::getDefensiveLineX( wm, ball_x );

    // Y: mean of defenders' formation Y + lateral shift
    // 中文：Y: 后卫阵型 Y 均值 + 横向平移
    double anchor_y = 0.0;
    int cb_count = 0;
    for ( int unum = 2; unum <= 5; ++unum )
    {
        Vector2D pos = Strategy::i().getPosition( unum );
        anchor_y += pos.y;
        ++cb_count;
    }
    if ( cb_count > 0 )
    {
        anchor_y /= cb_count;
    }

    double shift_y = tactical::getDefensiveShiftY( wm );
    double center_y = anchor_y + shift_y;

    // Clamp Y within field bounds
    // 中文：将 Y 钳制在场地边界内
    center_y = std::max( -30.0, std::min( 30.0, center_y ) );

    dlog.addText( Logger::TEAM,
                  __FILE__": DefCenter=(%.1f, %.1f) ball_x=%.1f shift_y=%.1f",
                  center_x, center_y, ball_x, shift_y );

    return Vector2D( center_x, center_y );
}
