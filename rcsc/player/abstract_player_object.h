// -*-c++-*-

/*!
  \file abstract_player_object.h
  \brief 抽象球员对象类 头文件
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

/* ====================================================================
 * 文件：abstract_player_object.h
 * 【作用】定义抽象的“球员对象”类 AbstractPlayerObject，表示场上一名球员
 *        （己方 / 对方 / 未知）的观测状态。它是 WorldModel 中
 *        SelfObject（自身）与 PlayerObject（其他球员）的抽象基类。
 * 【位置】rcsc/player 框架核心，WorldModel 球员信息的统一基类，配合
 *        world_model.h、player_evaluator.h 为决策提供统一接口。
 * 【关键】AbstractPlayerObject（各类观测成员 M_pos/M_vel/M_body 等）；
 *        AbstractPlayerCont（const AbstractPlayerObject* 的 vector 别名）；
 *        kickRate() 估算踢球速率；inertiaPoint()/inertiaFinalPoint()
 *        按球员类型推算惯性到达点；get_minimum/maximum_evaluation()
 *        用评估器在容器中求极值。
 * 【设计点】所有观测量都配 *_count 计数器表示距上次观测的周期数
 *        （越小越新，1000 表示未知）；分别维护 seen_*（视觉最近值）
 *        与 heard_*（听觉最近值），pos_* 为综合后的全局估计值；
 *        isSelf()/isGhost()/isTackling() 等为虚函数，由派生类实现。
 * ==================================================================== */

/////////////////////////////////////////////////////////////////////

#ifndef RCSC_PLAYER_ABSTRACT_PLAYER_OBJECT_H
#define RCSC_PLAYER_ABSTRACT_PLAYER_OBJECT_H

#include <rcsc/player/localization.h>
#include <rcsc/common/player_type.h>
#include <rcsc/geom/vector_2d.h>
#include <rcsc/geom/angle_deg.h>
#include <rcsc/types.h>

#include <vector>

namespace rcsc {

class AbstractPlayerObject;
class PlayerEvaluator;

typedef std::vector< const AbstractPlayerObject * > AbstractPlayerCont;

/*!
  \class AbstractPlayerObject
  \brief 抽象球员对象类
*/
class AbstractPlayerObject {
protected:

    SideID M_side; //!< 队伍（左/右/中立）
    // 中文：< 队伍（左/右/中立）
    int  M_unum; //!< 球衣号码
    // 中文：< 球衣号码
    int M_unum_count; //!< 号码识别准确度计数
    // 中文：< 号码识别准确度计数
    bool M_goalie; //!< 是否为守门员
    // 中文：< 是否为守门员

    int M_type; //!< 异质球员类型编号
    // 中文：< 异质球员类型编号
    const PlayerType * M_player_type; //!< 球员类型指针
    // 中文：< 球员类型指针
    Card M_card; //!< 红黄牌信息
    // 中文：< 红黄牌信息

    Vector2D M_pos; //!< 全局坐标
    // 中文：< 全局坐标
    int M_pos_count; //!< 主准确度计数器
    // 中文：< 主准确度计数器

    Vector2D M_seen_pos; //!< 最近一次视觉观测到的全局坐标
    // 中文：< 最近一次视觉观测到的全局坐标
    int M_seen_pos_count; //!< 距上次观测的周期计数
    // 中文：< 距上次观测的周期计数

    Vector2D M_heard_pos; //!< 最近一次听觉得到的全局坐标
    // 中文：< 最近一次听觉得到的全局坐标
    int M_heard_pos_count; //!< 距上次观测的周期计数
    // 中文：< 距上次观测的周期计数

    Vector2D M_vel; //!< 速度
    // 中文：< 速度
    int M_vel_count; //!< 准确度计数
    // 中文：< 准确度计数

    Vector2D M_seen_vel; //!< 最近一次视觉观测到的速度
    // 中文：< 最近一次视觉观测到的速度
    int M_seen_vel_count; //!< 距上次观测的周期计数
    // 中文：< 距上次观测的周期计数

    AngleDeg M_body; //!< 全局身体朝向角
    // 中文：< 全局身体朝向角
    int M_body_count; //!< 身体朝向准确度
    // 中文：< 身体朝向准确度
    AngleDeg M_face; //!< 全局脖子（视线）朝向角
    // 中文：< 全局脖子（视线）朝向角
    int M_face_count; //!< 脖子朝向准确度
    // 中文：< 脖子朝向准确度

