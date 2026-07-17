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
// PlayerParam 类：用于生成 PlayerType 的权衡（trade-off）参数
class PlayerParam {
private:

    //! parameter map implementation
// 参数映射的实现
    boost::scoped_ptr< ParamMap > M_param_map;

    static const int DEFAULT_PLAYER_TYPES; //!< default number of player types
// 默认球员类型数量
    static const int DEFAULT_SUBS_MAX; //!< default max number of substitution oppotunity
// 默认最大换人次数
    static const int DEFAULT_PT_MAX; //!< default max number of same player type at the same time
// 默认同一时刻同种球员类型的最大数量

    static const bool DEFAULT_ALLOW_MULT_DEFAULT_TYPE; //!< default value for M_allow_mult_default_type
// M_allow_mult_default_type 的默认值

    static const double DEFAULT_PLAYER_SPEED_MAX_DELTA_MIN; //!< default tradeoff parameter. player speed max
// 默认 tradeoff 参数：球员最大速度
    static const double DEFAULT_PLAYER_SPEED_MAX_DELTA_MAX; //!< default tradeoff parameter. player speed max
// 默认 tradeoff 参数：球员最大速度
    static const double DEFAULT_STAMINA_INC_MAX_DELTA_FACTOR; //!< default tradeoff parameter. stamina inc max
// 默认 tradeoff 参数：体力恢复增量最大值

    static const double DEFAULT_PLAYER_DECAY_DELTA_MIN; //!< default tradeoff parameter. player decay
// 默认 tradeoff 参数：球员衰减值
    static const double DEFAULT_PLAYER_DECAY_DELTA_MAX; //!< default tradeoff parameter. player decay
// 默认 tradeoff 参数：球员衰减值
    static const double DEFAULT_INERTIA_MOMENT_DELTA_FACTOR; //!< default tradeoff parameter. inertia moment
// 默认 tradeoff 参数：惯性矩

    static const double DEFAULT_DASH_POWER_RATE_DELTA_MIN; //!< default tradeoff parameter. dash power rate
// 默认 tradeoff 参数：dash 功率比率
    static const double DEFAULT_DASH_POWER_RATE_DELTA_MAX; //!< default tradeoff parameter. dash power rate
// 默认 tradeoff 参数：dash 功率比率
    static const double DEFAULT_PLAYER_SIZE_DELTA_FACTOR; //!< default tradeoff parameter. player size
// 默认 tradeoff 参数：球员体型大小

    static const double DEFAULT_KICKABLE_MARGIN_DELTA_MIN; //!< default tradeoff parameter. kickable margin
// 默认 tradeoff 参数：可踢球边缘
    static const double DEFAULT_KICKABLE_MARGIN_DELTA_MAX; //!< default tradeoff parameter. kickable margin
// 默认 tradeoff 参数：可踢球边缘
    static const double DEFAULT_KICK_RAND_DELTA_FACTOR; //!< default tradeoff parameter. kick rand
// 默认 tradeoff 参数：踢球随机性

    static const double DEFAULT_EXTRA_STAMINA_DELTA_MIN; //!< default tradeoff parameter. extra stamina
// 默认 tradeoff 参数：额外体力
    static const double DEFAULT_EXTRA_STAMINA_DELTA_MAX; //!< default tradeoff parameter. extra stamina
// 默认 tradeoff 参数：额外体力
    static const double DEFAULT_EFFORT_MAX_DELTA_FACTOR; //!< default tradeoff parameter. effort max
// 默认 tradeoff 参数：努力值上限
    static const double DEFAULT_EFFORT_MIN_DELTA_FACTOR; //!< default tradeoff parameter. effort min
// 默认 tradeoff 参数：努力值下限

    static const int    DEFAULT_RANDOM_SEED; //!< default random seed value (should be negative value)
// 默认随机种子（应为负值）

    static const double DEFAULT_NEW_DASH_POWER_RATE_DELTA_MIN; //!< default tradeoff parameter. dash power rate
// 默认 tradeoff 参数：新 dash 功率比率
    static const double DEFAULT_NEW_DASH_POWER_RATE_DELTA_MAX; //!< default tradeoff parameter. dash power rate
// 默认 tradeoff 参数：新 dash 功率比率
    static const double DEFAULT_NEW_STAMINA_INC_MAX_DELTA_FACTOR; //!< default tradeoff parameter. stamina inc max
// 默认 tradeoff 参数：新体力恢复增量最大值

