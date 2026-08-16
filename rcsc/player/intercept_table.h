// -*-c++-*-

/*!
  \file intercept_table.h
  \brief 截球信息表 头文件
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

/*
 * 文件：intercept_table.h
 * 作用：声明截球信息表 InterceptTable 与单条截球方案 InterceptInfo，
 *       描述“某球员在第几周期、以何种动作序列到达球”的估算结果。
 * 位置：rcsc/player 框架库头文件，被 WorldModel 与其他决策模块包含。
 * 关键类/结构：
 *   - InterceptInfo：保存模式(NORMAL/EXHAUST)、转向/冲刺周期、冲刺功率与
 *     角度、最终自机位置、到球距离、剩余体力；含比较器 Cmp/Equal。
 *   - InterceptTable：维护各角色的最早截球周期与对应球员指针，以及
 *     自机截球方案缓存 M_self_cache。
 * 关键设计点：
 *   - 通过 reachCycle() = turnCycle + dashCycle 估算总周期。
 *   - 缓存自机多种截球方案，供“智能截球”按需选取。
 *   - 不可拷贝（拷贝构造/赋值私有），以 WorldModel 引用构造。
 */

/////////////////////////////////////////////////////////////////////

#ifndef RCSC_PLAYER_INTERCEPT_TABLE_H
#define RCSC_PLAYER_INTERCEPT_TABLE_H

#include <rcsc/geom/vector_2d.h>
#include <rcsc/game_time.h>
#include <vector>

namespace rcsc {

class PlayerObject;
class WorldModel;

/*-------------------------------------------------------------------*/

/*!
  \class InterceptInfo
  \brief 包含所需动作数的截球数据
*/
class InterceptInfo {
public:
    /*!
      \enum Mode
      \brief 体力消耗模式
     */
    enum Mode {
        NORMAL = 0, //!< 不消耗体力即可触球
        // 中文：< 不消耗体力即可触球
        EXHAUST = 100, //!< 最快触球，但可能消耗恢复值
        // 中文：< 最快触球，但可能消耗恢复值
    };

private:
    bool M_valid;
    Mode M_mode; //!< 截球模式，NORMAL 或 EXHAUST
    // 中文：< 截球模式，NORMAL 或 EXHAUST
    int M_turn_cycle; //!< 预计转向周期数
    // 中文：< 预计转向周期数
    int M_dash_cycle; //!< 预计冲刺周期数
    // 中文：< 预计冲刺周期数
    double M_dash_power; //!< 冲刺功率
    // 中文：< 冲刺功率
    AngleDeg M_dash_angle; //!< 首次冲刺角度
    // 中文：< 首次冲刺角度
    Vector2D M_self_pos; //!< 最终自机位置
    // 中文：< 最终自机位置
    double M_ball_dist; //!< 最终到球距离（普通距离，非平方；所有构造点均传入 my_pos.dist(ball)）
    // 中文：< 最终到球距离（普通距离，非平方）
    double M_stamina; //!< 最终体力值
    // 中文：< 最终体力值

public:

    /*!
      \brief 构造一个无效信息
     */
    InterceptInfo()
        : M_valid( false ),
          M_mode( EXHAUST ),
          M_turn_cycle( 10000 ),
          M_dash_cycle( 10000 ),
          M_dash_power( 100000.0 ),
          M_dash_angle( 0.0 ),
          M_self_pos( -10000.0, 0.0 ),
          M_ball_dist( 10000000.0 ),
          M_stamina( 0.0 )
      { }

    /*!
      \brief 用全部变量构造
    */
    InterceptInfo( const Mode mode,
                   const int turn_cycle,
                   const int dash_cycle,
                   const double & dash_power,
                   const AngleDeg & dash_angle,
                   const Vector2D & self_pos,
                   const double & ball_dist,
                   const double & stamina )
        : M_valid( true ),
          M_mode( mode ),
          M_turn_cycle( turn_cycle ),
          M_dash_cycle( dash_cycle ),
          M_dash_power( dash_power ),
          M_dash_angle( dash_angle ),
          M_self_pos( self_pos ),
          M_ball_dist( ball_dist ),
          M_stamina( stamina )
      { }

    /*!
      \brief 检查本对象是否为合法数据。
      \return 检查结果。
     */
    bool isValid() const
      {
          return M_valid;
      }

    /*!
      \brief 设置合法属性。
      \param valid 新值。
     */
    void setValid( const bool valid )
      {
          M_valid = valid;
      }

    /*!
      \brief 获取截球模式 Id
      \return 模式 Id
    */
    Mode mode() const
      {
          return M_mode;
      }

