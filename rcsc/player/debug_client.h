// -*-c++-*-

/*!
  \file debug_client.h
  \brief 调试服务器（Soccer Viewer 与 soccerwindow2）接口 头文件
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
 * 文件：debug_client.h
 * 作用：声明调试客户端类 DebugClient，作为球员智能与可视化工具
 *       （Soccer Viewer、soccerwindow2）之间的接口。
 * 位置：rcsc/player 框架库头文件，供 world_model 等模块包含。
 * 关键类/结构：
 *   - DebugClient：对外提供 connect/open/close/writeAll/clear 以及
 *     addMessage/addLine/addTriangle/addRectangle/addCircle 等接口。
 *   - 内部维护主缓冲区、目标球员/点、绘制几何队列等。
 * 关键设计点：
 *   - MAX_LINE/MAX_TRIANGLE/MAX_RECT/MAX_CIRCLE 限制单条消息元素数量。
 *   - M_on 控制是否生成调试信息；M_connected/M_write_mode 区分
 *     实时发送与写盘两种模式。
 */

/////////////////////////////////////////////////////////////////////

#ifndef RCSC_PLAYER_DEBUG_CLIENT_H
#define RCSC_PLAYER_DEBUG_CLIENT_H

#include <rcsc/geom/segment_2d.h>
#include <rcsc/geom/triangle_2d.h>
#include <rcsc/geom/rect_2d.h>
#include <rcsc/geom/circle_2d.h>

#include <boost/shared_ptr.hpp>

#include <fstream>
#include <vector>
#include <map>
#include <string>

namespace rcsc {

class UDPSocket;
class WorldModel;
class ActionEffector;

/*!
  \class DebugClient
  \brief 调试服务器接口类。

  当前支持的调试服务器：
  - Soccer_Viewer
  - soccerwindow2。
*/
class DebugClient {
public:

    static const std::size_t MAX_LINE = 50; //!< 单条消息中线条的最大数量。
    // 中文：< 单条消息中线条的最大数量。
    static const std::size_t MAX_TRIANGLE = 50; //!< 单条消息中三角形的最大数量。
    // 中文：< 单条消息中三角形的最大数量。
    static const std::size_t MAX_RECT = 50; //!< 单条消息中矩形的最大数量。
    // 中文：< 单条消息中矩形的最大数量。
    static const std::size_t MAX_CIRCLE = 50; //!< 单条消息中圆形的最大数量。
    // 中文：< 单条消息中圆形的最大数量。

private:

    //! 为 false 时，不生成任何调试信息。
    // 中文：为 false 时，不生成任何调试信息。
    bool M_on;

    //! 连接状态标志。
    // 中文：连接状态标志。
    bool M_connected;

    //! 到调试服务器的连接
    // 中文：到调试服务器的连接
    boost::shared_ptr< UDPSocket > M_socket;

    //! 输出文件流
    // 中文：输出文件流
    std::ofstream M_server_log;

    //! 写盘模式标志
    // 中文：写盘模式标志
    bool M_write_mode;

    //! 输出所有信息的主缓冲区
    // 中文：输出所有信息的主缓冲区
    std::string M_main_buffer;

    //! 显示中指示的目标球员号
    // 中文：显示中指示的目标球员号
    int M_target_unum;
    //! 显示中指示的目标点
    // 中文：显示中指示的目标点
    Vector2D M_target_point;
    //! 显示中指示的消息
    // 中文：显示中指示的消息
    std::string M_message;

    //! 显示中绘制的线条
    // 中文：显示中绘制的线条
    std::vector< Segment2D > M_lines;
    //! 待绘制的三角形信息
    // 中文：待绘制的三角形信息
    std::vector< Triangle2D > M_triangles;
    //! 待绘制的矩形信息
    // 中文：待绘制的矩形信息
    std::vector< Rect2D > M_rectangles;
    //! 待绘制的圆形信息
    // 中文：待绘制的圆形信息
    std::vector< Circle2D > M_circles;


public:
    /*!
      \brief 初始化和/或预留成员变量
    */
    DebugClient();

    /*!
      \brief 关闭连接与文件。
    */
    ~DebugClient();

    /*!
      \brief 连接到调试服务器
      \param hostname 调试服务器运行所在的主机名字符串
      \param port 调试服务器连接所用端口号
    */
    void connect( const std::string & hostname,
                  const int port );

    /*!
      \brief 打开调试服务器消息日志文件。
      \param log_dir 日志目录路径名。
      \param teamname 队名。
      \param unum 球员球衣号。
     */
    bool open( const std::string & log_dir,
               const std::string & teamname,
               const int unum );

    /*!
      \brief 输出到流或 socket
      \param world 对 WorldModel 对象的 const 引用
      \param effector 对 ActionEffector 对象的 const 引用
    */
    void writeAll( const WorldModel & world,
                   const ActionEffector & effector );

private:
    /*!
      \brief 关闭文件与连接
    */
    void close();

    /*!
      \brief 生成调试消息
      \param world 对 WorldModel 对象的 const 引用
      \param effector 对 ActionEffector 对象的 const 引用
    */
    void toStr( const WorldModel & world,
                const ActionEffector & effector );

    /*!
      \brief 向调试服务器发送调试消息
    */
    void send();

    /*!
      \brief 将调试消息写入磁盘
      \param cycle 当前比赛周期
    */
    void write( const long & cycle );

public:
    /*!
      \brief 清除所有数据
    */
    void clear();

    /*!
      \brief 向缓冲区追加格式化字符串
      \param msg 格式化文本
    */
    void addMessage( const char * msg,
                     ... );

    /*!
      \brief 设置目标球员
      \param unum 目标球员的球衣号
    */
    void setTarget( const int unum )
      {
          M_target_unum = unum;
      }

    /*!
      \brief 设置目标点
      \param p 目标点
    */
    void setTarget( const Vector2D & p )
      {
          M_target_point = p;
      }

    /*!
      \brief 设置待绘制的线段信息
      \param from 线段起点
      \param to 线段终点
    */
    void addLine( const Vector2D & from,
                  const Vector2D & to );

    /*!
      \brief 设置待绘制的三角形信息
      \param v1 顶点 1
      \param v2 顶点 2
      \param v3 顶点 3
    */
    void addTriangle( const Vector2D & v1,
                      const Vector2D & v2,
                      const Vector2D & v3 )
      {
          if ( M_on )
          {
              addTriangle( Triangle2D( v1, v2, v3 ) );
          }
      }

    /*!
      \brief 设置待绘制的三角形信息
      \param tri 三角形对象
    */
    void addTriangle( const Triangle2D & tri );

    /*!
      \brief 设置待绘制的矩形信息
      \param rect 矩形对象
    */
    void addRectangle( const Rect2D & rect );

    /*!
      \brief 设置待绘制的圆信息
      \param center 圆心坐标
      \param radius 半径值
     */
    void addCircle( const Vector2D & center,
                    const double & radius )
      {
          addCircle( Circle2D( center, radius ) );
      }

    /*!
      \brief 设置待绘制的圆信息
      \param circle 圆对象
     */
    void addCircle( const Circle2D & circle );
};

}

#endif