    static const double DEFAULT_KICK_POWER_RATE_DELTA_MIN; //!< default tradeoff parameter. kick power rate
// 默认 tradeoff 参数：踢球功率比率
    static const double DEFAULT_KICK_POWER_RATE_DELTA_MAX; //!< default tradeoff parameter. kick power rate
// 默认 tradeoff 参数：踢球功率比率
    static const double DEFAULT_FOUL_DETECT_PROBABILITY_DELTA_FACTOR; //!< default tradeoff parameter. foul detect probability
// 默认 tradeoff 参数：犯规检测概率

    static const double DEFAULT_CATCHABLE_AREA_L_STRETCH_MIN; //!< default tradeoff parameter. catch area length stretch
// 默认 tradeoff 参数：可接球区域长度拉伸
    static const double DEFAULT_CATCHABLE_AREA_L_STRETCH_MAX; //!< default tradeoff parameter. catch area length stretch
// 默认 tradeoff 参数：可接球区域长度拉伸

    int M_player_types; //!< the number of player types
// 球员类型数量
    int M_subs_max; //!< max number of player substitution oppotunity
// 最大换人次数
    int M_pt_max; //!< max number of same player type at the same time
// 同一时刻同种球员类型的最大数量

    bool M_allow_mult_default_type; //!< if true, the number of default type player is not restricted.
// 为 true 时不限制默认类型球员的数量

    double M_player_speed_max_delta_min; //!< (obsolete) tradeoff parameter for player speed max
// （已废弃）球员最大速度的 tradeoff 参数
    double M_player_speed_max_delta_max; //!< (obsolete) tradeoff parameter for player speed max
// （已废弃）球员最大速度的 tradeoff 参数
    double M_stamina_inc_max_delta_factor; //!< (obsolete) tradeoff parameter for
// （已废弃）体力恢复增量最大值的 tradeoff 参数

    double M_player_decay_delta_min; //!< tradeoff parameter for player decay
// 球员衰减值的 tradeoff 参数
    double M_player_decay_delta_max; //!< tradeoff parameter for player decay
// 球员衰减值的 tradeoff 参数
    double M_inertia_moment_delta_factor; //!< tradeoff parameter for inertia moment
// 惯性矩的 tradeoff 参数

    double M_dash_power_rate_delta_min; //!< (obsolete) tradeoff parameter for dash power rate
// （已废弃）dash 功率比率的 tradeoff 参数
    double M_dash_power_rate_delta_max; //!< (obsolete) tradeoff parameter for dash power rate
// （已废弃）dash 功率比率的 tradeoff 参数
    double M_player_size_delta_factor; //!< (obsolete) tradeoff parameter for player size
// （已废弃）球员体型大小的 tradeoff 参数

    double M_kickable_margin_delta_min; //!< tradeoff parameter for kickable margin
// 可踢球边缘的 tradeoff 参数
    double M_kickable_margin_delta_max; //!< tradeoff parameter for kickable margin
// 可踢球边缘的 tradeoff 参数
    double M_kick_rand_delta_factor; //!< tradeoff parameter for kick rand
// 踢球随机性的 tradeoff 参数

    double M_extra_stamina_delta_min; //!< tradeoff parameter for extra stamina
// 额外体力的 tradeoff 参数
    double M_extra_stamina_delta_max; //!< tradeoff parameter for extra stamina
// 额外体力的 tradeoff 参数
    double M_effort_max_delta_factor; //!< tradeoff parameter for effort max
// 努力值上限的 tradeoff 参数
    double M_effort_min_delta_factor; //!< tradeoff parameter for effort min
// 努力值下限的 tradeoff 参数

    int M_random_seed; //!< seed value to generate hetero parameters
// 生成异质参数的随机种子

    double M_new_dash_power_rate_delta_min; //!< tradeoff parameter for dash power rate
// 新 dash 功率比率的 tradeoff 参数
    double M_new_dash_power_rate_delta_max; //!< tradeoff parameter for dash power rate
// 新 dash 功率比率的 tradeoff 参数
    double M_new_stamina_inc_max_delta_factor; //!< tradeoff parameter for stamina inc max
// 新体力恢复增量最大值的 tradeoff 参数

