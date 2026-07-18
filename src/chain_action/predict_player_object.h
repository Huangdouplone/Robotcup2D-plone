// -*-c++-*-

/*!
  \file predict_player_object.h
  \brief predict player object class Header File
*/

/*
 *Copyright:

 Copyright (C) Hidehisa AKIYAMA, Hiroki SHIMORA

 This code is free software; you can redistribute it and/or
 modify it under the terms of the GNU Lesser General Public
 License as published by the Free Software Foundation; either
 version 2.1 of the License, or (at your option) any later version.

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
 *本文件作用：定义用于"动作链推演"的预测用球员对象 PredictPlayerObject，继承自
 *           rcsc::AbstractPlayerObject，保存推演后的球员状态（含有效性 / 是否自身 /
 *           是否幽灵等标记）。
 *所属子系统：chain_action 动作链决策系统。
 *关键类：PredictPlayerObject——持有 M_valid（有效）、M_is_self（是否自身）、
 *           M_is_ghost（是否幽灵对象）、M_ghost_count（被识别为幽灵的计数）；提供
 *           copyPlayerInfo 从抽象球员复制信息、多个构造重载，并重写 isValid/isSelf/
 *           isGhost/ghostCount/isTackling，以及 setPos/setDistFromBall；PredictPlayerPtrCont
 *           为其智能指针容器别名。
 *关键设计点：
 *  - 由本地 WorldModel 感知到的 AbstractPlayerObject 拷贝构建（去中心化），推演时通过
 *    setPos/setDistFromBall 修改预测位置，不依赖 Ball::i() 等全局单例。
 *  - 区分"自身/幽灵/有效"等状态，便于在动作链搜索中正确判断球员身份与可见性。
 */

/////////////////////////////////////////////////////////////////////

#ifndef RCSC_PLAYER_PREDICT_PLAYER_OBJECT_H
#define RCSC_PLAYER_PREDICT_PLAYER_OBJECT_H

#include <rcsc/player/abstract_player_object.h>

#include <rcsc/common/player_type.h>
#include <rcsc/geom/vector_2d.h>
#include <rcsc/geom/angle_deg.h>
#include <rcsc/types.h>

#include <boost/shared_ptr.hpp>

#include <vector>

