// -*-c++-*-

/*!
  \file body_sensor.cpp
  \brief sense_body 身体传感器 源文件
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
 * 文件：body_sensor.cpp
 * 【作用】BodySensor 的实现文件，具体解析服务器发来的 sense_body
 *        字符串（涵盖 v4~v14 各版本格式），提取体力、视野、速度、
 *        各类命令计数、手臂/指向/注意力/铲球/碰撞/犯规牌等信息。
 * 【位置】rcsc/player 框架的“身体传感器”实现。
 * 【关键】parse1()（逐字符快速解析，按版本分支跳过字段）；
 *        parse2()（sscanf 多版本回退解析）；parseCollision()
 *        （解析 {none|ball|player|post} 碰撞标记）；parseFoul()
 *        （解析 foul 的充电周期与黄/红牌）；print() 调试输出。
 * 【设计点】parse1 通过字符首字母判定枚举（h/l 视野质量、
 *        o/a/i 视野宽度等）；v12+ 才包含碰撞信息，v14+ 才包含
 *        犯规牌信息，解析时按版本号逐步 return。
 * ==================================================================== */

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "body_sensor.h"

#include <string>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace rcsc {

/*-------------------------------------------------------------------*/
/*!
  \brief 构造函数，初始化所有成员变量
*/
BodySensor::BodySensor()
    : M_time( 0, 0 )
    , M_stamina( 4000.0 )
    , M_effort( 1.0 )
    , M_stamina_capacity( -1.0 )
    , M_speed_mag( 0.0 )
    , M_speed_dir_relative( 0.0 )
    , M_neck_relative( 0.0 )
    , M_kick_count( 0 )
    , M_dash_count( 0 )
    , M_turn_count( 0 )
    , M_say_count( 0 )
    , M_turn_neck_count( 0 )
    , M_catch_count( 0 )
    , M_move_count( 0 )
    , M_change_view_count( 0 )
    , M_arm_movable( 0 )
    , M_arm_expires( 0 )
    , M_pointto_dist( 0.0 )
    , M_pointto_dir( 0.0 )
    , M_pointto_count( 0 )
    , M_attentionto_side( NEUTRAL )
    , M_attentionto_unum( 0 )
    , M_attentionto_count( 0 )
    , M_tackle_expires( 0 )
    , M_tackle_count( 0 )
    , M_none_collided( false )
    , M_ball_collided( false )
    , M_player_collided( false )
    , M_post_collided( false )
    , M_charged_expires( 0 )
    , M_card( NO_CARD )
{

}

