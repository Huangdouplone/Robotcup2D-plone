// -*-c++-*-

/*!
  \file player_param.h
  \brief player_param for rcssserver Header File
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

#ifndef RCSC_PARAM_PLAYER_PARAM_H
#define RCSC_PARAM_PLAYER_PARAM_H

#include <rcsc/rcg/types.h>

#include <boost/scoped_ptr.hpp>

namespace rcsc {

namespace rcg {
struct player_params_t;
}
class ParamMap;

/*!
  \class PlayerParam
  \brief trade-off parameters to generate PlayerType
 */
class PlayerParam {
private:

    //! parameter map implementation
    // 中文：参数映射实现
    boost::scoped_ptr< ParamMap > M_param_map;

    static const int DEFAULT_PLAYER_TYPES; //!< default number of player types
    // 中文：球员类型的默认数量
    static const int DEFAULT_SUBS_MAX; //!< default max number of substitution oppotunity
    // 中文：默认最大换人次数
    static const int DEFAULT_PT_MAX; //!< default max number of same player type at the same time
    // 中文：同一类型球员同时存在的默认最大数量

    static const bool DEFAULT_ALLOW_MULT_DEFAULT_TYPE; //!< default value for M_allow_mult_default_type
    // 中文：M_allow_mult_default_type 的默认值

    static const double DEFAULT_PLAYER_SPEED_MAX_DELTA_MIN; //!< default tradeoff parameter. player speed max
    // 中文：默认权衡参数：球员最大速度
    static const double DEFAULT_PLAYER_SPEED_MAX_DELTA_MAX; //!< default tradeoff parameter. player speed max
    // 中文：默认权衡参数：球员最大速度
    static const double DEFAULT_STAMINA_INC_MAX_DELTA_FACTOR; //!< default tradeoff parameter. stamina inc max
    // 中文：默认权衡参数：体力最大增量

    static const double DEFAULT_PLAYER_DECAY_DELTA_MIN; //!< default tradeoff parameter. player decay
    // 中文：默认权衡参数：球员衰减
    static const double DEFAULT_PLAYER_DECAY_DELTA_MAX; //!< default tradeoff parameter. player decay
    // 中文：默认权衡参数：球员衰减
    static const double DEFAULT_INERTIA_MOMENT_DELTA_FACTOR; //!< default tradeoff parameter. inertia moment
    // 中文：默认权衡参数：惯性矩

    static const double DEFAULT_DASH_POWER_RATE_DELTA_MIN; //!< default tradeoff parameter. dash power rate
    // 中文：默认权衡参数：冲刺功率率
    static const double DEFAULT_DASH_POWER_RATE_DELTA_MAX; //!< default tradeoff parameter. dash power rate
    // 中文：默认权衡参数：冲刺功率率
    static const double DEFAULT_PLAYER_SIZE_DELTA_FACTOR; //!< default tradeoff parameter. player size
    // 中文：默认权衡参数：球员尺寸

    static const double DEFAULT_KICKABLE_MARGIN_DELTA_MIN; //!< default tradeoff parameter. kickable margin
    // 中文：默认权衡参数：可踢余量
    static const double DEFAULT_KICKABLE_MARGIN_DELTA_MAX; //!< default tradeoff parameter. kickable margin
    // 中文：默认权衡参数：可踢余量
    static const double DEFAULT_KICK_RAND_DELTA_FACTOR; //!< default tradeoff parameter. kick rand
    // 中文：默认权衡参数：踢球随机量

    static const double DEFAULT_EXTRA_STAMINA_DELTA_MIN; //!< default tradeoff parameter. extra stamina
    // 中文：默认权衡参数：额外体力
    static const double DEFAULT_EXTRA_STAMINA_DELTA_MAX; //!< default tradeoff parameter. extra stamina
    // 中文：默认权衡参数：额外体力
    static const double DEFAULT_EFFORT_MAX_DELTA_FACTOR; //!< default tradeoff parameter. effort max
    // 中文：默认权衡参数：最大努力值
    static const double DEFAULT_EFFORT_MIN_DELTA_FACTOR; //!< default tradeoff parameter. effort min
    // 中文：默认权衡参数：最小努力值

