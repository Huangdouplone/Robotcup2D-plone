// -*-c++-*-
// 【中文】本文件为异构球员参数（PlayerType / PlayerTypeSet）的头文件。

/*!
  \file player_type.h
  \brief heterogenious player parametor Header File
*/

/*
 *Copyright:

 Copyright (C) Hidehisa AKIYAMA, Hiroki SHIMORA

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

#ifndef RCSC_PARAM_PLAYER_TYPE_H
#define RCSC_PARAM_PLAYER_TYPE_H

#include <rcsc/geom/vector_2d.h>
#include <rcsc/rcg/types.h>
#include <rcsc/soccer_math.h>
#include <rcsc/types.h>

#include <map>
#include <vector>
#include <iostream>

namespace rcsc {

/*!
  \class PlayerType
  \brief heterogeneous player parametor class
 */
// 【中文】PlayerType —— 异构球员（heterogeneous player）参数类，封装速度、体力、踢球等球员能力参数。
class PlayerType {
private:
    int M_id; //!< player type id
// 中文：球员类型 ID。
    double M_player_speed_max; //!< maximum speed
// 中文：最大速度。
    double M_stamina_inc_max; //!< stamina inc max
// 中文：体力增量最大值。
    double M_player_decay; //!< player decay
// 中文：球员速度衰减系数。
    double M_inertia_moment; //!< inertia moment
// 中文：惯性力矩。
    double M_dash_power_rate; //!< dash power rate
// 中文：冲刺功率系数。
    double M_player_size; //!< player radius
// 中文：球员半径（体型大小）。
    double M_kickable_margin; //!< kickable area margin
// 中文：可踢区外扩边距。
    double M_kick_rand; //!< kick random
// 中文：踢球随机误差。
    double M_extra_stamina; //!< extra stamina value
// 中文：额外体力值。
    double M_effort_max; //!< maximum(initial) effort
// 中文：最大（初始）effort 值。
    double M_effort_min; //!< minimum effort
// 中文：最小 effort 值。
    // v14
// 中文：v14 协议新增的参数。
    double M_kick_power_rate; //!< kick power rate
// 中文：踢球功率系数。
    double M_foul_detect_probability; //!< foul detect probability
// 中文：犯规检测概率。
    double M_catchable_area_l_stretch; //!< catch area length stretch factor
// 中文：接球区长度拉伸系数。

    //
    // additional parameters
// 中文：以下为附加参数。
    //

    double M_kickable_area; //!< cached kickable area
// 中文：缓存的可踢球半径。
    double M_reliable_catchable_dist; //!< cached reliable catchable dist
// 中文：缓存的可靠接球距离。
    double M_max_catchable_dist; //!< cached maximum catchable dist
// 中文：缓存的最大接球距离。

    // if player's dprate & effort is not enough,
    // player never reach player_speed_max
// 中文：若球员的冲刺功率系数与 effort 不足，则永远无法达到 player_speed_max。
    double M_real_speed_max;

    double M_player_speed_max2; // squared value
// 中文：最大速度的平方值。
    double M_real_speed_max2;   // squared value
// 中文：实际可达最大速度的平方值。

    //! dash cycles to reach max speed
// 中文：达到最大速度所需的冲刺周期数。
    int M_cycles_to_reach_max_speed;

    //! distance table by continuous dashes from the velocity 0.
// 中文：从静止开始连续冲刺得到的距离表。
    std::vector< double > M_dash_distance_table;

    // stamina cconsumption table by continuous dashes
// 中文：连续冲刺的体力消耗表（已注释）。
    //std::vector< double > M_stamina_table;

public:
    /*!
      \brief default constructor. create default type parameter using ServerParam
     */
// 【中文】默认构造函数：使用 ServerParam 创建默认球员类型参数。
    PlayerType();

    /*!
      \brief construct with message from rcssserver
      \param server_msg raw message from rcssserver
      \param version client version that determins message protocol
    */
// 【中文】由 rcssserver 发来的消息构造（按协议版本解析）。
    PlayerType( const char * server_msg,
                const double & version );

    /*!
      \brief construct with monitor protocol
      \param from monitor protocol data
     */
    explicit
// 【中文】由 monitor 协议数据构造。
    PlayerType( const rcg::player_type_t & from );

    /*!
      \brief conver to the monitor protocol format
      \param to reference to the data variable.
     */
// 【中文】转换为 monitor 协议格式数据。
    void convertTo( rcg::player_type_t & to ) const;