/*-------------------------------------------------------------------*/
/*!
  \brief 逐字符快速解析 sense_body 消息（按版本分支跳过字段）
*/
void
BodySensor::parse1( const char * msg,
                    const double & version,
                    const GameTime & current )
{
    // 以下为各版本 sense_body 消息格式示例
    // 中文：以下为各版本 sense_body 消息格式示例
    // ver.4 及以下版本
    // 中文：ver.4 及以下版本
    // (sense_body 0 (view_mode high normal) (stamina 4000 1) (speed 0)
    //  (kick 0) (dash 0) (turn 0) (say 0))

    // 版本 5
    // 中文：版本 5
    // (sense_body 0 (view_mode high normal) (stamina 4000 1) (speed 0) (head_angle 0)
    //  (kick 0) (dash 0) (turn 0) (say 0) (turn_neck 0))

    // 版本 6
    // 中文：版本 6
    // (sense_body 0 (view_mode high normal) (stamina 4000 1) (speed 0 0) (head_angle 0)
    //  (kick 0) (dash 0) (turn 0) (say 0) (turn_neck 0))

    // 版本 7
    // 中文：版本 7
    // (sense_body 0 (view_mode high normal) (stamina 4000 1) (speed 0 0) (head_angle 0)
    //  (kick 0) (dash 0) (turn 0) (say 0) (turn_neck 0) (catch 0) (move 1) (change_view 0))

    // 版本 8
    // 中文：版本 8
    // (sense_body 66 (view_mode high normal) (stamina 3503.4 1) (speed 0.06 -79)
    //  (head_angle 89) (kick 4) (dash 20) (turn 24) (say 0) (turn_neck 28) (catch 0)
    //  (move 1) (change_view 16) (arm (movable 0) (expires 0) (target 0 0) (count 0))
    //  (focus (target none) (count 0)) (tackle (expires 0) (count 0)))

    // 版本 12
    // 中文：版本 12
    // (sense_body 66 (view_mode high normal) (stamina 3503.4 1) (speed 0.06 -79)
    //  (head_angle 89) (kick 4) (dash 20) (turn 24) (say 0) (turn_neck 28) (catch 0)
    //  (move 1) (change_view 16) (arm (movable 0) (expires 0) (target 0 0) (count 0))
    //  (focus (target none) (count 0)) (tackle (expires 0) (count 0))
    //  (collision {none|[(ball)][player][post]}))

    // 版本 13
    // 中文：版本 13
    // (sense_body 66 (view_mode high normal) (stamina 3503.4 1 124000) (speed 0.06 -79)
    //  (head_angle 89) (kick 4) (dash 20) (turn 24) (say 0) (turn_neck 28) (catch 0)
    //  (move 1) (change_view 16) (arm (movable 0) (expires 0) (target 0 0) (count 0))
    //  (focus (target none) (count 0)) (tackle (expires 0) (count 0))
    //  (collision {none|[(ball)][player][post]}))

    // 版本 14
    // 中文：版本 14
    // (sense_body 66 (view_mode high normal) (stamina 3503.4 1 124000) (speed 0.06 -79)
    //  (head_angle 89) (kick 4) (dash 20) (turn 24) (say 0) (turn_neck 28) (catch 0)
    //  (move 1) (change_view 16) (arm (movable 0) (expires 0) (target 0 0) (count 0))
    //  (focus (target none) (count 0)) (tackle (expires 0) (count 0))
    //  (collision {none|[(ball)][player][post]}))
    //  (foul (charged 0) (card {none|yellow|red}))

    //char ss[8];

    M_time = current;

    ++msg; // 跳过左括号
    // 中文：跳过左括号
    while ( *msg != '\0' && *msg != '(' ) ++msg; // 跳过 "sense_body <time> "
    // 中文：跳过 "sense_body <time> "

    while ( *msg != '\0' && *msg != ' ' ) ++msg; // 跳过 "(view_mode"
    // 中文：跳过 "(view_mode"
    ++msg; // 跳过空格
    // 中文：跳过空格
    // 解析视野质量
    // 中文：解析视野质量
    switch ( *msg ) {
    case 'h':  // high（高）
    // 中文：high（高）
        M_view_quality = ViewQuality::HIGH;
        break;
    case 'l':  // low（低）
    // 中文：low（低）
        M_view_quality = ViewQuality::LOW;
        break;
    default:
        std::cerr << "sense_body: Unknown View Quality" << std::endl;
        break;
    }

    while ( *msg != '\0' && *msg != ' ' ) ++msg; // 跳过视野质量字符串
    // 中文：跳过视野质量字符串
    ++msg; // 跳过空格
    // 中文：跳过空格

    // 解析视野宽度
    // 中文：解析视野宽度
    switch ( *( msg + 1 ) ) {
    case 'o':  // "normal"（普通）
    // 中文："normal"（普通）
        M_view_width = ViewWidth::NORMAL;
        break;
    case 'a':  // "narrow"（窄）
    // 中文："narrow"（窄）
        M_view_width = ViewWidth::NARROW;
        break;
    case 'i':  // "wide"（宽）
    // 中文："wide"（宽）
        M_view_width = ViewWidth::WIDE;
        break;
    default:
        std::cerr << "sense_body: Unknown View Width" << std::endl;
        break;
    }

    char *next;

    // 读取体力值
    // 中文：读取体力值
    while ( *msg != '\0' && *msg != '(' ) ++msg;
    while ( *msg != '\0' && *msg != ' ' ) ++msg; // 跳过 "(stamina"
    // 中文：跳过 "(stamina"
    M_stamina = std::strtod( msg, &next ); msg = next;
    M_effort = std::strtod( msg, &next ); msg = next;
    if ( version >= 13.0 )
    {
        if ( *msg != ')' )
        {
            M_stamina_capacity = std::strtod( msg, &next ); msg = next;
        }
    }

    // read speed values
    // 中文：读取速度值
    while ( *msg != '\0' && *msg != '(' ) ++msg;
    while ( *msg != '\0' && *msg != ' ' ) ++msg; // 跳过 "(speed"
    // 中文：跳过 "(speed"
    M_speed_mag = std::strtod( msg, &next );
    msg = next; // 该值按 0.01 量化
    // 中文：该值按 0.01 量化
    if ( version >= 6.0 )
    {
        // 感知到的 speed_dir 是相对球员身体朝向的速度方向
        // 中文：感知到的 speed_dir 是相对球员身体朝向的速度方向
        // 全局速度方向 = (感知速度方向 + 我的全局脖颈角度)
        // 中文：全局速度方向 = (感知速度方向 + 我的全局脖颈角度)
        M_speed_dir_relative = std::strtod( msg, &next );
        msg = next;
    }

    if ( version >= 5.0 )
    {
        while ( *msg != '(' ) ++msg;
        while ( *msg != ' ' ) ++msg; // 跳过 "(head_angle"
        // 中文：跳过 "(head_angle"
        M_neck_relative = std::strtod( msg, &next );
        msg = next;
    }

    while ( *msg != '\0' && *msg != '(' ) ++msg;
    while ( *msg != '\0' && *msg != ' ' ) ++msg; // 跳过 "(kick"
    // 中文：跳过 "(kick"
    M_kick_count = static_cast< int >( std::strtol( msg, &next, 10 ) );
    msg = next;

    while ( *msg != '\0' && *msg != '(' ) ++msg;
    while ( *msg != '\0' && *msg != ' ' ) ++msg; // 跳过 "(dash"
    // 中文：跳过 "(dash"
    M_dash_count = static_cast< int >( std::strtol( msg, &next, 10 ) );
    msg = next;

    while ( *msg != '\0' && *msg != '(' ) ++msg;
    while ( *msg != '\0' && *msg != ' ' ) ++msg; // 跳过 "(turn"
    // 中文：跳过 "(turn"
    M_turn_count = static_cast< int >( std::strtol( msg, &next, 10 ) );
    msg = next;

    while ( *msg != '\0' && *msg != '(' ) ++msg;
    while ( *msg != '\0' && *msg != ' ' ) ++msg; // 跳过 "(say"
    // 中文：跳过 "(say"
    M_say_count = static_cast< int >( std::strtol( msg, &next, 10 ) );
    msg = next;

    if ( version < 5.0 )
    {
        return;
    }

    while ( *msg != '\0' && *msg != '(' ) ++msg;
    while ( *msg != '\0' && *msg != ' ' ) ++msg; // 跳过 "(turn_neck"
    // 中文：跳过 "(turn_neck"
    M_turn_neck_count = static_cast< int >( std::strtol( msg, &next, 10 ) );
    msg = next;

    if ( version < 7.0 )
    {
        return;
    }

    while ( *msg != '\0' && *msg != '(' ) ++msg;
    while ( *msg != '\0' && *msg != ' ' ) ++msg; // 跳过 "(catch"
    // 中文：跳过 "(catch"
    M_catch_count = static_cast< int >( std::strtol( msg, &next, 10 ) );
    msg = next;

    while ( *msg != '\0' && *msg != '(' ) ++msg;
    while ( *msg != '\0' && *msg != ' ' ) ++msg; // 跳过 "(move"
    // 中文：跳过 "(move"
    M_move_count  = static_cast< int >( std::strtol( msg, &next, 10 ) );
    msg = next;

    while ( *msg != '(' ) ++msg;
    while ( *msg != ' ' ) ++msg; // 跳过 "(chage_view"
    // 中文：跳过 "(chage_view"
    M_change_view_count = static_cast< int >( std::strtol( msg, &next, 10 ) );
    msg = next;

    if ( version < 8.0 )
    {
        return;
    }

    // `(arm (movable <MOVABLE>) (expires <EXPIRES>)
    //   (target <DIST> <DIR>) (count <COUNT>))'
    while ( *msg != '\0' && *msg != '(' ) ++msg;
    while ( *msg != '\0' && *msg != ' ' ) ++msg; // 跳过 "(arm"
    // 中文：跳过 "(arm"
    while ( *msg != '\0' && *msg != '(' ) ++msg;
    while ( *msg != '\0' && *msg != ' ' ) ++msg; // 跳过 "(movable"
    // 中文：跳过 "(movable"
    M_arm_movable = static_cast< int >( std::strtol( msg, &next, 10 ) );
    msg = next;

    while ( *msg != '\0' && *msg != '(' ) ++msg;
    while ( *msg != '\0' && *msg != ' ' ) ++msg; // 跳过 "(expires"
    // 中文：跳过 "(expires"
    M_arm_expires = static_cast< int >( std::strtol( msg, &next, 10 ) );
    msg = next;

    while ( *msg != '\0' && *msg != '(' ) ++msg;
    while ( *msg != '\0' && *msg != ' ' ) ++msg; // 跳过 "(target"
    // 中文：跳过 "(target"
    ++msg;
    M_pointto_dist = std::strtod( msg, &next );
    msg = next;
    M_pointto_dir = std::strtod( msg, &next );
    msg = next;

    while ( *msg != '\0' && *msg != '(' ) ++msg;
    while ( *msg != '\0' && *msg != ' ' ) ++msg; // 跳过 "(count"
    // 中文：跳过 "(count"
    M_pointto_count = static_cast< int >( std::strtol( msg, &next, 10 ) );
    msg = next;

    // `(focus (target <SIDE> [<UNUM>]) (count <COUNT>)'
    // <SIDE> := "none" | "l" | "r"
    while ( *msg != '\0' && *msg != '(' ) ++msg;
    while ( *msg != '\0' && *msg != ' ' ) ++msg; // 跳过 "(focus"
    // 中文：跳过 "(focus"
    while ( *msg != '\0' && *msg != '(' ) ++msg;
    while ( *msg != '\0' && *msg != ' ' ) ++msg; // 跳过 "(target"
    // 中文：跳过 "(target"
    ++msg; // 跳过空格
    // 中文：跳过空格
    if ( *msg == 'n' ) // "none"（未注意任何球员）
    // 中文："none"（未注意任何球员）
    {
        M_attentionto_side = NEUTRAL;
        M_attentionto_unum = Unum_Unknown;
    }
    else if ( *msg == 'l' )
    {
        M_attentionto_side = LEFT;
        ++msg;
        M_attentionto_unum = static_cast< int >( std::strtol( msg, &next, 10 ) );
        msg = next;
    }
    else if ( *msg == 'r' )
    {
        M_attentionto_side = RIGHT;
        ++msg;
        M_attentionto_unum = static_cast< int >( std::strtol( msg, &next, 10 ) );
        msg = next;
    }
    else
    {
        std::cerr << "sense_body: focus ?? [" << msg << std::endl;
    }

    while ( *msg != '\0' && *msg != '(' ) ++msg;
    while ( *msg != '\0' && *msg != ' ' ) ++msg; // 跳过 "(count"
    // 中文：跳过 "(count"
    M_attentionto_count = static_cast< int >( std::strtol( msg, &next, 10 ) );
    msg = next;

    // `(tackle (expires <EXPIRES>) (count <COUNT>))'
    while ( *msg != '\0' && *msg != '(' ) ++msg;
    while ( *msg != '\0' && *msg != ' ' ) ++msg; // 跳过 "(tackle"
    // 中文：跳过 "(tackle"
    while ( *msg != '\0' && *msg != '(' ) ++msg;
    while ( *msg != '\0' && *msg != ' ' ) ++msg; // 跳过 "(expires"
    // 中文：跳过 "(expires"
    M_tackle_expires = static_cast< int >( std::strtol( msg, &next, 10 ) );
    msg = next;

    while ( *msg != '\0' && *msg != '(' ) ++msg;
    while ( *msg != '\0' && *msg != ' ' ) ++msg; // 跳过 "(count"
    // 中文：跳过 "(count"
    M_tackle_count = static_cast< int >( std::strtol( msg, &next, 10 ) );
    msg = next;

    if ( version < 12.0 )
    {
        return;
    }

    while ( *msg != '\0' && *msg != '(' ) ++msg;

    //
    // (collision {none|[(ball)][(player)][(post)]})
    //
    parseCollision( msg, &next );
    msg = next;

    if ( version < 14.0 )
    {
        return;
    }

    //
    // (foul (charged 0) (card {none|yellow|red}))
    //
    parseFoul( msg, &next );

}

