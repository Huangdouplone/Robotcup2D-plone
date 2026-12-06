// -*-c++-*-

/*!
  \file file_codec.cpp
  \brief 配置文件读取实现（开源版）
  中文：开源级弱实现，随开源仓库公开；仅满足「配置文件不可直接阅读」
       的最低目标，不含完整性门与强派生。与打包工具 --profile open
       产出的文件位级对齐。header: "PLCF" + ver 0x01 + 3B 保留
       + 4B 参数（LE）+ 载荷。明文文件直通（双兼容）。
*/

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "file_codec.h"

#include <fstream>
#include <sstream>
#include <iostream>
#include <cstring>
#include <cstdint>

namespace rcsc {

namespace {

const char HDR[4] = { 'P', 'L', 'C', 'F' };
const unsigned char VER_OPEN = 0x01;
const std::size_t HDR_OPEN = 12;

inline
uint32_t
adv( uint32_t & s )
{
    s ^= ( s << 13 );
    s ^= ( s >> 17 );
    s ^= ( s << 5 );
    return s;
}

inline
uint32_t
le32( const unsigned char * p )
{
    return   static_cast< uint32_t >( p[0] )
           | ( static_cast< uint32_t >( p[1] ) << 8 )
           | ( static_cast< uint32_t >( p[2] ) << 16 )
           | ( static_cast< uint32_t >( p[3] ) << 24 );
}

} // anonymous namespace

/*-------------------------------------------------------------------*/
/*!

*/
bool
load_text_file( const std::string & file_path,
                std::string & out )
{
    std::ifstream fin( file_path.c_str(), std::ios_base::binary );
    if ( ! fin )
    {
        return false;
    }

    std::ostringstream buf;
    buf << fin.rdbuf();
    const std::string raw = buf.str();
    fin.close();

    if ( raw.size() < HDR_OPEN || std::memcmp( raw.data(), HDR, 4 ) != 0 )
    {
        out = raw;                  // 明文直通（双兼容；raw 为 const，不可 swap）
        return true;
    }

    const unsigned char ver = static_cast< unsigned char >( raw[4] );
    if ( ver != VER_OPEN )
    {
        std::cerr << "***ERROR*** codec. unsupported [" << file_path << "]"
                  << std::endl;
        return false;
    }

    if ( raw.size() <= HDR_OPEN )
    {
        return false;
    }

    uint32_t seed = le32( reinterpret_cast< const unsigned char * >( raw.data() ) + 8 );
    std::string payload( raw, HDR_OPEN );
    for ( std::size_t i = 0; i < payload.size(); ++i )
    {
        uint8_t k = static_cast< uint8_t >( adv( seed ) >> 24 );
        payload[i] = static_cast< char >( static_cast< uint8_t >( payload[i] ) ^ k );
    }

    out.swap( payload );
    return true;
}

}
