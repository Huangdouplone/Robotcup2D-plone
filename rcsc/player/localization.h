// -*-c++-*-

/*!
  \file localization.h
  \brief 自定位模块 头文件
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
 * 文件：localization.h
 * 作用：声明自定位（Localization）抽象基类，定义把视觉/身体感知转换为
 *       自机与场上对象（球、球员）绝对/相对坐标与朝向的接口。
 * 位置：rcsc/player 框架库头文件，具体定位实现（如 DefaultLocalization）
 *       继承此类，被 WorldModel 持有并调用。
 * 关键类/结构：
 *   - Localization::PlayerT：单名球员的定位结果（球衣号、门将、全局/相对
 *     坐标、速度、身体/面向角、指向、踢球/抢断标志）。
 *   - Localization：纯虚接口，含 updateBySenseBody / estimateSelfFace /
 *     localizeSelf / localizeBallRelative / localizePlayer。
 * 关键设计点：
 *   - 所有定位方法为纯虚函数，由子类实现具体算法（三角测量等）。
 *   - 同时输出定位值与误差估计，供上层判断信息可信度。
 *   - 禁止拷贝（拷贝构造/赋值私有），构造为保护态。
 */

/////////////////////////////////////////////////////////////////////

#ifndef RCSC_PLAYER_LOCALIZER_H
#define RCSC_PLAYER_LOCALIZER_H

#include <rcsc/player/visual_sensor.h>
#include <rcsc/geom/vector_2d.h>
#include <rcsc/game_time.h>
#include <rcsc/types.h>

namespace rcsc {

class BodySensor;

/*!
  \class Localization
  \brief 自定位模块
*/
class Localization {
public:

    /*!
      \brief 已定位的球员信息
    */
    struct PlayerT {
        int unum_; //!< 球衣号
        // 中文：< 球衣号
        bool goalie_; //!< 若为门将则为 true
        // 中文：< 若为门将则为 true
        Vector2D pos_; //!< 全局坐标
        // 中文：< 全局坐标
        Vector2D rpos_; //!< 相对坐标
        // 中文：< 相对坐标
        Vector2D vel_; //!< 全局速度
        // 中文：< 全局速度
        double body_; //!< 身体角度
        // 中文：< 身体角度
        double face_;
        //!< Target facing angle
        // 中文：< 面向角度
        bool has_face_; //!< 若观测到面向角则为 true
        // 中文：< 若观测到面向角则为 true
        double arm_; //!< 全局指向角度
        // 中文：< 全局指向角度
        bool pointto_; //!< 若观测到指向则为 true
        // 中文：< 若观测到指向则为 true
        bool kicked_; //!< 若该球员执行过踢球则为 true
        // 中文：< 若该球员执行过踢球则为 true
        bool tackle_; //!< 若观测到抢断则为 true
        // 中文：< 若观测到抢断则为 true

        /*!
          \brief 用错误值初始化成员变量
        */
        PlayerT()
            : unum_( Unum_Unknown )
            , goalie_( false )
            , pos_( Vector2D::INVALIDATED )
            , rpos_( Vector2D::INVALIDATED )
            , vel_( Vector2D::INVALIDATED )
            , body_( 0.0 )
            , face_( 0.0 )
            , has_face_( false )
            , arm_( 0.0 )
            , pointto_( false )
            , kicked_( false )
            , tackle_( false )
          { }

        /*!
          \brief 重置所有数据
        */
        void reset()
          {
              pos_.invalidate();
              rpos_.invalidate();
              unum_ = Unum_Unknown;
              has_face_ = pointto_ = kicked_ = tackle_ = false;
          }

        /*!
          \brief 检查是否已估算速度
          \return 若该球员拥有速度信息则为 true
        */
        bool hasVel() const
          {
              return vel_.isValid();
          }

        /*!
          \brief 检查是否已估算角度
          \return 若该球员拥有角度信息则为 true
        */
        bool hasAngle() const
          {
              return has_face_;
          }

        /*!
          \brief 检查该球员是否正在指向某处
          \return 若该球员正在指向某处则为 true
        */
        bool isPointing() const
          {
              return pointto_;
          }

        /*!
          \brief 检查该球员是否执行过踢球。
          \return 若该球员执行过踢球则为 true。
         */
        bool kicked() const
          {
              return kicked_;
          }

        /*!
          \brief 检查该球员是否正在抢断
          \return 若该球员被抢断效果定身则为 true
        */
        bool isTackling() const
          {
              return tackle_;
          }
    };

private:

    // 不使用
    // 中文：不使用
    Localization( const Localization & );
    Localization & operator=( const Localization & );

protected:

    /*!
      \brief 默认构造函数（保护）
    */
    Localization()
      { }

public:

    /*!
      \brief 析构函数
    */
    virtual
    ~Localization()
      { }

    /*!
      \brief 用收到的 sense_body 信息更新内部状态
      \param body sense_body 对象
      \return 结果
     */
    virtual
    bool updateBySenseBody( const BodySensor & body ) = 0;

    /*!
      \brief 估算自身面向方向。
      \param see 解析后的 see 信息
      \param self_face 结果变量的指针
      \param self_face_err 结果变量的指针
      \return 结果
     */
    virtual
    bool estimateSelfFace( const VisualSensor & see,
                           double * self_face,
                           double * self_face_err ) = 0;

    /*!
      \brief 对自身位置进行定位。
      \param see 解析后的 see 信息
      \param self_face 定位得到的面向角
      \param self_face_err 定位得到的面向角误差
      \param self_pos 用于存放定位后自身位置的变量指针
      \param self_pos_err 用于存放定位后自身位置误差的变量指针
      \return 失败则返回 false
    */
    virtual
    bool localizeSelf( const VisualSensor & see,
                       const double & self_face,
                       const double & self_face_err,
                       Vector2D * self_pos,
                       Vector2D * self_pos_err ) = 0;

    /*!
      \brief 定位球的相对信息
      \param see 解析后的 see 信息
      \param self_face 定位得到的自身面向角
      \param self_face_err 定位得到的自身面向角误差
      \param rpos 用于存放定位后相对位置的变量指针
      \param rpos_err 用于存放定位后相对位置误差的变量指针
      \param rvel 用于存放定位后相对速度的变量指针
      \param rvel_err 用于存放定位后相对速度误差的变量指针
      \return 失败则返回 false
    */
    virtual
    bool localizeBallRelative( const VisualSensor & see,
                               const double & self_face,
                               const double & self_face_err,
                               Vector2D * rpos,
                               Vector2D * rpos_err,
                               Vector2D * rvel,
                               Vector2D * rvel_err ) = 0;

    /*!
      \brief 定位其他球员
      \param from 观测到的球员信息
      \param self_face 定位得到的自身面向角
      \param self_face_err 定位得到的自身面向角误差
      \param self_pos 定位得到的自身位置
      \param self_vel 定位得到的自身速度
      \param to 用于存放定位结果的变量指针
      \return 失败则返回 false
    */
    virtual
    bool localizePlayer( const VisualSensor::PlayerT & from,
                         const double & self_face,
                         const double & self_face_err,
                         const Vector2D & self_pos,
                         const Vector2D & self_vel,
                         PlayerT * to ) = 0;
};

}

#endif