/*-------------------------------------------------------------------*/
/*!

*/
void
BodySensor::parse2( const char * msg,
                    const double & version,
                    const GameTime & current )
{
    long sense_time;
    char vqual[8], vwidth[8];
    char attentionto_target[8];

    M_time = current;

    int n_read = 0;

    if ( version >= 8.0
         && std::sscanf( msg,
                         " (sense_body %ld (view_mode %7[^ ] %7[^)])"
                         " (stamina %lf %lf)"
                         " (speed %lf %lf) (head_angle %lf)"
                         " (kick %d) (dash %d) (turn %d) (say %d) (turn_neck %d)"
                         " (catch %d) (move %d) (change_view %d)"
                         " (arm (movable %d) (expires %d)"
                         " (target %lf %lf) (count %d))"
                         " (focus (target %[^)]) (count %d))"
                         " (tackle (expires %d) (count %d)) %n ",
                         &sense_time, vqual, vwidth,
                         &M_stamina, &M_effort,
                         &M_speed_mag, &M_speed_dir_relative,
                         &M_neck_relative,
                         &M_kick_count, &M_dash_count,
                         &M_turn_count, &M_say_count,
                         &M_turn_neck_count, &M_catch_count,
                         &M_move_count, &M_change_view_count,
                         &M_arm_movable , &M_arm_expires,
                         &M_pointto_dist, &M_pointto_dir,
                         &M_pointto_count,
                         attentionto_target , &M_attentionto_count,
                         &M_tackle_expires, &M_tackle_count,
                         &n_read ) == 25 )
    {
        if ( attentionto_target[0] == 'n' )
        {
            M_attentionto_side = NEUTRAL;
            M_attentionto_unum = Unum_Unknown;
        }
        else if ( attentionto_target[0] == 'l' )
        {
            M_attentionto_side = LEFT;
            M_attentionto_unum
                = static_cast< int >( std::strtol( attentionto_target + 2, NULL, 10 ) );
        }
        else if ( attentionto_target[0] == 'r' )
        {
            M_attentionto_side = RIGHT;
            M_attentionto_unum
                = static_cast< int >( std::strtol( attentionto_target + 2, NULL, 10 ) );
        }
        else
        {
            std::cerr << "Received unknown attentionto target ["
                      << attentionto_target << "]" << std::endl;
            M_attentionto_side = NEUTRAL;
            M_attentionto_unum = Unum_Unknown;
        }

        if ( version >= 12.0 )
        {
            parseCollision( msg + n_read, NULL );
        }
    }
    else if ( version >= 7.0
              && std::sscanf( msg,
                              "(sense_body %ld (view_mode %7[^ ] %7[^)])"
                              " (stamina %lf %lf)"
                              " (speed %lf %lf) (head_angle %lf)"
                              " (kick %d) (dash %d) (turn %d) (say %d) (turn_neck %d)"
                              " (catch %d) (move %d) (change_view %d))",
                              &sense_time, vqual, vwidth,
                              &M_stamina, &M_effort,
                              &M_speed_mag, &M_speed_dir_relative,
                              &M_neck_relative,
                              &M_kick_count, &M_dash_count,
                              &M_turn_count, &M_say_count,
                              &M_turn_neck_count, &M_catch_count,
                              &M_move_count, &M_change_view_count) == 16 )
    {

    }
    else if ( version >= 6.0
              && std::sscanf( msg,
                              "(sense_body %ld (view_mode %7[^ ] %7[^)])"
                              " (stamina %lf %lf)"
                              " (speed %lf %lf) (head_angle %lf)"
                              " (kick %d) (dash %d) (turn %d) (say %d) (turn_neck %d)",
                              &sense_time, vqual, vwidth,
                              &M_stamina, &M_effort,
                              &M_speed_mag, &M_speed_dir_relative,
                              &M_neck_relative,
                              &M_kick_count, &M_dash_count,
                              &M_turn_count, &M_say_count,
                              &M_turn_neck_count) == 13 )
    {

    }
    else if ( version >= 5.0
              && std::sscanf( msg,
                              "(sense_body %ld (view_mode %7[^ ] %7[^)])"
                              " (stamina %lf %lf)"
                              " (speed %lf) (head_angle %lf)"
                              " (kick %d) (dash %d) (turn %d) (say %d) (turn_neck %d)",
                              &sense_time, vqual, vwidth,
                              &M_stamina, &M_effort,
                              &M_speed_mag,
                              &M_neck_relative,
                              &M_kick_count, &M_dash_count,
                              &M_turn_count, &M_say_count,
                              &M_turn_neck_count) == 12 )
    {

    }
    else if ( std::sscanf( msg,
                           "(sense_body %ld (view_mode %7[^ ] %7[^)])"
                           " (stamina %lf %lf)"
                           " (speed %lf)"
                           " (kick %d) (dash %d) (turn %d) (say %d)",
                           &sense_time, vqual, vwidth,
                           &M_stamina, &M_effort,
                           &M_speed_mag,
                           &M_kick_count, &M_dash_count,
                           &M_turn_count, &M_say_count) == 10 )
    {

    }
    else
    {
        std::cerr << "parse2 error" << std::endl;
        return;
    }



    switch ( vqual[0] ) {
    case 'h':
        M_view_quality = ViewQuality::HIGH;
        break;
    case 'l':
        M_view_quality = ViewQuality::LOW;
        //std::cerr << "CAUTION!! sense_body: view quality is LOW" << std::endl;
        // 中文：std::cerr << "注意!! sense_body: 视野质量较低" << std::endl;
        break;
    default:
        std::cerr << "sense_body: Unknown View Quality" << std::endl;
        break;
    }

    switch ( vwidth[1] ) {
    case 'o':  // "normal"（普通）
    // 中文："normal"（普通）
        M_view_width = ViewWidth::NORMAL;
        break;
    case 'a':  // "narrow"（窄）
    // 中文："narrow"（窄）
        M_view_width = ViewWidth::NARROW;
        break;
    case 'i':  // "wide"（宽）
    // 中文："wide"（宽）
        M_view_width = ViewWidth::WIDE;
        break;
    default:
        std::cerr << "sense_body: Unknown View Width" << std::endl;
        break;
    }
}