    /*!
      \brief 获取预计的总转向周期数
      \return 转向周期数
    */
    int turnCycle() const
      {
          return M_turn_cycle;
      }

    /*!
      \brief 获取预计的总冲刺周期数
      \return 冲刺周期数
    */
    int dashCycle() const
      {
          return M_dash_cycle;
      }

    /*!
      \brief 获取预计的到达总周期数
      \return 总周期数
    */
    int reachCycle() const
      {
          return turnCycle() + dashCycle();
      }

    /*!
      \brief 获取将要使用的冲刺功率
      \return 将要使用的冲刺功率
    */
    const
    double & dashPower() const
      {
          return M_dash_power;
      }

    /*!
      \brief 获取首次冲刺角度
      \return 首次冲刺角度
     */
    const
    AngleDeg & dashAngle() const
      {
          return M_dash_angle;
      }

    /*!
      \brief 获取最终自机位置
      \return 最终自机位置
     */
    const
    Vector2D & selfPos() const
      {
          return M_self_pos;
      }

    /*!
      \brief 获取最终到球距离（普通距离，非平方）
      \return 最终到球距离
     */
    const
    double & ballDist() const
      {
          return M_ball_dist;
      }

    /*!
      \brief 获取最终自机体力值
      \return 最终自机体力值
     */
    const
    double & stamina() const
      {
          return M_stamina;
      }

    /*!
      \class Cmp
      \brief 截球信息比较函数对象
    */
    struct Cmp {
        /*!
          \brief 比较运算符函数
          \param lhs 左侧变量
          \param rhs 右侧变量
          \return 比较结果
        */
        bool operator()( const InterceptInfo & lhs,
                         const InterceptInfo & rhs ) const
          {
              return ( lhs.reachCycle() < rhs.reachCycle()
                       ? true
                       : lhs.reachCycle() == rhs.reachCycle()
                       ? lhs.turnCycle() < rhs.turnCycle()
                       : false );
          }
    };

    /*!
      \class Equal
      \brief 截球信息相等比较函数对象
    */
    struct Equal {
        /*!
          \brief 比较运算符函数
          \param lhs 左侧变量
          \param rhs 右侧变量
          \return 比较结果
        */
        bool operator()( const InterceptInfo & lhs,
                         const InterceptInfo & rhs ) const
          {
              return ( lhs.mode() == rhs.mode()
                       && lhs.turnCycle() == rhs.turnCycle()
                       && lhs.dashCycle() == rhs.dashCycle()
                       && lhs.dashAngle() == rhs.dashAngle() );
          }
    };

};

/*-------------------------------------------------------------------*/

/*!
  \class InterceptTable
  \brief 面向所有球员的截球信息表
*/
class InterceptTable {
private:

    //! 最大估计周期
    // 中文：最大估计周期
    static const std::size_t MAX_CYCLE;

    //! 对 WorldModel 实例的常量引用
    // 中文：对 WorldModel 实例的常量引用
    const WorldModel & M_world;

    //! 上次更新时刻
    // 中文：上次更新时刻
    GameTime M_update_time;

    //! 预测的未来球位置缓存
    // 中文：预测的未来球位置缓存
    std::vector< Vector2D > M_ball_pos_cache;
    //std::vector< Vector2D > M_ball_vel_cache;

    //! 自机不消耗体力时预测的最小到达周期
    // 中文：自机不消耗体力时预测的最小到达周期
    int M_self_reach_cycle;
    //! 自机消耗体力时预测的最小到达周期
    // 中文：自机消耗体力时预测的最小到达周期
    int M_self_exhaust_reach_cycle;
    //! 队友预测的最小到达周期
    // 中文：队友预测的最小到达周期
    int M_teammate_reach_cycle;
    //! 第二快队友的预测到达周期
    // 中文：第二快队友的预测到达周期
    int M_second_teammate_reach_cycle;
    //! 队友门将预测的最小到达周期
    // 中文：队友门将预测的最小到达周期
    int M_goalie_reach_cycle;
    //! 对手预测的最小到达周期
    // 中文：对手预测的最小到达周期
    int M_opponent_reach_cycle;
    //! 第二快对手的预测到达周期
    // 中文：第二快对手的预测到达周期
    int M_second_opponent_reach_cycle;