    /*!
      \brief convert to the rcss parameter message
      \return parameter message string
     */
// 【中文】转换为 rcss 参数消息字符串。
    std::string toStr() const;

private:

    /*!
      \brief set default values by ServerParam.
     */
// 【中文】由 ServerParam 设置默认参数值。
    void setDefault();

    /*!
      \brief analyze version 8 protocol server message
      \param msg raw message string from rcssserver
     */
// 【中文】解析 v8 协议服务器消息。
    void parseV8( const char * msg );

    /*!
      \brief analyze version 7 protocol server message
      \param msg raw message string from rcssserver
     */
// 【中文】解析 v7 协议服务器消息。
    void parseV7( const char * msg );

    /*!
      \brief set additional parameters
     */
// 【中文】计算并缓存附加参数（如实际可达最大速度、冲刺距离表等）。
    void initAdditionalParams();

public:

    /*!
      \brief get the player_type parameter
      \return player_type parameter
     */
// 【中文】获取球员类型 ID。
    int id() const
      {
          return M_id;
      }

    /*!
      \brief get the player_type parameter
      \return player_type parameter
     */
    const
// 【中文】获取最大速度。
    double & playerSpeedMax() const
      {
          return M_player_speed_max;
      }

    /*!
      \brief get the player_type parameter
      \return player_type parameter
     */
    const
// 【中文】获取体力增量最大值。
    double & staminaIncMax() const
      {
          return M_stamina_inc_max;
      }

    /*!
      \brief get the player_type parameter
      \return player_type parameter
     */
    const
// 【中文】获取球员速度衰减系数。
    double & playerDecay() const
      {
          return M_player_decay;
      }

    /*!
      \brief get the player_type parameter
      \return player_type parameter
     */
    const
// 【中文】获取惯性力矩。
    double & inertiaMoment() const
      {
          return M_inertia_moment;
      }

    /*!
      \brief get the player_type parameter
      \return player_type parameter
     */
    const
// 【中文】获取冲刺功率系数。
    double & dashPowerRate() const
      {
          return M_dash_power_rate;
      }

    /*!
      \brief get the player_type parameter
      \return player_type parameter
     */
    const
// 【中文】获取球员半径（体型大小）。
    double & playerSize() const
      {
          return M_player_size;
      }

    /*!
      \brief get the player_type parameter
      \return player_type parameter
     */
    const
// 【中文】获取可踢区外扩边距。
    double & kickableMargin() const
      {
          return M_kickable_margin;
      }

    /*!
      \brief get the player_type parameter
      \return player_type parameter
     */
    const
// 【中文】获取踢球随机误差。
    double & kickRand() const
      {
          return M_kick_rand;
      }

    /*!
      \brief get the player_type parameter
      \return player_type parameter
     */
    const
// 【中文】获取额外体力值。
    double & extraStamina() const
      {
          return M_extra_stamina;
      }

    /*!
      \brief get the player_type parameter
      \return player_type parameter
     */
    const
// 【中文】获取最大（初始）effort 值。
    double & effortMax() const
      {
          return M_effort_max;
      }

    /*!
      \brief get the player_type parameter
      \return player_type parameter
     */
    const
// 【中文】获取最小 effort 值。
    double & effortMin() const
      {
          return M_effort_min;
      }

    /*!
      \brief get the player_type parameter
      \return player_type parameter
     */
    const
// 【中文】获取踢球功率系数。
    double & kickPowerRate() const
      {
          return M_kick_power_rate;
      }

    /*!
      \brief get the player_type parameter
      \return player_type parameter
     */
    const
// 【中文】获取犯规检测概率。
    double & foulDetectProbability() const
      {
          return M_foul_detect_probability;
      }

    /*!
      \brief get the player_type parameter
      \return player_type parameter
     */
    const
// 【中文】获取接球区长度拉伸系数。
    double & catchAreaLengthStretch() const
      {
          return M_catchable_area_l_stretch;
      }

    ////////////////////////////////////////////////
    // additional parameters
// 中文：以下为附加参数（缓存值）。

    /*!
      \brief get the maximum kickable radius
      \return maximum kickable radius
     */
    const
// 【中文】获取缓存的可踢球半径。
    double & kickableArea() const
      {
          return M_kickable_area;
      }