/*-------------------------------------------------------------------*/
/*!
  \brief 解析碰撞信息（none/ball/player/post）
*/
bool
BodySensor::parseCollision( const char * msg,
                            char ** next )
{
    // (collision {none|[(ball)][(player)][(post)]})

    if ( std::strncmp( "(collision ", msg, 11 ) )
    {
        std::cerr << M_time << " sense_body. illegal collision tag ["
                  << msg << "]" << std::endl;
        return false;
    }

    M_none_collided = false;
    M_ball_collided = false;
    M_player_collided = false;
    M_post_collided = false;

    msg += 11;
    //while ( *msg != '\0' && *msg != '(' ) ++msg;
    //while ( *msg != '\0' && *msg != ' ' ) ++msg; // skip "(collision"
    // 中文：while ( *msg != '\0' && *msg != ' ' ) ++msg; // 跳过 "(collision"
    while ( *msg == ' ' ) ++msg; // 跳过空格
    // 中文：跳过空格

    if ( ! std::strncmp( msg, "none", 4 ) )
    {
        M_none_collided = true;

        if ( next )
        {
            while ( *msg != '\0' && *msg != '(' ) ++msg;
            *next = const_cast< char * >( msg );
        }
        return true;
    }

    int n_read = 0;
    char name[16];
    while ( *msg != '\0' && *msg != ')' )
    {
        if ( std::sscanf( msg, " ( %15[^()] ) %n ",
                          name, &n_read ) != 1 )
        {
            break;
        }
        msg += n_read;

        if ( ! std::strcmp( "ball", name ) )
        {
            M_ball_collided = true;
        }
        else if ( ! std::strcmp( "player", name ) )
        {
            M_player_collided = true;
        }
        else if ( ! std::strcmp( "post", name ) )
        {
            M_post_collided = true;
        }
        else
        {
            std::cerr << M_time << " sense_body. Unknown collision type ["
                      << name << "]" << std::endl;
        }
    }

    if ( next )
    {
        while ( *msg != '\0' && *msg != '(' ) ++msg;
        *next = const_cast< char * >( msg );
    }

    return true;
}