    static const int    DEFAULT_RANDOM_SEED; //!< default random seed value (should be negative value)
    // 中文：默认随机种子值（应为负值）

    static const double DEFAULT_NEW_DASH_POWER_RATE_DELTA_MIN; //!< default tradeoff parameter. dash power rate
    // 中文：默认权衡参数：冲刺功率率
    static const double DEFAULT_NEW_DASH_POWER_RATE_DELTA_MAX; //!< default tradeoff parameter. dash power rate
    // 中文：默认权衡参数：冲刺功率率
    static const double DEFAULT_NEW_STAMINA_INC_MAX_DELTA_FACTOR; //!< default tradeoff parameter. stamina inc max
    // 中文：默认权衡参数：体力最大增量

    static const double DEFAULT_KICK_POWER_RATE_DELTA_MIN; //!< default tradeoff parameter. kick power rate
    // 中文：默认权衡参数：踢球功率率
    static const double DEFAULT_KICK_POWER_RATE_DELTA_MAX; //!< default tradeoff parameter. kick power rate
    // 中文：默认权衡参数：踢球功率率
    static const double DEFAULT_FOUL_DETECT_PROBABILITY_DELTA_FACTOR; //!< default tradeoff parameter. foul detect probability
    // 中文：默认权衡参数：犯规检测概率

    static const double DEFAULT_CATCHABLE_AREA_L_STRETCH_MIN; //!< default tradeoff parameter. catch area length stretch
    // 中文：默认权衡参数：接球区域长度拉伸
    static const double DEFAULT_CATCHABLE_AREA_L_STRETCH_MAX; //!< default tradeoff parameter. catch area length stretch
    // 中文：默认权衡参数：接球区域长度拉伸

    int M_player_types; //!< the number of player types
    // 中文：球员类型的数量
    int M_subs_max; //!< max number of player substitution oppotunity
    // 中文：球员替换机会的最大次数
    int M_pt_max; //!< max number of same player type at the same time
    // 中文：同时同类型球员的最大数量

    bool M_allow_mult_default_type; //!< if true, the number of default type player is not restricted.
    // 中文：若为 true，则默认类型球员的数量不受限制。

    double M_player_speed_max_delta_min; //!< (obsolete) tradeoff parameter for player speed max
    // 中文：（已废弃）关于球员最大速度的权衡参数
    double M_player_speed_max_delta_max; //!< (obsolete) tradeoff parameter for player speed max
    // 中文：（已废弃）关于球员最大速度的权衡参数
    double M_stamina_inc_max_delta_factor; //!< (obsolete) tradeoff parameter for
    // 中文：（已废弃）……的权衡参数

    double M_player_decay_delta_min; //!< tradeoff parameter for player decay
    // 中文：球员衰减的权衡参数
    double M_player_decay_delta_max; //!< tradeoff parameter for player decay
    // 中文：球员衰减的权衡参数
    double M_inertia_moment_delta_factor; //!< tradeoff parameter for inertia moment
    // 中文：惯性力矩的权衡参数

    double M_dash_power_rate_delta_min; //!< (obsolete) tradeoff parameter for dash power rate
    // 中文：（已废弃）关于冲刺功率率的权衡参数
    double M_dash_power_rate_delta_max; //!< (obsolete) tradeoff parameter for dash power rate
    // 中文：（已废弃）关于冲刺功率率的权衡参数
    double M_player_size_delta_factor; //!< (obsolete) tradeoff parameter for player size
    // 中文：（已废弃）关于球员尺寸的权衡参数

    double M_kickable_margin_delta_min; //!< tradeoff parameter for kickable margin
    // 中文：可踢球边界余量的权衡参数
    double M_kickable_margin_delta_max; //!< tradeoff parameter for kickable margin
    // 中文：可踢球边界余量的权衡参数
    double M_kick_rand_delta_factor; //!< tradeoff parameter for kick rand
    // 中文：踢球随机性的权衡参数

