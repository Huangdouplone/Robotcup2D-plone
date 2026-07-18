// -*-c++-*-
/*!
  \file receiver_intelligence.h
  \brief 接球者智能模块 — 卡位防截、体力策略、行动链预规划
*/

#ifndef RECEIVER_INTELLIGENCE_H
#define RECEIVER_INTELLIGENCE_H

#include <rcsc/geom/vector_2d.h>
#include <rcsc/geom/angle_deg.h>
#include <vector>

namespace rcsc {
class WorldModel;
}

/*!
  \struct ReceiveContext
  \brief 接球者接收到的完整上下文信息
*/
struct ReceiveContext {
    rcsc::Vector2D heard_pos_;
    // Heard pass target point
    // 中文：听到的传球目标点
    rcsc::Vector2D ball_pos_;
    // Current ball position
    // 中文：当前球位置
    rcsc::Vector2D ball_vel_;
    // Ball velocity (for arrival time estimate)
    // 中文：球速度（用于估算到达时间）
    rcsc::Vector2D self_pos_;
    rcsc::Vector2D self_vel_;
    double self_stamina_;
    double max_dash_power_;
    double kickable_area_;
    int self_min_;
    // Interception arrival cycle
    // 中文：截球到达周期
    int opp_min_;
    // Opponent interception arrival cycle
    // 中文：对手截球到达周期
    int self_unum_;

    // Nearby opponent positions (sorted, nearest first).
    // 中文：附近对手位置（已排序,最近的在前面）
    std::vector< rcsc::Vector2D > near_opp_positions_;
    int near_opp_count_;
    // Actual number of opponents
    // 中文：实际对手数

    // Urgency-related
    // 中文：急迫性相关
    double ball_eta_;
    // Estimated cycles for ball to reach target point
    // 中文：球到达目标点的预计周期数
    bool is_scoring_chance_;
    // In scoring-chance zone?
    // 中文：是否在得分机会区域

    ReceiveContext()
        : self_stamina_( 0.0 )
        , max_dash_power_( 100.0 )
        , kickable_area_( 1.0 )
        , self_min_( 100 )
        , opp_min_( 100 )
        , self_unum_( 0 )
        , near_opp_count_( 0 )
        , ball_eta_( 0.0 )
        , is_scoring_chance_( false )
    { }
};

/*!
  \struct ReceivePlan
  \brief 接球者智能规划的输出
*/
struct ReceivePlan {
    rcsc::Vector2D optimal_position_;
    // Optimal receiving position (may deviate from original pass point to block)
    // 中文：最优接球位置（可能偏离原始传球点以卡位）
    rcsc::Vector2D original_target_;
    // Original pass target point
    // 中文：原始传球目标点
    double optimal_dash_power_;
    // Optimal dash power
    // 中文：最优冲刺力度
    rcsc::AngleDeg face_angle_;
    // Target facing angle
    // 中文：面向角度
    bool should_intercept_;
    // Direct interception?
    // 中文：是否直接截球
    rcsc::Vector2D first_touch_dir_;
    // First-touch direction after receiving
    // 中文：接球后第一触方向
    double urgency_;
    // 0.0 ~ 1.0 urgency
    // 中文：0.0 ~ 1.0 急迫度
    bool use_shield_position_;
    // Use blocking strategy?
    // 中文：是否使用卡位策略
    rcsc::Vector2D shield_offset_;
    // Blocking offset
    // 中文：卡位偏移

    ReceivePlan()
        : optimal_dash_power_( 60.0 )
        , should_intercept_( false )
        , urgency_( 0.0 )
        , use_shield_position_( false )
    { }
};

/*!
  \class ReceiverIntelligence
  \brief 接球者智能引擎
  核心功能：
  1. 卡位防截 — 计算站在球和对手之间的最优位置
  2. 体力策略 — 根据距离、紧迫度和体力状态动态计算最优冲刺力度
  3. 行动链预规划 — 预判接球后第一触方向和潜在动作
*/
class ReceiverIntelligence {
public:

    /*!
      \brief 从 WorldModel 构建接球上下文
      \param wm 世界模型
      \param heard_pos 听到的传球目标点
      \param ball_vel 预判的球速（来自传球消息或自行估算）
      \return 接球上下文
    */
    static
    ReceiveContext buildContext( const rcsc::WorldModel & wm,
                                 const rcsc::Vector2D & heard_pos,
                                 const rcsc::Vector2D & ball_vel );

    /*!
      \brief 核心规划方法 — 计算最优接球策略
      \param ctx 接球上下文
      \return 完整的接球计划
    */
    static
    ReceivePlan plan( const ReceiveContext & ctx );

private:

    /*!
      \brief 计算卡位位置 — 站在球到达点和最近对手之间
      \param ctx 接球上下文
      \return 卡位偏移后的最优位置
    */
    static
    rcsc::Vector2D computeShieldPosition( const ReceiveContext & ctx );

    /*!
      \brief 计算最优冲刺力度
      考虑因素：距离、球到达时间、附近对手压力、自身体力
      \param ctx 接球上下文
      \return 最优 dash power (0 ~ max_dash_power_)
    */
    static
    double computeOptimalDashPower( const ReceiveContext & ctx );

    /*!
      \brief 计算面向角度 — 面向场地进攻方向或背对防守压力
      \param ctx 接球上下文
      \param target_point 实际目标点
      \return 建议的面向角度
    */
    static
    rcsc::AngleDeg computeFaceAngle( const ReceiveContext & ctx,
                                      const rcsc::Vector2D & target_point );

    /*!
      \brief 预判接球后第一触方向 — 转向远离防守压力
      \param ctx 接球上下文
      \return 第一触方向向量
    */
    static
    rcsc::Vector2D computeFirstTouchDirection( const ReceiveContext & ctx );

    /*!
      \brief 计算球到达目标点的预计周期数
      \param ball_pos 球当前位置
      \param ball_vel 球当前速度
      \param target 目标点
      \return 预计到达周期
    */
    static
    double estimateBallETA( const rcsc::Vector2D & ball_pos,
                            const rcsc::Vector2D & ball_vel,
                            const rcsc::Vector2D & target );

    /*!
      \brief 评估急迫度
      \param ctx 接球上下文
      \return 0.0 ~ 1.0
    */
    static
    double computeUrgency( const ReceiveContext & ctx );
};

#endif // RECEIVER_INTELLIGENCE_H