/*-------------------------------------------------------------------*/
/*!
  \brief 解析犯规充电周期与黄/红牌信息
*/
bool
BodySensor::parseFoul( const char * msg,
                       char ** next )
{
    // (foul (charged 0) (card {none|yellow|red}))

    int n_read = 0;

    while ( *msg != '\0' && *msg != '(' ) ++msg;
    while ( *msg != '\0' && *msg != ' ' ) ++msg; // 跳过 "(foul"
    // 中文：跳过 "(foul"

    int cycles = 0;

    if ( std::sscanf( msg, " ( charged %d ) %n ",
                      &cycles, &n_read ) != 1
         || n_read == 0 )
    {
        std::cerr << M_time << " sense_body. illegal foul charge expires ["
                  << msg << "]" << std::endl;
        return false;
    }
    msg += n_read;
    n_read = 0;

    M_charged_expires = cycles;

    char card[8];

    if ( std::sscanf( msg, " ( card %7[^)] ) %n",
                      card, &n_read ) != 1
         || n_read == 0 )
    {
        std::cerr << M_time << " sense_body. illegal card information ["
                  << msg << "]" << std::endl;
        return false;
    }
    msg += n_read;

    if ( ! std::strcmp( card, "none" ) )
    {
        M_card = NO_CARD;
    }
    else if ( ! std::strcmp( card, "yellow" ) )
    {
        M_card = YELLOW;
    }
    else if ( ! std::strcmp( card, "red" ) )
    {
        M_card = RED;
    }
    else
    {
        std::cerr << M_time << " sense_body. unknown card type ["
                  << card << "]" << std::endl;
        M_card = NO_CARD;
    }

    while ( *msg == ' ' ) ++msg;
    if ( *msg == ')' ) ++msg;

    if ( next )
    {
        *next = const_cast< char * >( msg );
    }

    return true;
}