/*!
  \class PredictPlayerObject
  \brief 预测用球员对象类（继承自 rcsc::AbstractPlayerObject）
*/
class PredictPlayerObject
    : public rcsc::AbstractPlayerObject {
public:

    typedef boost::shared_ptr< PredictPlayerObject > Ptr;
    // ! pointer type alias
    // 中文：指针类型别名
    typedef boost::shared_ptr< const PredictPlayerObject > ConstPtr;
    // ! pointer type alias
    // 中文：指针类型别名

protected:

    bool M_valid;
    //!< !< whether this player info is valid
    //!< 中文：该球员信息是否有效
    bool M_is_self;
    //!< !< whether this is the 'self' player executing the action
    //!< 中文：是否为执行动作的"自身"球员
    bool M_is_ghost;
    //!< !< whether this is a ghost object (possibly a misjudged opponent)
    //!< 中文：是否为幽灵（ghost）对象（可能是误判的对手）
    int M_ghost_count;
    //!< !< count of objects recognized as ghosts
    //!< 中文：被识别为幽灵对象的计数

    /*!
      \brief 用抽象球员对象初始化成员变量
      \param pl 基础的球员信息（来自本地 WorldModel 感知）
    */
    void copyPlayerInfo( const rcsc::AbstractPlayerObject & pl )
      {
          M_valid = true;
          M_is_self = pl.isSelf();
          M_is_ghost = pl.isGhost();
          M_ghost_count = pl.ghostCount();

          M_side = pl.side();
          M_unum = pl.unum();
          M_unum_count = pl.unumCount();
          M_goalie = pl.goalie();

          M_type = pl.type();
          M_player_type = pl.playerTypePtr();

          M_pos = pl.pos();
          M_pos_count = pl.posCount();

          M_seen_pos = pl.seenPos();
          M_seen_pos_count = pl.seenPosCount();

          M_heard_pos = pl.heardPos();
          M_heard_pos_count = pl.heardPosCount();

          M_vel = pl.vel();
          M_vel_count = pl.velCount();

          M_seen_vel = pl.seenVel();
          M_seen_vel_count = pl.seenVelCount();

          M_body = pl.body();
          M_body_count = pl.bodyCount();

          M_face = pl.face();
          M_face_count = pl.faceCount();

          M_dist_from_ball = pl.distFromBall();
      }

public:

    /*!
      \brief 初始化成员变量（置为默认无效状态）
    */
    PredictPlayerObject()
        : AbstractPlayerObject()
        , M_valid( false ),
          M_is_self( false ),
          M_is_ghost( false ),
          M_ghost_count( 0 )
      { }

    /*!
      \brief 用抽象球员对象初始化成员变量
      \param player 基础的球员信息（来自本地 WorldModel 感知）
    */
    PredictPlayerObject( const rcsc::AbstractPlayerObject & player )
      {
          copyPlayerInfo( player );
      }

    /*!
      \brief 用抽象球员对象初始化成员变量（并用给定位置覆盖）
      \param player 基础的球员信息（来自本地 WorldModel 感知）
      \param override_pos 用于覆盖的位置
    */
    PredictPlayerObject( const rcsc::AbstractPlayerObject & player,
                         const rcsc::Vector2D & override_pos )
      {
          copyPlayerInfo( player );

          M_pos = override_pos;
      }

    /*!
      \brief 用给定的基本参数初始化成员变量
    */
    PredictPlayerObject( const rcsc::SideID side,
                         const int unum,
                         const bool is_self,
                         const rcsc::Vector2D & pos,
                         const rcsc::AngleDeg body_dir )
        : AbstractPlayerObject()
        , M_valid( true ),
          M_is_self( is_self ),
          M_is_ghost( false ),
          M_ghost_count( 0 )
      {
          M_valid = true;
          M_is_self = is_self;
          M_is_ghost = false;
          M_ghost_count = 0;

          M_side = side;
          M_unum = unum;
          M_unum_count = 0;
          M_goalie = false;

          M_type = rcsc::Hetero_Unknown;
          M_player_type = rcsc::PlayerTypeSet::i().get( M_type );

          M_pos = pos;
          M_pos_count = 0;

          M_seen_pos = pos;
          M_seen_pos_count = 0;

          M_heard_pos = pos;
          M_heard_pos_count = 0;

          M_vel.assign( 0.0, 0.0 );
          M_vel_count = 0;

          M_seen_vel = M_vel;
          M_seen_vel_count = 0;

          M_body = body_dir;
          M_body_count = 0;

          M_face = 0.0;
          M_face_count = 0;

          M_dist_from_ball = 0.0;
      }


    /*!
      \brief 析构函数，无额外操作
    */
    virtual
    ~PredictPlayerObject()
      { }


    // ------------------------------------------
    /*!
      \brief 判断该球员信息是否有效
      \return 若有效则返回 true
     */
    bool isValid() const
      {
          return M_valid;
      }

    // ------------------------------------------
    /*!
      \brief 判断该球员是否为"自身"
      \return 若为自身则返回 true
     */
    virtual
    bool isSelf() const
      {
          return M_is_self;
      }

    /*!
      \brief 判断该球员是否为幽灵对象
      \return 若可能是幽灵对象则返回 true
     */
    virtual
    bool isGhost() const
      {
          return M_is_ghost;
      }

    /*!
      \brief 获取被识别为幽灵的计数
      \return 幽灵识别计数
     */
    virtual
    int ghostCount() const
      {
          return M_ghost_count;
      }

    /*!
      \brief 判断球员是否正在抢断（tackle）
      \return 判断结果（预测对象始终返回 false）
     */
    virtual
    bool isTackling() const
      {
          return false;
      }

    // ------------------------------------------
    /*!
      \brief 设置球员位置
      \param p 新位置
     */
    virtual
    void setPos( const rcsc::Vector2D & p )
      {
          M_pos = p;
      }

    // ------------------------------------------
    /*!
      \brief 设置到球的距离
      \param dist 到球的距离
     */
    virtual
    void setDistFromBall( const double dist )
      {
          M_dist_from_ball = dist;
      }
};

// ! container type alias (vector of PredictPlayerObject smart pointers)
// 中文：! 容器类型别名（PredictPlayerObject 智能指针的向量）
typedef std::vector< PredictPlayerObject::Ptr > PredictPlayerPtrCont;

#endif