    double M_extra_stamina_delta_min; //!< tradeoff parameter for extra stamina
    // 中文：额外体力的权衡参数
    double M_extra_stamina_delta_max; //!< tradeoff parameter for extra stamina
    // 中文：额外体力的权衡参数
    double M_effort_max_delta_factor; //!< tradeoff parameter for effort max
    // 中文：最大努力值的权衡参数
    double M_effort_min_delta_factor; //!< tradeoff parameter for effort min
    // 中文：最小努力值的权衡参数

    int M_random_seed; //!< seed value to generate hetero parameters
    // 中文：生成异构参数的种子值

    double M_new_dash_power_rate_delta_min; //!< tradeoff parameter for dash power rate
    // 中文：冲刺功率比率的权衡参数
    double M_new_dash_power_rate_delta_max; //!< tradeoff parameter for dash power rate
    // 中文：冲刺功率比率的权衡参数
    double M_new_stamina_inc_max_delta_factor; //!< tradeoff parameter for stamina inc max
    // 中文：最大体力恢复的权衡参数

    // v14
    // 中文：v14
    double M_kick_power_rate_delta_min; //!< tradeoff parameter for kick power rate
    // 中文：踢球功率比率的权衡参数
    double M_kick_power_rate_delta_max; //!< tradeoff parameter for kick power rate
    // 中文：踢球功率比率的权衡参数
    double M_foul_detect_probability_delta_factor; //!< tradeoff parameter for foul detect probability
    // 中文：犯规检测概率的权衡参数

    double M_catchable_area_l_stretch_min; //!< tradeoff parameter for catch area length & catch probability
    // 中文：接球区域长度与接球概率的权衡参数
    double M_catchable_area_l_stretch_max; //!< tradeoff parameter for catch area length & catch probability
    // 中文：接球区域长度与接球概率的权衡参数

    /*!
      \brief default constructor.

      set default value to variables
      and create parameter map for param parser.
     */
    PlayerParam();

public:
    /*!
      \brief destructor
     */
    ~PlayerParam();

    //! singleton interface
    // 中文：单例接口
    static
    PlayerParam & instance();

    //! const singleton interface
    // 中文：常量单例接口
    inline
    static const
    PlayerParam & i()
      {
          return instance();
      }

private:
    /*!
      \brief set default value to variables
     */
    void setDefaultParam();

    /*!
      \brief create parameter map for param parser
     */
    void createMap();

public:
    /*!
      \brief analyze server message
      \param msg raw message string from server
      \param version client version that defines message protocol
      \return result of parse status
     */
    bool parse( const char * msg,
                const double & version );

private:
    /*!
      \brief analyze version 7 protocol message
      \param msg raw message string from rcssserver
      \return result of parse status
     */
    bool parseV7( const char * msg );


public:
    /*!
      \brief convert parameters from monitor protcol data
      \param from monitor protocol data structure
     */
    void convertFrom( const rcg::player_params_t & from );

    /*!
      \brief convert parameters to monitor protcol data
      \param to reference to the data structure variable
     */
    void convertTo( rcg::player_params_t & to ) const;

    /*!
      \brief convert to the rcss parameter message
      \return parameter message string
     */
    std::string toStr() const;


    /*!
      \brief get the number of player types
      \return number of player types
     */
    int playerTypes() const
      {
          return M_player_types;
      }

    /*!
      \brief get the max number of substituion while play_on
      \return max number of substituion
     */
    int subsMax() const
      {
          return M_subs_max;
      }

    /*!
      \brief get the max number of same player types at the same time
      \return max number of same player type at the same time
     */
    int ptMax() const
      {
          return M_pt_max;
      }

    /*!
      \brief get the player_param parameter
      \return player_param parameter
     */
    bool allowMultDefaultType() const
      {
          return M_allow_mult_default_type;
      }

    /*!
      \brief get the player_param parameter
      \return player_param parameter
     */
    const
    double & playerSpeedMaxDeltaMin() const
      {
          return M_player_speed_max_delta_min;
      }

    /*!
      \brief get the player_param parameter
      \return player_param parameter
     */
    const
    double & playerSpeedMaxDeltaMax() const
      {
          return M_player_speed_max_delta_max;
      }

