// -*-c++-*-

/*!
  \file cooperative_action.cpp
  \brief cooperative action type Source File.
*/
// 中文：文件 cooperative_action.cpp；协作(cooperative)动作类型的源文件。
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
 * 文件：cooperative_action.cpp
 * 所属子系统：chain_action（动作链决策系统）中的协作动作基类
 * 作用：实现 CooperativeAction 基类。它是所有"协作动作"（传球、带球、射门、
 *       护球、解围等）的公共父类，用一个统一的字段集合描述一个合作行为的
 *       执行者、目标点、首球速、各子动作计数以及是否为最终动作等。
 * 关键类：CooperativeAction
 * 关键设计点：
 *   - 成员变量以 M_ 前缀命名，存放动作类别、执行者号码、目标球员号码、
 *     目标点、首球速、首转向力矩、首冲刺力量/角度、总耗时、kick/turn/dash
 *     计数、是否最终动作、描述字符串等。
 *   - 提供一组 set* 访问器设置这些字段（如 setTargetPlayerUnum、setFinalAction）。
 *   - 子类（Pass/Dribble/Shoot 等）在构造函数中调用这些 set* 完成初始化。
 */
// English: File: cooperative_action.cpp. Subsystem: the cooperative action base class within chain_action (action-chain decision system). Implements the CooperativeAction base class, the common parent of all "cooperative actions" (pass, dribble, shoot, hold, clear, etc.), describing an action's executor, target point, first ball speed, sub-action counts, and whether it is final, using a unified set of fields. Key class: CooperativeAction. Design notes: - member variables use the M_ prefix and store action category, executor number, target player number, target point, first ball speed, first turn moment, first dash power/angle, total duration, kick/turn/dash counts, final flag, and description string. - provides a set* accessor group to set these fields (e.g. setTargetPlayerUnum, setFinalAction). - subclasses (Pass/Dribble/Shoot, etc.) call these set* in their constructors to finish initialization.
#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "cooperative_action.h"

using namespace rcsc;

/*-------------------------------------------------------------------*/
/*!
 * 构造函数：初始化一个协作动作的基类部分。
 * 参数：
 *   category      - 动作类别（如 Pass/Dribble/Shoot...）
 *   player_unum   - 执行该动作的球员号码
 *   target_point  - 动作目标点
 *   duration_step - 动作预计持续步数
 *   description   - 动作描述字符串
 * 说明：其余字段（首球速、各计数、是否最终动作等）在此置为默认值，
 *       由子类或 set* 方法进一步设置。
 */
// English: Constructor: initializes the base-class part of a cooperative action. Parameters: category - action category (e.g. Pass/Dribble/Shoot...); player_unum - the executing player's number; target_point - the action target point; duration_step - estimated number of steps the action lasts; description - action description string. Note: other fields (first ball speed, counts, final flag, etc.) are set to defaults here and further configured by subclasses or set* methods.
CooperativeAction::CooperativeAction( const ActionCategory & category,
                                      const int player_unum,
                                      const Vector2D & target_point,
                                      const int duration_step,
                                      const char * description )
    : M_category( category ),
      M_index( -1 ),
      M_player_unum( player_unum ),
      M_target_player_unum( Unum_Unknown ),
      M_target_point( target_point ),
      M_first_ball_speed( 0.0 ),
      M_first_turn_moment( 0.0 ),
      M_first_dash_power( 0.0 ),
      M_first_dash_angle( 0.0 ),
      M_duration_step( duration_step ),
      M_kick_count( 0 ),
      M_turn_count( 0 ),
      M_dash_count( 0 ),
      M_final_action( false ),
      M_description( description )
{

}

/*-------------------------------------------------------------------*/
/*!
 * 设置动作类别（Pass/Dribble/Shoot 等）。
 */
// English: Set the action category (Pass/Dribble/Shoot, etc.).
void
CooperativeAction::setCategory( const ActionCategory & category )
{
    M_category = category;
}

/*-------------------------------------------------------------------*/
/*!
 * 设置执行该动作的球员号码。
 */
// English: Set the number of the player who executes this action.
void
CooperativeAction::setPlayerUnum( const int unum )
{
    M_player_unum = unum;
}

/*-------------------------------------------------------------------*/
/*!
 * 设置目标球员号码（接球队友；传球类动作使用）。
 */
// English: Set the target player number (the receiving teammate; used by pass actions).
void
CooperativeAction::setTargetPlayerUnum( const int unum )
{
    M_target_player_unum = unum;
}

/*-------------------------------------------------------------------*/
/*!
 * 设置动作目标点。
 */
// English: Set the action target point.
void
CooperativeAction::setTargetPoint( const Vector2D & point )
{
    M_target_point = point;
}

/*-------------------------------------------------------------------*/
/*!
 * 设置出球初速度（首球速）。
 */
// English: Set the first ball speed (initial ball speed at release).
void
CooperativeAction::setFirstBallSpeed( const double & speed )
{
    M_first_ball_speed = speed;
}

/*-------------------------------------------------------------------*/
/*!
 * 设置首次转身力矩。
 */
// English: Set the first turn moment.
void
CooperativeAction::setFirstTurnMoment( const double & moment )
{
    M_first_turn_moment = moment;
}

/*-------------------------------------------------------------------*/
/*!
 * 设置首次冲刺力量。
 */
// English: Set the first dash power.
void
CooperativeAction::setFirstDashPower( const double & power )
{
    M_first_dash_power = power;
}

/*-------------------------------------------------------------------*/
/*!
 * 设置首次冲刺方向。
 */
// English: Set the first dash direction.
void
CooperativeAction::setFirstDashAngle( const AngleDeg & angle )
{
    M_first_dash_angle = angle;
}

/*-------------------------------------------------------------------*/
/*!
 * 设置动作预计持续步数。
 */
// English: Set the estimated number of steps the action lasts.
void
CooperativeAction::setDurationStep( const int duration_step )
{
    M_duration_step = duration_step;
}

/*-------------------------------------------------------------------*/
/*!
 * 设置踢球次数。
 */
// English: Set the number of kicks.
void
CooperativeAction::setKickCount( const int count )
{
    M_kick_count = count;
}

/*-------------------------------------------------------------------*/
/*!
 * 设置冲刺次数。
 */
// English: Set the number of dashes.
void
CooperativeAction::setDashCount( const int count )
{
    M_dash_count = count;
}

/*-------------------------------------------------------------------*/
/*!
 * 设置转身次数。
 */
// English: Set the number of turns.
void
CooperativeAction::setTurnCount( const int count )
{
    M_turn_count = count;
}

/*-------------------------------------------------------------------*/
/*!
 * 设置是否为最终动作（true 表示动作后球权结束，如射门/解围）。
 */
// English: Set whether this is a final action (true means ball possession ends after the action, e.g. shoot/clear).
void
CooperativeAction::setFinalAction( const bool on )
{
    M_final_action = on;
}

/*-------------------------------------------------------------------*/
/*!
 * 设置动作描述字符串（调试/日志用）。
 */
// English: Set the action description string (for debugging/logging).
void
CooperativeAction::setDescription( const char * description )
{
    M_description = description;
}