    /*!
      \brief get reliable catchable distance
      \return threshold distance not to fail
     */
// 【中文】获取可靠接球距离（不失误的阈值距离）。
    double reliableCatchableDist() const;

    /*!
      \brief get reliable catchable distance
      \param prob threshold of catch probability
      \return threshold distance that catch probability is greater equal to prob.
      if catch_probalibity server parameter is not 1, this method returns 0.0
     */
// 【中文】获取接球概率不小于 prob 的可靠接球距离。
    double reliableCatchableDist( const double prob ) const;

    /*!
      \brief get catch probability
      \param dist distance of player and ball
      \return probability of successful catching
     */
// 【中文】获取在给定球员-球距离下的接球成功概率。
    double getCatchProbability( const double dist ) const;

    /*!
      \brief get the maximum catchable distance
      \return maximum catchable distance
     */
    const
// 【中文】获取缓存的最大接球距离。
    double & maxCatchableDist() const
      {
          return M_max_catchable_dist;
      }

    /*!
      \brief get the reachable speed max
      \return reachable speed max
     */
    const
// 【中文】获取实际可达的最大速度。
    double & realSpeedMax() const
      {
          return M_real_speed_max;
      }

    /*!
      \brief get the squared player speed max
      \return squared player speed max
     */
    const
// 【中文】获取最大速度的平方值。
    double & playerSpeedMax2() const
      {
          return M_player_speed_max2;
      }

    /*!
      \brief get the squared real speed max
      \return squared real speed max
     */
    const
// 【中文】获取实际可达最大速度的平方值。
    double & realSpeedMax2() const
      {
          return M_real_speed_max2;
      }

    /*!
      \brief get dash reachable distance table
      \return const reference to the distance table container
     */
    const
// 【中文】获取连续冲刺距离表（常引用）。
    std::vector< double > & dashDistanceTable() const
      {
          return M_dash_distance_table;
      }

    ////////////////////////////////////////////////
    /*!
      \brief calculate enable cycles to keep to dash using max power
      \param dash_power used dash power
      \param current_stamina current agent's stamina
      \param current_recovery current agent's recovery
      \return max cycles to keep same dash power
    */
// 【中文】估算在保持指定冲刺功率下、能维持的最大周期数。
    int getMaxDashCyclesSavingRecovery( const double & dash_power,
                                        const double & current_stamina,
                                        const double & current_recovery ) const;

    /*
      \brief estimate the number of available dashes with max power
      \param stamina available stamina
      \return estimated cycle
     */
    //int maxDashCyclesWith( const double & stamina ) const;

    /*
      \brief get the consumed stamina value after nr dashes with the max power
      from the velocity 0.
      \param n_dash dash count
      \return consumed stamina value

      this method can be used when player's recover is not decayed.
     */
    //double consumedStaminaAfterNrDash( const int n_dash ) const;

    ////////////////////////////////////////////////
    /*!
      \brief estimate cycles to reach max speed from zero.
      \param dash_power used dash power
      \return estimated cycles to reach.
    */
// 【中文】估算从静止到达最大速度所需的周期数。
    int cyclesToReachMaxSpeed( const double & dash_power ) const;

    /*!
      \brief estimate cycles to reach max speed from zero using max dash power.
      \return estimated cycles to reach.

      returned value is calculated by initAdditionalParams()
    */
// 【中文】返回由 initAdditionalParams 计算的到达最大速度周期数。
    int cyclesToReachMaxSpeed() const
      {
          return M_cycles_to_reach_max_speed;
      }
    ////////////////////////////////////////////////
    /*!
      \brief estimate cycles to reach the specific distance with start speed 0.
      \param dash_dist distance to reach
      \return estimated cycles to reach
    */
// 【中文】估算从静止到达指定距离所需的周期数。
    int cyclesToReachDistance( const double & dash_dist ) const;
    ////////////////////////////////////////////////
    /*!
      \brief check if this type player can over player_speed_max
      \param dash_power used dash_power
      \param effort current effort value
      \return true if player has the potential to go over the max speed
     */
// 【中文】判断该球员是否有潜力超过 player_speed_max。
    bool canOverSpeedMax( const double & dash_power,
                          const double & effort ) const
      {
          return ( std::fabs( dash_power ) * dashPowerRate() * effort
                   > playerSpeedMax() * ( 1.0 - playerDecay() ) );
      }
    ////////////////////////////////////////////////
    /*!
      \brief estimate dash power to keep max speed
      \param effort current agent's effort
      \return conserved dash power
    */
// 【中文】估算为保持最大速度所需的冲刺功率。
    double getDashPowerToKeepMaxSpeed( const double & effort ) const;