    //! 指向最快可触球队友球员对象的常量指针
    // 中文：指向最快可触球队友球员对象的常量指针
    const PlayerObject * M_fastest_teammate;
    //! 指向第二快可触球队友球员对象的常量指针
    // 中文：指向第二快可触球队友球员对象的常量指针
    const PlayerObject * M_second_teammate;
    //! 指向最快可触球对手球员对象的常量指针
    // 中文：指向最快可触球对手球员对象的常量指针
    const PlayerObject * M_fastest_opponent;
    //! 指向第二快可触球对手球员对象的常量指针
    // 中文：指向第二快可触球对手球员对象的常量指针
    const PlayerObject * M_second_opponent;

    //! 用于智能截球方案的截球信息缓存
    // 中文：用于智能截球方案的截球信息缓存
    std::vector< InterceptInfo > M_self_cache;


    //! 不使用
    // 中文：不使用
    InterceptTable();
    // 不可拷贝
    // 中文：不可拷贝
    InterceptTable( const InterceptTable & );
    InterceptTable & operator=( const InterceptTable & );
public:
    /*!
      \brief 初始化成员变量并预留缓存向量内存
    */
    explicit
    InterceptTable( const WorldModel & world );

    /*!
      \brief 析构函数。不做任何事。
    */
    ~InterceptTable();

    /*!
      \brief 重建所有截球信息
    */
    void update();

    /*!
      \brief 主要通过听到的信息设置队友截球信息
      \param unum 球衣号码
      \param cycle 截球周期
     */
    void hearTeammate( const int unum,
                       const int cycle );

    /*!
      \brief 主要通过听到的信息设置对手截球信息
      \param unum 球衣号码
      \param cycle 截球周期
     */
    void hearOpponent( const int unum,
                       const int cycle );

    /*!
      \brief 获取自机不消耗体力时的最小触球周期
      \return 触球所需的周期值
    */
    int selfReachCycle() const
      {
          return M_self_reach_cycle;
      }

    /*!
      \brief 获取自机消耗体力时的最小触球周期
      \return 触球所需的周期值
    */
    int selfExhaustReachCycle() const
      {
          return M_self_exhaust_reach_cycle;
      }

    /*!
      \brief 获取队友的最小触球周期
      \return 触球所需的周期值
    */
    int teammateReachCycle() const
      {
          return M_teammate_reach_cycle;
      }

    /*!
      \brief 获取第二队友的触球周期
      \return 触球所需的周期值
    */
    int secondTeammateReachCycle() const
      {
          return M_second_teammate_reach_cycle;
      }

    /*!
      \brief 获取队友门将的触球周期
      \return 触球所需的周期值
    */
    int goalieReachCycle() const
      {
          return M_goalie_reach_cycle;
      }

    /*!
      \brief 获取对手的最小触球周期
      \return 触球所需的周期值
    */
    int opponentReachCycle() const
      {
          return M_opponent_reach_cycle;
      }

    /*!
      \brief 获取第二对手的触球周期
      \return 触球所需的周期值
    */
    int secondOpponentReachCycle() const
      {
          return M_second_opponent_reach_cycle;
      }

    /*!
      \brief 获取最快可触球队友对象
      \return 指向 PlayerObject 的常量指针。
      若不存在该球员，则返回 NULL
    */
    const
    PlayerObject * fastestTeammate() const
      {
          return M_fastest_teammate;
      }

    /*!
      \brief 获取第二快可触球队友对象
      \return 指向 PlayerObject 的常量指针。
      若不存在该球员，则返回 NULL
    */
    const
    PlayerObject * secondTeammate() const
      {
          return M_second_teammate;
      }

    /*!
      \brief 获取最快可触球对手对象
      \return 指向 PlayerObject 的常量指针。
      若不存在该球员，则返回 NULL
    */
    const
    PlayerObject * fastestOpponent() const
      {
          return M_fastest_opponent;
      }

    /*!
      \brief 获取第二快可触球对手对象
      \return 指向 PlayerObject 的常量指针。
      若不存在该球员，则返回 NULL
    */
    const
    PlayerObject * secondOpponent() const
      {
          return M_second_opponent;
      }

    /*!
      \brief 获取自机截球方案缓存容器
      \return 截球信息容器的常量引用
    */
    const
    std::vector< InterceptInfo > & selfCache() const
      {
          return M_self_cache;
      }

private:
    /*!
      \brief 清除所有缓存数据
    */
    void clear();

    /*!
      \brief 创建未来球状态的缓存
    */
    void createBallCache();

    /*!
      \brief 预测自机截球
    */
    void predictSelf();

    /*!
      \predict 队友截球
    */
    void predictTeammate();

    /*!
      \predict 对手截球
    */
    void predictOpponent();
};

}

#endif
