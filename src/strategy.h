// -*-c++-*-

/*!
  \file strategy.h
  \brief 全队策略管理器头文件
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
 * 文件：strategy.h
 * 作用：声明 Strategy 类，即全队策略管理器，负责阵型加载、角色分配、战术情境判断。
 * 所属子系统：策略层（Strategy），介于全局决策与球员角色层之间。
 * 关键类/函数：
 *   - Strategy：单例策略管理器，维护多种阵型（开球前、正常、进攻、防守、定位球等）。
 *   - instance() / i()：获取单例实例。
 *   - init() / read()：初始化与配置读取。
 *   - update()：每周期更新当前情境（SituationType）与球员位置/角色分配。
 *   - createRole()：根据球员号码创建对应的战术角色（SoccerRole 子类）。
 *   - getPosition() / getPositionType()：查询球员的阵型位置与左右倾向。
 *   - getTacticalRole()：查询动态战术角色（由 TacticalContext 评估）。
 *   - getDefensiveCenter() / get_ball_area()：静态工具函数，计算防守重心与球区域。
 * 关键设计点：
 *   - 单例模式：全局唯一策略管理器，通过 Strategy::i() 访问。
 *   - 多套阵型：根据比赛情境（开球、正常、进攻、防守、定位球等）切换不同阵型。
 *   - 角色工厂：通过注册的 SoccerRole 创建器，将阵型中的角色名映射到具体角色类。
 *   - 去中心化：Strategy 本身不持有任何全局状态（除单例外），所有决策基于传入的 WorldModel。
 *   - 球员位置缓存：每周期更新 M_positions / M_position_types，供角色层查询。
 */

/////////////////////////////////////////////////////////////////////

#ifndef STRATEGY_H
#define STRATEGY_H

#include "soccer_role.h"
#include "tactical_context.h"

#include <rcsc/formation/formation.h>
#include <rcsc/geom/vector_2d.h>

#include <boost/shared_ptr.hpp>
#include <map>
#include <vector>
#include <string>

// # define USE_GENERIC_FACTORY 1

namespace rcsc {
class CmdLineParser;
class WorldModel;
}

enum PositionType {
    Position_Left = -1,
    Position_Center = 0,
    Position_Right = 1,
};

enum SituationType {
    Normal_Situation,
    Offense_Situation,
    Defense_Situation,
    OurSetPlay_Situation,
    OppSetPlay_Situation,
    PenaltyKick_Situation,
};


class Strategy {
public:
    static const std::string BEFORE_KICK_OFF_CONF;
    static const std::string NORMAL_FORMATION_CONF;
    static const std::string DEFENSE_FORMATION_CONF;
    static const std::string OFFENSE_FORMATION_CONF;
    static const std::string GOAL_KICK_OPP_FORMATION_CONF;
    static const std::string GOAL_KICK_OUR_FORMATION_CONF;
    static const std::string GOALIE_CATCH_OPP_FORMATION_CONF;
    static const std::string GOALIE_CATCH_OUR_FORMATION_CONF;
    static const std::string KICKIN_OUR_FORMATION_CONF;
    static const std::string SETPLAY_OPP_FORMATION_CONF;
    static const std::string SETPLAY_OUR_FORMATION_CONF;
    static const std::string INDIRECT_FREEKICK_OPP_FORMATION_CONF;
    static const std::string INDIRECT_FREEKICK_OUR_FORMATION_CONF;
    // 中文：直接任意球专用阵型（激活原孤儿文件 direct-freekick-*.conf）
    static const std::string DIRECT_FREEKICK_OUR_FORMATION_CONF;
    static const std::string DIRECT_FREEKICK_OPP_FORMATION_CONF;
    // 中文：对方界外球专用阵型（激活原孤儿文件 kickin-opp-formation.conf）
    static const std::string KICKIN_OPP_FORMATION_CONF;
    static const std::string CORNERKICK_OUR_FORMATION_CONF;
    static const std::string CORNERKICK_OPP_FORMATION_CONF;
    // 中文：落后追分压迫阵型（复用原孤儿文件 goalie-formation.conf 的高质量全队站位，重命名激活）
    static const std::string PRESS_FORMATION_CONF;

    enum BallArea {
        BA_CrossBlock, BA_DribbleBlock, BA_DribbleAttack, BA_Cross,
        BA_Stopper,    BA_DefMidField,  BA_OffMidField,   BA_ShootChance,
        BA_Danger,

        BA_None
    };

private:
    //
    // Factory
    // 中文：工厂
    //
#ifndef USE_GENERIC_FACTORY
    typedef std::map< std::string, SoccerRole::Creator > RoleFactory;
    typedef std::map< std::string, rcsc::Formation::Creator > FormationFactory;

    RoleFactory M_role_factory;
    FormationFactory M_formation_factory;
#endif


    //
    // Formation
    // 中文：阵型
    //

    rcsc::Formation::Ptr M_before_kick_off_formation;

    rcsc::Formation::Ptr M_normal_formation;
    rcsc::Formation::Ptr M_defense_formation;
    rcsc::Formation::Ptr M_offense_formation;