/*-------------------------------------------------------------------*/
/*!

*/
std::ostream &
BodySensor::print( std::ostream & os ) const
{
    std::string side_str;
    switch ( M_attentionto_side ) {
    case LEFT:
        side_str = "left";
        break;
    case RIGHT:
        side_str = "right";
        break;
    default:
        side_str = "neutral";
        break;
    }

    os <<  "sense_body" << M_time
       << "\n view_quality: " << M_view_quality.str()
       << "\n view_width: " << M_view_width.str()
       << "\n stamina: " << M_stamina
       << "\n effort: " << M_effort
       << "\n speed-mag: " << M_speed_mag
       << "\n speed-dir: " << M_speed_dir_relative
       << "\n neck_angle: " << M_neck_relative
       << "\n"
       << "\n kick:  " << M_kick_count
       << "\n dash:  " << M_dash_count
       << "\n turn:  " << M_turn_count
       << "\n say:   " << M_say_count
       << "\n turn_neck: " << M_turn_neck_count
       << "\n catch: " << M_catch_count
       << "\n move:  " << M_move_count
       << "\n change_view: " << M_change_view_count
       << "\n attentionto: " << M_attentionto_count
       << "\n pointto: " << M_pointto_count
       << "\n tackle: " << M_tackle_count
       << "\n"
       << "\n arm-movable: " << M_arm_movable
       << "\n arm-expire:  " << M_arm_expires
       << "\n pointto-dist: " << M_pointto_dist
       << "\n pointto-dir:  " << M_pointto_dir
       << "\n"
       << "\n attentionto-side: " << side_str
       << "\n attentionto-num: " << M_attentionto_unum
       << "\n tackle-expires: " << M_tackle_expires

       << std::endl;

    return os;
}

}
