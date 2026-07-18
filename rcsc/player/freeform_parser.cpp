// -*-c++-*-

/*!
  \file freeform_parser.cpp
  \brief 教练自由格式消息解析器 源文件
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
 * 文件：freeform_parser.cpp
 * 作用：实现 FreeformParser，解析教练员通过自由格式消息下发的
 *       (player_types ...) 信息，据此更新对方球员（按球衣号）的球员类型。
 * 位置：rcsc/player 框架库，被音频解析流程调用（WorldModel 收到 coach
 *       freeform 时触发）。
 * 关键类/函数：
 *   - FreeformParser::parse()：逐字段扫描消息，校验球衣号(1..11)与
 *     球员类型 id，调用 world.setTheirPlayerType() 写入世界模型。
 * 关键设计点：
 *   - 仅支持 (player_types ...) 一种消息；不匹配则返回 0 交由其他解析器。
 *   - 使用 sscanf 与 ')' 作为结束符手工推进指针，逐条解析。
 */

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "freeform_parser.h"

#include "world_model.h"

#include <rcsc/common/player_param.h>
#include <rcsc/common/logger.h>

#include <cstring>

namespace rcsc {


/*-------------------------------------------------------------------*/
/*!

*/
FreeformParser::FreeformParser( WorldModel & world )
    : M_world( world )
{

}

/*-------------------------------------------------------------------*/
/*!

*/
int
FreeformParser::parse( const char * msg )
{
    if ( std::strncmp( msg, "(player_types ", 14 ) != 0 )
    {
        // 不支持的消息类型
        // 中文：不支持的消息类型
        return 0;
    }

    int total_read = 14;
    msg += 14;

    while ( *msg != '\0' )
    {
        if ( *msg == ')' )
        {
            total_read += 1;
            ++msg;
            break;
        }

        int unum = 0;
        int type = -1;
        int n_read = 0;

        if ( std::sscanf( msg, " ( %d %d ) %n ",
                          &unum, &type, &n_read ) != 2 )
        {
            std::cerr << "***ERROR*** FreeformParser::parse()"
                  << " Illegal message [" << msg << "]"
                  << std::endl;
            dlog.addText( Logger::SENSOR,
                          __FILE__" (parse) Illegal message [%s]",
                          msg );
            return total_read;
        }

        if ( unum < 1 || 11 < unum )
        {
            std::cerr << "***ERROR*** FreeformParser::parse()"
                  << " Illegal uniform number [" << msg << "]"
                  << std::endl;
            dlog.addText( Logger::SENSOR,
                          __FILE__" (parse) Illegal uniform number [%s]",
                          msg );
            return total_read;
        }

        int id = type;
        if ( id != Hetero_Unknown
             && id < 0
             && PlayerParam::i().playerTypes() <= id )
        {
            std::cerr << "***ERROR*** FreeformParser::parse()"
                  << " Illegal player type [" << msg << "]"
                  << std::endl;
            dlog.addText( Logger::SENSOR,
                          __FILE__" (parse) Illegal player type [%s]",
                          msg );
            return total_read;
        }

        total_read += n_read;
        msg += n_read;

        M_world.setTheirPlayerType( unum, id );
    }

    return total_read;
}


} // 命名空间 rcsc 结束
// 中文：命名空间 rcsc 结束
