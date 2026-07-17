// -*-c++-*-

/*!
  \file stamina_model.h
  \brief player's stamina model Header File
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

// 【中文】本文件定义球员体力模型 StaminaModel 的头文件。
#ifndef RCSC_PLAYER_STAMINA_MODEL_H
#define RCSC_PLAYER_STAMINA_MODEL_H

namespace rcsc {

class PlayerType;
class GameTime;

/*!
  \class StaminaModel
  \brief stamina management class
*/
// 【中文】StaminaModel —— 体力管理类，维护并更新球员的体力、努力、恢复与剩余容量等变量，并提供预测模拟接口。
class StaminaModel {
private:

    //! stamina value
// 中文：体力值。
    double M_stamina;
    //! effort rate
// 中文：努力值（effort rate）。
    double M_effort;
    //! recover rate
// 中文：恢复值（recovery rate）。
    double M_recovery;
    //! remained stamina capacity
// 中文：剩余体力容量。
    double M_capacity;

public:
    /*!
      \brief init members by built-in values
    */
// 【中文】构造函数：用内置默认值初始化各成员。
    StaminaModel();

    /*!
      \brief initialize internal variables with server settings
      \param player_type heterogeneous player type
    */
// 【中文】用服务器设置的球员类型初始化内部变量。
    void init( const PlayerType & player_type );

    //
    // accessor method
    //

    /*!
      \brief get current stamina value
      \return const reference to the current stamina value
    */
    const
// 【中文】获取当前体力值。
    double & stamina() const
      {
          return M_stamina;
      }

    /*!
      \brief get current recovery value
      \return const reference to the current recovery value
    */
    const
// 【中文】获取当前恢复值。
    double & recovery() const
      {
          return M_recovery;
      }

    /*!
      \brief get current effort value
      \return const reference to the current effort value
    */
    const
// 【中文】获取当前努力值。
    double & effort() const
      {
          return M_effort;
      }

    /*!
      \brief get the current remained stamina capacity
      \return stamina capacity value
     */
    const
// 【中文】获取当前剩余体力容量。
    double & capacity() const
      {
          return M_capacity;
      }

    /*!
      \brief check if stamina capacity is empty.
      \return checked result.
     */
// 【中文】判断体力容量是否为空。
    bool capacityIsEmpty() const
      {
          return M_capacity <= 1.0e-5
              && M_capacity >= 0.0;
      }

    //
    // interface for update
    //

    /*!
      \brief update by sense_body information
      \param sensed_stamina stamina value informed by sense_body
      \param sensed_effort effort value informed by sense_body
      \param sensed_capacity stamina capacity value informed by sense_body
      \param current game time that sense_body was received
    */
// 【中文】根据 sense_body 信息更新体力、努力与容量。
    void updateBySenseBody( const double & sensed_stamina,
                            const double & sensed_effort,
                            const double & sensed_capacity,
                            const GameTime & current );

    /*!
      \brief update by fullstate information
      \param fullstate_stamina stamina value informed by fullstate
      \param fullstate_effort effort value informed by fullstate
      \param fullstate_recovery recovery value informed by fullstate
      \param fullstate_capacity stamina capacity value informed by fullstate
     */
// 【中文】根据 fullstate 信息更新体力、努力、恢复与容量。
    void updateByFullstate( const double & fullstate_stamina,
                            const double & fullstate_effort,
                            const double & fullstate_recovery,
                            const double & fullstate_capacity );

    //
    // utility for prediction
    //

    /*!
      \brief simulate stamina variables after one wait.
      \param player_type heterogeneous player type
     */
// 【中文】模拟一次等待后的体力变量。
    void simulateWait( const PlayerType & player_type );

    /*!
      \brief simulate stamina variables after nr waits.
      \param player_type heterogeneous player type
      \param n_wait number of wait cycles (kick, turn, tackle...)
     */
// 【中文】模拟 n 次等待后的体力变量。
    void simulateWaits( const PlayerType & player_type,
                        const int n_wait );

    /*!
      \brief simulate stamina variables after one dash.
      \param player_type heterogeneous player type
      \param dash_power dash power for simulation
     */
// 【中文】模拟一次 dash 后的体力变量。
    void simulateDash( const PlayerType & player_type,
                       const double & dash_power );

    /*!
      \brief simulate stamina variables after nr dashes.
      \param player_type heterogeneous player type
      \param n_dash number of dash cycles
      \param dash_power dash power for simulation
     */
// 【中文】模拟 n 次 dash 后的体力变量。
    void simulateDashes( const PlayerType & player_type,
                         const int n_dash,
                         const double & dash_power );

    /*!
      \brief simulate stamina variables
      \param player_type heterogeneous player type
      \param n_wait number of wait cycles (kick, turn, tackle...)
      \param n_dash number of dash cycles
      \param dash_power dash power for simulation
     */
// 【中文】综合模拟：给定等待次数、dash 次数与 dash 功率。
    void simulate( const PlayerType & player_type,
                   const int n_wait,
                   const int n_dash,
                   const double & dash_power );

    /*!
      \brief get dash power to save recovery
      \param player_type heterogeneous player type
      \param dash_power desired dash power
      \return result dash power
    */
// 【中文】获取兼顾恢复安全的 dash 功率。
    double getSafetyDashPower( const PlayerType & player_type,
                               const double & dash_power ) const;
};

}

#endif