    bool M_kicked; //!< 是否执行了踢球
    // 中文：< 是否执行了踢球

    double M_dist_from_ball; //!< 到球的距离
    // 中文：< 到球的距离
    AngleDeg M_angle_from_ball; //!< 到球的角度
    // 中文：< 到球的角度
    double M_dist_from_self; //!< 到自身的距离
    // 中文：< 到自身的距离
    AngleDeg M_angle_from_self; //!< 到自身的角度
    // 中文：< 到自身的角度

public:

    /*!
      \brief 初始化成员变量。
    */
    AbstractPlayerObject();

    /*!
      \brief 使用观测信息初始化成员变量
      \param side 已分析的队伍信息
      \param p 已分析的视觉球员信息
    */
    AbstractPlayerObject( const SideID side,
                          const Localization::PlayerT & p );

    /*!
      \brief 析构函数，无操作
    */
    virtual
    ~AbstractPlayerObject()
      { }


    // ------------------------------------------
    /*!
      \brief 判断该球员是否为自身
      \return 如果是自身则返回 true
     */
    virtual
    bool isSelf() const
      {
          return false;
      }

    /*!
      \brief 判断该球员是否为幽灵对象
      \return 如果可能是幽灵对象则返回 true
     */
    virtual
    bool isGhost() const
      {
          return false;
      }

    /*!
      \brief 获取作为幽灵识别的计数
      \return 返回幽灵识别计数
     */
    virtual
    int ghostCount() const
      {
          return 0;
      }

    /*!
      \brief 判断该球员是否正在铲球
      \return 返回判断结果
     */
    virtual
    bool isTackling() const = 0;

    /*!
      \brief 更新球员类型编号
      \param type 新的球员类型编号
     */
    virtual
    void setPlayerType( const int type );

    /*!
      \brief 更新红黄牌状态
      \param card 新的牌类型
     */
    void setCard( const Card card )
      {
          M_card = card;
      }

    // ------------------------------------------

    /*!
      \brief 获取队伍编号
      \return 返回队伍编号（左/右/中立）
    */
    SideID side() const
      {
          return M_side;
      }

    /*!
      \brief 获取球员球衣号码
      \return 返回球衣号码；若是未知球员则返回 -1
    */
    int unum() const
      {
          return M_unum;
      }

    /*!
      \brief 获取球衣号码的准确度计数
      \return 返回距上次观测的计数
     */
    int unumCount() const
      {
          return M_unum_count;
      }

    /*!
      \brief 获取是否为守门员标志
      \return 如果是守门员则返回 true
    */
    bool goalie() const
      {
          return M_goalie;
      }

    /*!
      \brief 获取球员类型编号
      \return 返回球员类型编号
     */
    int type() const
      {
          return M_type;
      }

    /*!
      \brief 以指针形式获取球员类型
      \return 返回球员类型指针变量
     */
    const
    PlayerType * playerTypePtr() const
      {
          return M_player_type;
      }

    /*!
      \brief 获取牌类型
      \return 返回牌类型{NO_CARD,YELLOW,RED}
     */
    Card card() const
      {
          return M_card;
      }

    /*!
      \brief 获取全局位置
      \return 返回点对象的常量引用
    */
    const
    Vector2D & pos() const
      {
          return M_pos;
      }

    /*!
      \brief 获取全局位置准确度
      \return 返回距上次观测的计数
    */
    int posCount() const
      {
          return M_pos_count;
      }

    /*!
      \brief 获取最近一次视觉观测到的位置
      \return 返回点对象的常量引用
     */
    const
    Vector2D & seenPos() const
      {
          return M_seen_pos;
      }

    /*!
      \brief get the number of cycles since last observation
      \return count since last seen
    */
    int seenPosCount() const
      {
          return M_seen_pos_count;
      }

    /*!
      \brief 获取最近一次听觉得到的位置
      \return 返回点对象的常量引用
     */
    const
    Vector2D & heardPos() const
      {
          return M_heard_pos;
      }

    /*!
      \brief 获取距上次观测的周期数
      \return 返回距上次观测的计数
    */
    int heardPosCount() const
      {
          return M_heard_pos_count;
      }

