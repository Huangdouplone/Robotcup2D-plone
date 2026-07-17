// -*-c++-*-

/*!
  \file team_graphic.h
  \brief team graphic data class Header File
*/

/*
 *Copyright:

 Copyright (C) Hidehisa Akiyama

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

#ifndef RCSC_COMMON_TEAM_GRAPHIC_H
#define RCSC_COMMON_TEAM_GRAPHIC_H

#include <boost/shared_ptr.hpp>

#include <vector>
#include <map>
#include <string>

namespace rcsc {

/*!
  \class TeamGraphic
  \brief team graphic data management class
 */
// TeamGraphic 类：队伍图形（team graphic）数据管理类
class TeamGraphic {
public:

    //! max pixel width of the team graphic
// 队伍图形的最大像素宽度
    static const int MAX_WIDTH;
    //! max pixel height of the team graphic
// 队伍图形的最大像素高度
    static const int MAX_HEIGHT;
    //! tile size unit
// 瓦片（tile）尺寸单位
    static const int TILE_SIZE;
    //! max colors
// 最大颜色数
    static const int MAX_COLOR;


    /*!
      \class XpmTile
      \brief 8x8 pixels xpm data contained by the TeamGraphic
    */
// XpmTile 类：TeamGraphic 内包含的 8x8 像素 xpm 数据
    class XpmTile {
    private:
        const int M_width; //!< width of this tile
// 该瓦片的宽度
        const int M_height; //!< height of this tile
// 该瓦片的高度
        const int M_cpp; //!< character per pixel of this tile
// 每像素字符数

        //! shared color strings
// 共享的颜色字符串
        std::vector< boost::shared_ptr< std::string > > M_colors;
        //! pixel lines
// 像素行数据
        std::vector< std::string > M_pixel_lines;

        // not used
// 未使用
        XpmTile();
    public:

        /*!
          \brief initialize xpm header information
          \param width xpm width
          \param height xpm height
          \param cpp characters per pixel
        */
// 初始化 xpm 头信息（宽度/高度/每像素字符数）
        XpmTile( const int width,
                 const int height,
                 const int cpp );

        /*!
          \brief get the xpm width
          \return pixel width value
        */
// 获取 xpm 宽度
        int width() const
          {
              return M_width;
          }

        /*!
          \brief get the xpm height
          \return pixel height value
        */
// 获取 xpm 高度
        int height() const
          {
              return M_width;
          }

        /*!
          \brief get the value of characters per pixel.
          \return the value of characters per pixel.
        */
// 获取每像素字符数
        int cpp() const
          {
              return M_cpp;
          }

        /*!
          \brief get used color strings
          \return color string container
        */
        const
// 获取已使用的颜色字符串
        std::vector< boost::shared_ptr< std::string > > & colors() const
          {
              return M_colors;
          }

        /*!
          \brief get pixel lines
          \return pixel line container
        */
        const
// 获取像素行数据
        std::vector< std::string > & pixelLines() const
          {
              return M_pixel_lines;
          }

        /*!
          \brief add xpm color data string
          \param color pointer to the color data string
        */
// 添加 xpm 颜色数据字符串
        void addColor( boost::shared_ptr< std::string > color )
          {
              M_colors.push_back( color );
          }

        /*!
          \brief add pixel line data
          \param line pixel line string
        */
// 添加像素行数据
        void addPixelLine( const std::string & line )
          {
              M_pixel_lines.push_back( line );
          }

        /*!
          \brief output xpm lines
          \param os refrence to the output stream
          \return refrence to the output stream
        */
// 输出 xpm 各行数据
        std::ostream & print( std::ostream & os ) const;
    };


    typedef boost::shared_ptr< XpmTile > Ptr; //!< XpmTile pointer
// XpmTile 指针类型
    typedef std::pair< int, int > Index; //!<  xpm tile index
// xpm 瓦片索引
    typedef std::map< Index, Ptr > Map; //!< xpm tile map
// xpm 瓦片映射表

private:
    int M_width; //!< total pixmap width
// 整个 pixmap 的宽度
    int M_height; //!< total pixmap height
// 整个 pixmap 的高度
    int M_cpp; //!< char per pixel
// 每像素字符数

    //! color data strings
// 颜色数据字符串
    std::vector< boost::shared_ptr< std::string > > M_colors;

    //! 8x8 xpm tiles
// 8x8 像素的 xpm 瓦片
    Map M_tiles;

public:

    /*!
      \brief initialize member variables with illegal values.
     */
// 用非法值初始化成员变量
    TeamGraphic();

    /*!
      \brief erase all data
     */
// 清除所有图形数据
    void clear();

    /*!
      \brief geth the total width of this team graphic
      \return pixel width value
     */
// 获取队伍图形总宽度
    int width() const
      {
          return M_width;
      }

    /*!
      \brief geth the total height of this team graphic
      \return pixel height value
     */
// 获取队伍图形总高度
    int height() const
      {
          return M_height;
      }

    /*!
      \brief get the xpm color data strings
      \return color strings container
     */
    const
// 获取 xpm 颜色数据字符串
    std::vector< boost::shared_ptr< std::string > > & colors() const
      {
          return M_colors;
      }

    /*!
      \brief get the tiled xpm data
      \return tiled xpm data map container
     */
    const
// 获取分块 xpm 数据映射
    Map & tiles() const
      {
          return M_tiles;
      }

    /*!
      \brief create tiled xpm from the raw xpm data
      \param xpm_data raw xpm string array
      \return true if successfully parsed
     */
// 从原始 xpm 数据创建分块 xpm 瓦片
    bool createXpmTiles( const char * const * xpm_data );

    /*!
      \brief analyze team_graphic_? message from rcssserver & add new xpm tile
      \param server_msg raw server message
      \return true if successfully analyzed
     */
// 解析 rcssserver 的 team_graphic_? 消息并添加新瓦片
    bool parse( const char * server_msg );

    /*!
      \brief read xpm data from the input file
      \param file_path input file path
      \return parsing result
     */
// 从输入文件读取 xpm 数据
    bool readXpmFile( const char * file_path );

    /*!
      \brief check if all xpm tiles have been completed or not
      \return checked result
     */
// 检查所有 xpm 瓦片是否已收集完整
    bool isValid() const;

private:

    /*!
      \brief find string from the color string pool
      \param str searched string
      \return string pointer. if not found null pointer is returned.
     */
// 在颜色字符串池中查找指定字符串
    boost::shared_ptr< std::string > findColor( const std::string & str );

public:

    /*!
      \brief output all tiled xpm data
      \param os reference to the output stream
      \return reference to the output stream
     */
// 输出所有分块 xpm 数据
    std::ostream & print( std::ostream & os ) const;
};

}

#endif