    /*!
      \brief get the player_param parameter
      \return player_param parameter
     */
    const
    double & staminaIncMaxDeltaFactor() const
      {
          return M_stamina_inc_max_delta_factor;
      }

    /*!
      \brief get the player_param parameter
      \return player_param parameter
     */
    const
    double & playerDecayDeltaMin() const
      {
          return M_player_decay_delta_min;
      }

    /*!
      \brief get the player_param parameter
      \return player_param parameter
     */
    const
    double & playerDecayDeltaMax() const
      {
          return M_player_decay_delta_max;
      }

    /*!
      \brief get the player_param parameter
      \return player_param parameter
     */
    const
    double & inertiaMomentDeltaFactor() const
      {
          return M_inertia_moment_delta_factor;
      }

    /*!
      \brief get the player_param parameter
      \return player_param parameter
     */
    const
    double & dashPowerRateDeltaMin() const
      {
          return M_dash_power_rate_delta_min;
      }

    /*!
      \brief get the player_param parameter
      \return player_param parameter
     */
    const
    double & dashPowerRateDeltaMax() const
      {
          return M_dash_power_rate_delta_max;
      }

    /*!
      \brief get the player_param parameter
      \return player_param parameter
     */
    const
    double & playerSizeDeltaFactor() const
      {
          return M_player_size_delta_factor;
      }

    /*!
      \brief get the player_param parameter
      \return player_param parameter
     */
    const
    double & kickableMarginDeltaMin() const
      {
          return M_kickable_margin_delta_min;
      }

    /*!
      \brief get the player_param parameter
      \return player_param parameter
     */
    const
    double & kickableMarginDeltaMax() const
      {
          return M_kickable_margin_delta_max;
      }

    /*!
      \brief get the player_param parameter
      \return player_param parameter
     */
    const
    double & kickRandDeltaFactor() const
      {
          return M_kick_rand_delta_factor;
      }

    /*!
      \brief get the player_param parameter
      \return player_param parameter
     */
    const
    double & extraStaminaDeltaMin() const
      {
          return M_extra_stamina_delta_min;
      }

    /*!
      \brief get the player_param parameter
      \return player_param parameter
     */
    const
    double & extraStaminaDeltaMax() const
      {
          return M_extra_stamina_delta_max;
      }

    /*!
      \brief get the player_param parameter
      \return player_param parameter
     */
    const
    double & effortMaxDeltaFactor() const
      {
          return M_effort_max_delta_factor;
      }

    /*!
      \brief get the player_param parameter
      \return player_param parameter
     */
    const
    double & effortMinDeltaFactor() const
      {
          return M_effort_min_delta_factor;
      }

    /*!
      \brief get the player_param parameter
      \return player_param parameter
     */
    int randomSeed() const
      {
          return M_random_seed;
      }

    /*!
      \brief get the player_param parameter
      \return player_param parameter
     */
    const
    double & newDashPowerRateDeltaMin() const
      {
          return M_new_dash_power_rate_delta_min;
      }

    /*!
      \brief get the player_param parameter
      \return player_param parameter
     */
    const
    double & newDashPowerRateDeltaMax() const
      {
          return M_new_dash_power_rate_delta_max;
      }

    /*!
      \brief get the player_param parameter
      \return player_param parameter
     */
    const
    double & newStaminaIncMaxDeltaFactor() const
      {
          return M_new_stamina_inc_max_delta_factor;
      }

    /*!
      \brief get the player_param parameter
      \return player_param parameter
     */
    const
    double & kickPowerRateDeltaMin() const
      {
          return M_kick_power_rate_delta_min;
      }

    /*!
      \brief get the player_param parameter
      \return player_param parameter
     */
    const
    double & kickPowerRateDeltaMax() const
      {
          return M_kick_power_rate_delta_max;
      }

    /*!
      \brief get the player_param parameter
      \return player_param parameter
     */
    const
    double & foulDetectProbabilityDeltaFactor() const
      {
          return M_foul_detect_probability_delta_factor;
      }

};

}

#endif