    /*!
      \brief estimate dash power to keep max speed with max effort value
      \return conserved dash power
    */
// 【中文】以最大 effort 估算保持最大速度所需的冲刺功率。
    double getDashPowerToKeepMaxSpeed() const
      {
          return getDashPowerToKeepMaxSpeed( effortMax() );
      }

    /*!
      \brief estimate dash power to keep the specified speed
      \param speed the desired speed
      \param effort current effort value
      \return estimated dash power, but not normalized
     */
// 【中文】估算为保持指定速度所需的冲刺功率（未归一化）。
    double getDashPowerToKeepSpeed( const double & speed,
                                    const double & effort ) const
      {
          return speed * ( ( 1.0 - playerDecay() )
                           / ( dashPowerRate() * effort ) );
      }

    /*!
      \brief estimate one cycle stamina comsumption to keep mas speed
      \return get the comsumed stamina value
     */
// 【中文】获取保持最大速度时单周期消耗的体力。
    double getOneStepStaminaComsumption() const
      {
          return getDashPowerToKeepMaxSpeed( effortMax() ) - staminaIncMax();
      }


    ////////////////////////////////////////////////
    /*!
      \brief calculate kick rate
      \param ball_dist ball distance from agent
      \param dir_diff ball angle difference from agent body angle
      \return kick rate value
    */
// 【中文】根据球距与角度差计算踢球速率。
    double kickRate( const double & ball_dist,
                     const double & dir_diff ) const;

    /*!
      \brief calculate dash rate
      \param effort current effort value
      \return dash power rate multiplied by effort
     */
// 【中文】计算冲刺速率（effort × 冲刺功率系数）。
    double dashRate( const double & effort ) const
      {
          return effort * dashPowerRate();
      }

    /*!
      \brief calculate dash rate
      \param effort current effort value
      \param rel_dir dash direction
      \return dash power rate multiplied by effort
     */
// 【中文】计算带方向的冲刺速率。
    double dashRate( const double & effort,
                     const double & rel_dir ) const;

    /*!
      \brief calculate effective turn angle
      \param command_moment turn command argument
      \param speed current speed
      \return estimated result turn angle
     */
// 【中文】计算有效转身角度。
    double effectiveTurn( const double & command_moment,
                          const double & speed ) const
      {
          return command_moment / ( 1.0 + inertiaMoment() * speed );
      }

    /*!
      \brief calculate final reachable speed
      \param dash_power used dash power
      \param effort current effort
      \return maximal speed value with the specified params
     */
// 【中文】计算在指定冲刺功率与 effort 下的最终可达速度。
    double finalSpeed( const double & dash_power,
                       const double & effort ) const
      {
          return std::min( playerSpeedMax(),
                           ( ( std::fabs(dash_power) * dashPowerRate() * effort ) // == accel
                             / ( 1.0 - playerDecay() ) ) ); // sum inf geom series
      }
    ////////////////////////////////////////////////
    /*!
      \brief calculate inertia movement vector
      \param initial_vel initial velocity vector
      \param n_step cycles to be estimated
      \return total travel vector
     */
// 【中文】计算惯性运动若干周期后的位移向量。
    Vector2D inertiaTravel( const Vector2D & initial_vel,
                            const int n_step ) const
      {
          return inertia_n_step_travel( initial_vel, n_step, playerDecay() );
      }

    /*!
      \brief calculate reach point
      \param initial_pos initial point
      \param initial_vel initial velocity vector
      \param n_step cycles to be estimated
      \return the reached point
     */
// 【中文】计算惯性运动若干周期后到达的点。
    Vector2D inertiaPoint( const Vector2D & initial_pos,
                           const Vector2D & initial_vel,
                           const int n_step ) const
      {
          return inertia_n_step_point( initial_pos,
                                       initial_vel,
                                       n_step,
                                       playerDecay() );
      }

    /*!
      \brief calculate total ineartia movement vector
      \param initial_vel initial velocity vector
      \return total travel vector when plyer stops
     */
// 【中文】计算球员停止时的总位移向量。
    Vector2D inertiaFinalTravel( const Vector2D & initial_vel ) const
      {
          return inertia_final_travel( initial_vel, playerDecay() );
      }