    // v14
    double M_kick_power_rate_delta_min; //!< tradeoff parameter for kick power rate
// 踢球功率比率的 tradeoff 参数（v14）
    double M_kick_power_rate_delta_max; //!< tradeoff parameter for kick power rate
// 踢球功率比率的 tradeoff 参数（v14）
    double M_foul_detect_probability_delta_factor; //!< tradeoff parameter for foul detect probability
// 犯规检测概率的 tradeoff 参数

    double M_catchable_area_l_stretch_min; //!< tradeoff parameter for catch area length & catch probability
// 可接球区域长度与接球概率的 tradeoff 参数
    double M_catchable_area_l_stretch_max; //!< tradeoff parameter for catch area length & catch probability
// 可接球区域长度与接球概率的 tradeoff 参数

    /*!
      \brief default constructor.

      set default value to variables
      and create parameter map for param parser.
     */
// 默认构造函数：为各变量设置默认值，并为参数解析器创建参数映射
    PlayerParam();

public:
    /*!
      \brief destructor
     */
// 析构函数
    ~PlayerParam();

    //! singleton interface
// 单例接口
    static
    PlayerParam & instance();

    //! const singleton interface
// 常量单例接口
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
// 为各变量设置默认值
    void setDefaultParam();

    /*!
      \brief create parameter map for param parser
     */
// 为参数解析器创建参数映射
    void createMap();

public:
    /*!
      \brief analyze server message
      \param msg raw message string from server
      \param version client version that defines message protocol
      \return result of parse status
     */
// 解析来自服务器的消息
    bool parse( const char * msg,
                const double & version );

private:
    /*!
      \brief analyze version 7 protocol message
      \param msg raw message string from rcssserver
      \return result of parse status
     */
// 解析 version 7 协议消息
    bool parseV7( const char * msg );


public:
    /*!
      \brief convert parameters from monitor protcol data
      \param from monitor protocol data structure
     */
// 从 monitor 协议数据转换参数
    void convertFrom( const rcg::player_params_t & from );

    /*!
      \brief convert parameters to monitor protcol data
      \param to reference to the data structure variable
     */
// 将参数转换为 monitor 协议数据
    void convertTo( rcg::player_params_t & to ) const;

    /*!
      \brief convert to the rcss parameter message
      \return parameter message string
     */
// 转换为 rcss 参数字符串
    std::string toStr() const;


    /*!
      \brief get the number of player types
      \return number of player types
     */
// 获取球员类型的数量
    int playerTypes() const
      {
          return M_player_types;
      }

    /*!
      \brief get the max number of substituion while play_on
      \return max number of substituion
     */
// 获取比赛进行中（play_on）允许的最大换人次数
    int subsMax() const
      {
          return M_subs_max;
      }

    /*!
      \brief get the max number of same player types at the same time
      \return max number of same player type at the same time
     */
// 获取同一时刻允许的同种球员类型最大数量
    int ptMax() const
      {
          return M_pt_max;
      }

    /*!
      \brief get the player_param parameter
      \return player_param parameter
     */
// 获取是否允许多个默认类型球员同时存在
    bool allowMultDefaultType() const
      {
          return M_allow_mult_default_type;
      }

    /*!
      \brief get the player_param parameter
      \return player_param parameter
     */
    const
// 获取球员最大速度增量下限（tradeoff 参数）
    double & playerSpeedMaxDeltaMin() const
      {
          return M_player_speed_max_delta_min;
      }

    /*!
      \brief get the player_param parameter
      \return player_param parameter
     */
    const
// 获取球员最大速度增量上限（tradeoff 参数）
    double & playerSpeedMaxDeltaMax() const
      {
          return M_player_speed_max_delta_max;
      }

    /*!
      \brief get the player_param parameter
      \return player_param parameter
     */
    const
// 获取体力恢复增量最大值的比例因子（tradeoff 参数）
    double & staminaIncMaxDeltaFactor() const
      {
          return M_stamina_inc_max_delta_factor;
      }

    /*!
      \brief get the player_param parameter
      \return player_param parameter
     */
    const
// 获取球员衰减值增量下限（tradeoff 参数）
    double & playerDecayDeltaMin() const
      {
          return M_player_decay_delta_min;
      }

    /*!
      \brief get the player_param parameter
      \return player_param parameter
     */
    const
// 获取球员衰减值增量上限（tradeoff 参数）
    double & playerDecayDeltaMax() const
      {
          return M_player_decay_delta_max;
      }

    /*!
      \brief get the player_param parameter
      \return player_param parameter
     */
    const
// 获取惯性矩增量因子（tradeoff 参数）
    double & inertiaMomentDeltaFactor() const
      {
          return M_inertia_moment_delta_factor;
      }