    /*!
      \brief 获取速度
      \return 返回向量对象的常量引用
    */
    const
    Vector2D & vel() const
      {
          return M_vel;
      }

    /*!
      \brief 获取速度准确度
      \return 返回距上次观测的计数
    */
    int velCount() const
      {
          return M_vel_count;
      }

    /*!
      \brief 获取最近一次视觉观测到的速度
      \return 返回向量对象的常量引用
     */
    const
    Vector2D & seenVel() const
      {
          return M_seen_vel;
      }

    /*!
      \brief 获取距上次观测的周期数
      \return 返回距上次观测的计数
    */
    int seenVelCount() const
      {
          return M_seen_vel_count;
      }

    /*!
      \brief 获取全局身体朝向角
      \return 返回角度对象的常量引用
    */
    const
    AngleDeg & body() const
      {
          return M_body; // 全局身体朝向角
          // 中文：全局身体朝向角
      }

    /*!
      \brief 获取全局身体朝向准确度
      \return 返回距上次观测的计数
    */
    int bodyCount() const
      {
          return M_body_count;
      }

    /*!
      \brief 获取全局脖子（视线）朝向角
      \return 返回角度对象的常量引用
    */
    const
    AngleDeg & face() const
      {
          return M_face; // 全局脖子（视线）朝向角
          // 中文：全局脖子（视线）朝向角
      }

    /*!
      \brief 获取全局脖子朝向准确度
      \return 返回距上次观测的计数
    */
    int faceCount() const
      {
          return M_face_count;
      }

    /*!
      \brief 获取踢球状态信息
      \return 若球员执行了踢球则返回 true
     */
    bool kicked() const
      {
          return M_kicked;
      }

    /*!
      \brief 获取到球的距离
      \return 返回到球的距离值
    */
    const
    double & distFromBall() const
      {
          return M_dist_from_ball;
      }

    /*!
      \brief 获取到球的角度
      \return 返回到球的绝对角度值
    */
    const
    AngleDeg & angleFromBall() const
      {
          return M_angle_from_ball;
      }

    /*!
      \brief 获取到自身的距离
      \return 返回到自身的距离值
    */
    const
    double & distFromSelf() const
      {
          return M_dist_from_self;
      }

    /*!
      \brief 获取相对自身位置的全局角度
      \return 返回相对自身位置的角度值
    */
    const
    AngleDeg & angleFromSelf() const
      {
          return M_angle_from_self;
      }

    /*!
      \brief 获取当前估算的踢球速率
      \return 返回计算所得的踢球速率值
    */
    virtual
    double kickRate() const;

    /*!
      \brief 估算到达点
      \param n_step 该方法估算经过 n_step 步后的位置
      \return 返回估算得到的点向量
    */
    Vector2D inertiaPoint( const int n_step ) const
      {
          return ( playerTypePtr()
                   ? playerTypePtr()->inertiaPoint( pos(), vel(), n_step )
                   : Vector2D::INVALIDATED );
      }

    /*!
      \brief 估算最终到达点
      \return 返回估算得到的点向量
    */
    Vector2D inertiaFinalPoint() const
      {
          return ( playerTypePtr()
                   ? playerTypePtr()->inertiaFinalPoint( pos(), vel() )
                   : Vector2D::INVALIDATED );
      }

    // ------------------------------------------
    /*!
      \brief 模板方法：判断球员是否位于区域内
      \param region 模板区域，REGION 必须提供 contains() 方法
      \return 若区域包含球员位置则返回 true
    */
    template < typename REGION >
    bool isWithin( const REGION & region ) const
      {
          return region.contains( this->pos() );
      }

    /*!
      \brief 用评估器在输入容器中求最小评价值
      \param cont AbstractPlayerObject 容器
      \param evaluator 评估器对象（必须动态分配）
     */
    static double get_minimum_evaluation( const AbstractPlayerCont & cont,
                                          const PlayerEvaluator * evaluator );

    /*!
      \brief 用评估器在输入容器中求最大评价值
      \param cont AbstractPlayerObject 容器
      \param evaluator 评估器对象（必须动态分配）
     */
    static double get_maximum_evaluation( const AbstractPlayerCont & cont,
                                          const PlayerEvaluator * evaluator );

};

}

#endif