    /*!
      \brief calculate final reach point
      \param initial_pos initial position
      \param initial_vel initial velocity vector
      \return the reached point when player stops
     */
// 【中文】计算球员停止时到达的点。
    Vector2D inertiaFinalPoint( const Vector2D & initial_pos,
                                const Vector2D & initial_vel ) const
      {
          return inertia_final_point( initial_pos, initial_vel, playerDecay() );
      }

    ////////////////////////////////////////////////
    /*!
      \brief normalize accel range when try to new dash(accel_mag, accel_angle)
      \param velocity current agent's velocity
      \param accel_angle accel angle -> agent's body angle or reversed body angle.
      \param accel_mag pointer to accel magnitude variable
      \return true if normalized, false otherwise.
    */
// 【中文】normalizeAccel（角度版）：归一化新冲刺的加速度范围（给定加速度角度）。
    bool normalizeAccel( const Vector2D & velocity,
                         const AngleDeg & accel_angle,
                         double * accel_mag ) const;

    /*!
      \brief normalize accel range when try to new dash(accel)
      \param velocity current agent's velocity
      \param accel new accel
      \return true if normalized, false otherwise
    */
// 【中文】normalizeAccel（向量版）：归一化新冲刺的加速度向量。
    bool normalizeAccel( const Vector2D & velocity,
                         Vector2D * accel ) const;

    /*!
      \brief output parameters to stream
      \param os reference to the output stream
      \return reference to the output stream
     */
// 【中文】PlayerType::print：将参数输出到流。
    std::ostream & print( std::ostream & os ) const;
};


///////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////

/*!
  \class PlayerTypeSet
  \brief PlayerType parameter holder
*/
// 【中文】PlayerTypeSet —— 球员参数集合（单例），持有所有异构球员类型参数。
class PlayerTypeSet {
public:
    //! typedef of the player type contaier. key: id, value: player type
// 中文：球员类型容器类型定义（key: id，value: 球员类型）。
    typedef std::map< int, PlayerType > PlayerTypeMap;
private:
    //! map for hetero player id and parameter
// 中文：异构球员 ID 与参数的映射表。
    PlayerTypeMap M_player_type_map;

    //! dummy player type parameter
// 中文：占位（dummy）球员类型参数。
    PlayerType M_dummy_type;

    /*!
      \brief create dummy type. private access for singleton.
     */
// 【中文】私有构造函数（供单例使用），创建占位类型。
    PlayerTypeSet();

public:
    /*!
      \brief destcut members
     */
// 【中文】析构函数：释放成员。
    ~PlayerTypeSet();

    /*!
      \brief singleton interface. get player type set instance
      \return reference to the player type set instance
     */
    static
// 【中文】单例接口：获取 PlayerTypeSet 实例。
    PlayerTypeSet & instance();

    /*!
      \brief singleton interface. get player type set instance
      \return const reference to the player type set instance
     */
    inline
    static const
// 【中文】单例接口（内联）：获取实例的 const 引用。
    PlayerTypeSet & i()
      {
          return instance();
      }

    /*!
      \brief regenerate default player type parameter using server param
     */
// 【中文】使用 server param 重新生成默认球员类型参数。
    void resetDefaultType();

    /*!
      \brief add new player type parameter
      \param param const reference to the new parameter object
     */
// 【中文】插入新的球员类型参数。
    void insert( const PlayerType & param );

private:
    /*!
      \brief regenerate dummy player type parameter
      using the most effective parameter in existing parameters

      Generated player type parameter will be the fastest type
     */
// 【中文】用现有参数中最有效的参数生成占位类型（最快类型）。
    void createDummyType();

public:

    /*!
      \brief get player type map
      \return const reference to the player type map object
     */
    const
// 【中文】获取球员类型映射表（常引用）。
    PlayerTypeMap & playerTypeMap() const
      {
          return M_player_type_map;
      }

    /*!
      \brief get player type parameter that Id is id
      \param id wanted player type Id
      \return const pointer to the player type parameter object
     */
    const
// 【中文】按 ID 获取对应球员类型参数的常指针。
    PlayerType * get( const int id ) const;

    /*!
      \brief put parameters to the output stream
      \param os reference to the output stream
      \return reference to the output stream
     */
// 【中文】PlayerTypeSet::print：将参数集合输出到流。
    std::ostream & print( std::ostream & os ) const;
};

}

#endif