    /*!
      \brief get the player_param parameter
      \return player_param parameter
     */
    const
// 获取 dash 功率比率增量下限（tradeoff 参数）
    double & dashPowerRateDeltaMin() const
      {
          return M_dash_power_rate_delta_min;
      }

    /*!
      \brief get the player_param parameter
      \return player_param parameter
     */
    const
// 获取 dash 功率比率增量上限（tradeoff 参数）
    double & dashPowerRateDeltaMax() const
      {
          return M_dash_power_rate_delta_max;
      }

    /*!
      \brief get the player_param parameter
      \return player_param parameter
     */
    const
// 获取球员体型大小增量因子（tradeoff 参数）
    double & playerSizeDeltaFactor() const
      {
          return M_player_size_delta_factor;
      }

    /*!
      \brief get the player_param parameter
      \return player_param parameter
     */
    const
// 获取可踢球边缘增量下限（tradeoff 参数）
    double & kickableMarginDeltaMin() const
      {
          return M_kickable_margin_delta_min;
      }

    /*!
      \brief get the player_param parameter
      \return player_param parameter
     */
    const
// 获取可踢球边缘增量上限（tradeoff 参数）
    double & kickableMarginDeltaMax() const
      {
          return M_kickable_margin_delta_max;
      }

    /*!
      \brief get the player_param parameter
      \return player_param parameter
     */
    const
// 获取踢球随机性增量因子（tradeoff 参数）
    double & kickRandDeltaFactor() const
      {
          return M_kick_rand_delta_factor;
      }

    /*!
      \brief get the player_param parameter
      \return player_param parameter
     */
    const
// 获取额外体力增量下限（tradeoff 参数）
    double & extraStaminaDeltaMin() const
      {
          return M_extra_stamina_delta_min;
      }

    /*!
      \brief get the player_param parameter
      \return player_param parameter
     */
    const
// 获取额外体力增量上限（tradeoff 参数）
    double & extraStaminaDeltaMax() const
      {
          return M_extra_stamina_delta_max;
      }

    /*!
      \brief get the player_param parameter
      \return player_param parameter
     */
    const
// 获取努力值上限增量因子（tradeoff 参数）
    double & effortMaxDeltaFactor() const
      {
          return M_effort_max_delta_factor;
      }

    /*!
      \brief get the player_param parameter
      \return player_param parameter
     */
    const
// 获取努力值下限增量因子（tradeoff 参数）
    double & effortMinDeltaFactor() const
      {
          return M_effort_min_delta_factor;
      }

    /*!
      \brief get the player_param parameter
      \return player_param parameter
     */
// 获取生成异质参数的随机种子
    int randomSeed() const
      {
          return M_random_seed;
      }

    /*!
      \brief get the player_param parameter
      \return player_param parameter
     */
    const
// 获取新 dash 功率比率增量下限（tradeoff 参数）
    double & newDashPowerRateDeltaMin() const
      {
          return M_new_dash_power_rate_delta_min;
      }

    /*!
      \brief get the player_param parameter
      \return player_param parameter
     */
    const
// 获取新 dash 功率比率增量上限（tradeoff 参数）
    double & newDashPowerRateDeltaMax() const
      {
          return M_new_dash_power_rate_delta_max;
      }

    /*!
      \brief get the player_param parameter
      \return player_param parameter
     */
    const
// 获取新体力恢复增量最大值因子（tradeoff 参数）
    double & newStaminaIncMaxDeltaFactor() const
      {
          return M_new_stamina_inc_max_delta_factor;
      }

    /*!
      \brief get the player_param parameter
      \return player_param parameter
     */
    const
// 获取踢球功率比率增量下限（tradeoff 参数）
    double & kickPowerRateDeltaMin() const
      {
          return M_kick_power_rate_delta_min;
      }

    /*!
      \brief get the player_param parameter
      \return player_param parameter
     */
    const
// 获取踢球功率比率增量上限（tradeoff 参数）
    double & kickPowerRateDeltaMax() const
      {
          return M_kick_power_rate_delta_max;
      }

    /*!
      \brief get the player_param parameter
      \return player_param parameter
     */
    const
// 获取犯规检测概率增量因子（tradeoff 参数）
    double & foulDetectProbabilityDeltaFactor() const
      {
          return M_foul_detect_probability_delta_factor;
      }

};

}

#endif
