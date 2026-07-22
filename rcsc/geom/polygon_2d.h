// -*-c++-*-

/*!
  \file polygon_2d.h
  \brief 2D polygon region Header File.
*/
// 中文：2D 多边形区域类的头文件。

/*
 *Copyright:

 Copyright (C) Hiroki Shimora, Hidehisa Akiyama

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

#ifndef RCSC_GEOM_POLYGON2D_H
#define RCSC_GEOM_POLYGON2D_H

#include <rcsc/geom/region_2d.h>

#include <vector>

namespace rcsc {

class Vector2D;
class Rect2D;

/*!
  \class Polygon2D
  \brief 2D polygon region class
 */
// 中文：2D 多边形区域类。
class Polygon2D
    : public Region2D {
private:
    std::vector< Vector2D > M_vertices;

public:
    /*!
      \brief create empty polygon
    */
      // 中文：创建空多边形。
    Polygon2D();

    /*!
      \brief create polygon with points
      \param v array of points
    */
      // 中文：用给定点集构造多边形。
    Polygon2D( const std::vector< Vector2D > & v );

    /*!
      \brief clear all data.
    */
      // 中文：清空所有数据。
    void clear();

    /*!
      \brief set polygon with points
      \param v array of points
      \return const reference to itself
    */
      // 中文：用给定点集设置多边形，返回自身的常量引用。
    const Polygon2D & assign( const std::vector< Vector2D > & v );

    /*!
      \brief append point to polygon
      \param p new point
    */
      // 中文：向多边形追加一个新顶点。
    void addVertex( const Vector2D & p )
      {
          M_vertices.push_back( p );
      }

    /*!
      \brief get list of point of this polygon
      \return const reference to point list
    */
      // 中文：获取该多边形的顶点列表。
    const std::vector< Vector2D > & vertices() const
      {
          return M_vertices;
      }

    /*!
      \brief check point is in this polygon or not. the point on segment lines is allowed.
      \param p point for checking
      \return true if point is in this polygon
    */
      // 中文：判断点是否位于多边形内（允许落在边线上）。
    virtual
    bool contains( const Vector2D & p ) const
      {
          return contains( p, true );
      }

    /*!
      \brief check point is in this polygon or not
      \param p point for checking
      \param allow_on_segment when point is on outline,
      if this parameter is set to true, returns true
      \return true if point is in this polygon
    */
      // 中文：判断点是否位于多边形内（allow_on_segment 为 true 时允许落在边线上）。
    bool contains( const Vector2D & p,
                   const bool allow_on_segment ) const;

    /*!
      \brief get bounding box of this polygon
      \return bounding box of this polygon
    */
      // 中文：获取该多边形的包围盒。
    Rect2D getBoundingBox() const;

    /*!
      \brief get centor of bounding box of this polygon
      \return centor of bounding box of this polygon
    */
      // 中文：获取该多边形包围盒的中心点。
    Vector2D xyCenter() const;

    /*!
      \brief get minimum distance between this polygon and point
      \param p point
      \param check_as_plane if this parameter is set to true, handle this
      polygon as a plane polygon,
      otherwise handle this polygon as a polyline polygon.
      when point is inside of this polygon, distance between plane polygon
      and point is 0,
      distance between polyline polygon and point is minimum distance
      between each segments of this polygon.
      \return minimum distance between this polygon and point
    */
      // 中文：获取该多边形到给定点的最小距离（按平面或折线模式计算）。
    double dist( const Vector2D & p,
                 const bool check_as_plane = true ) const;

    /*!
      \brief get area of this polygon
      \return value of area with sign.
    */
      // 中文：获取该多边形的面积（带符号）。
    virtual
    double area() const;

    /*!
      \brief calculate doubled signed area value
      \return value of doubled signed area.
      If vertices are placed counterclockwise order, returns positive number.
      If vertices are placed clockwise order, returns negative number.
      Otherwise, returns 0.
    */
      // 中文：计算两倍有符号面积（逆时针为正，顺时针为负，否则为 0）。
    double doubleSignedArea() const;

    /*!
      \brief check vertexes of this polygon is placed counterclockwise ot not
      \return true if counterclockwise
    */
      // 中文：判断多边形顶点是否按逆时针排列。
    bool isCounterclockwise() const;

    /*!
      \brief check vertexes of this polygon is placed clockwise ot not
      \return true if clockwise
    */
      // 中文：判断多边形顶点是否按顺时针排列。
    bool isClockwise() const;

    /*!
      \brief get a polygon clipped by a rectangle
      \param r rectangle for clipping
      \return a polygon. if polygon is separated by edges of rectangle,
      each separated polygon is connected to one polygon.
    */
      // 中文：获取被矩形裁剪后的多边形（若被矩形边分割则合并为一个多边形）。
    Polygon2D getScissoredConnectedPolygon( const Rect2D & r ) const;
};

}

#endif