    rcsc::Formation::Ptr M_goal_kick_opp_formation;
    rcsc::Formation::Ptr M_goal_kick_our_formation;
    rcsc::Formation::Ptr M_goalie_catch_opp_formation;
    rcsc::Formation::Ptr M_goalie_catch_our_formation;
    rcsc::Formation::Ptr M_kickin_our_formation;
    rcsc::Formation::Ptr M_setplay_opp_formation;
    rcsc::Formation::Ptr M_setplay_our_formation;
    rcsc::Formation::Ptr M_indirect_freekick_opp_formation;
    rcsc::Formation::Ptr M_indirect_freekick_our_formation;
    // 中文：直接任意球专用阵型指针
    rcsc::Formation::Ptr M_direct_freekick_our_formation;
    rcsc::Formation::Ptr M_direct_freekick_opp_formation;
    // 中文：对方界外球专用阵型指针
    rcsc::Formation::Ptr M_kickin_opp_formation;
    rcsc::Formation::Ptr M_cornerkick_our_formation;
    rcsc::Formation::Ptr M_cornerkick_opp_formation;
    // 中文：落后追分压迫阵型指针（仅末段落后时激活，常规阶段保持 normal）
    rcsc::Formation::Ptr M_press_formation;


    int M_goalie_unum;


    // Situation type
    // 中文：情境类型
    SituationType M_current_situation;
    int M_situation_change_count;
    // v5.1: hysteresis counter for situation switching
    // 中文：v5.1：用于情境切换的磁滞计数器

    // role assignment
    // 中文：角色分配
    std::vector< int > M_role_number;

    // Current home position
    // 中文：当前主场位置
    std::vector< PositionType > M_position_types;
    std::vector< rcsc::Vector2D > M_positions;

    // Singleton private
    // 中文：单例私有
    Strategy();

    // Unused
    // 中文：未使用
    Strategy( const Strategy & );
    const Strategy & operator=( const Strategy & );
public:

    static
    Strategy & instance();

    static
    const
    Strategy & i()
      {
          return instance();
      }

    //
    // Initialize
    // 中文：初始化
    //

    bool init( rcsc::CmdLineParser & cmd_parser );
    bool read( const std::string & config_dir );


    //
    // Update
    // 中文：更新
    //

    void update( const rcsc::WorldModel & wm );


    void exchangeRole( const int unum0,
                       const int unum1 );

    //
    // Access interface for current info
    // 中文：当前信息的访问接口
    //

    int goalieUnum() const { return M_goalie_unum; }

    int roleNumber( const int unum ) const
      {
          if ( unum < 1 || 11 < unum ) return unum;
          return M_role_number[unum - 1];
      }

    bool isMarkerType( const int unum ) const;


    SoccerRole::Ptr createRole( const int unum,
                                const rcsc::WorldModel & wm ) const;
    PositionType getPositionType( const int unum ) const;
    rcsc::Vector2D getPosition( const int unum ) const;

    // Query dynamic tactical role (evaluated by TacticalContext)
    // 中文：查询动态战术角色（由 TacticalContext 评估）
    TacticalRole getTacticalRole( const int unum,
                                  const rcsc::WorldModel & wm ) const;


private:
    void updateSituation( const rcsc::WorldModel & wm );
    // Update current position table
    // 中文：更新当前位置表
    void updatePosition( const rcsc::WorldModel & wm );

    rcsc::Formation::Ptr readFormation( const std::string & filepath );
    rcsc::Formation::Ptr createFormation( const std::string & type_name ) const;

    /*!
      \brief 非关键阵型加载失败时的安全兜底。
      中文：用于定位球/角球/界外球等"锦上添花"的专用阵型。
      若读取失败，记录告警并把 holder 指向已加载成功的普通阵型(普通阵型
      必须在此之前成功加载)，从而不让单个文件错误导致整支球队进程退出。
      \param holder 目标阵型指针引用
      \param filepath 阵型文件路径
      \param label 用于日志的可读名称
      \return 始终返回 true(非致命)
    */
    bool readOptionalFormation( rcsc::Formation::Ptr & holder,
                                const std::string & filepath,
                                const char * label );

    rcsc::Formation::Ptr getFormation( const rcsc::WorldModel & wm ) const;

public:
    static
    BallArea get_ball_area( const rcsc::WorldModel & wm );
    static
    BallArea get_ball_area( const rcsc::Vector2D & ball_pos );

    /*!
      \brief 计算防守重心 — 防线整体应朝向的中心点
      \param wm 世界模型
      \return 防守重心坐标 (x = 防线X, y = 横向平移后的中心Y)

      基于可见后卫 (unum 2-5) 的位置和球位计算。
      X: 后卫阵型 X 均值 + 球位偏移
      Y: 后卫阵型 Y 均值 + 球侧平移
    */
    static
    rcsc::Vector2D getDefensiveCenter( const rcsc::WorldModel & wm );

    static
    double get_normal_dash_power( const rcsc::WorldModel & wm );

    static
    double get_normal_dash_power( const rcsc::WorldModel & wm,
                                  TacticalRole role );
};

#endif
