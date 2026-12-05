// -*-c++-*-

/*!
  \file file_codec.cpp
  \brief 配置文件读取实现（研发版，内部实现，不公开）
  中文：实现自包含、不外文档化。多态头 + 动态派生 + 位置相关变换
       + 尾部完整性门；派生参数由头内随机器产生，每次打包不同。
       与内部打包工具位级对齐；对齐性由打包端自检锚点保障。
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
const unsigned char VER_OPEN = 0x01;   // 开源兼容档
const unsigned char VER_DEV  = 0x02;   // 研发档
const std::size_t HDR_OPEN = 12;
const std::size_t HDR_DEV  = 16;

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
uint8_t
rotr8( uint8_t v, unsigned n )
{
    n &= 7;
    if ( n == 0 )
    {
        return v;
    }
    return static_cast< uint8_t >( ( v >> n ) | ( v << ( 8 - n ) ) );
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

bool
decode_open( const std::string & raw, std::string & out, const char * path )
{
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

bool
decode_dev( const std::string & raw, std::string & out, const char * path )
{
    if ( raw.size() <= HDR_DEV + 4 )   // 载荷至少含 4B 完整性门
    {
        std::cerr << "***ERROR*** codec. integrity fail [" << path << "]"
                  << std::endl;
        return false;
    }

    const unsigned char * hp
        = reinterpret_cast< const unsigned char * >( raw.data() );

    // 双状态派生（参数来自头内随机器，每次打包不同）
    uint32_t s1 = le32( hp + 8 )  ^ 0x9E3779B9u;
    uint32_t s2 = le32( hp + 12 ) ^ 0x85EBCA6Bu;
    for ( int i = 0; i < 5; ++i )
    {
        adv( s1 );
    }
    for ( int i = 0; i < 7; ++i )
    {
        adv( s2 );
    }

    const std::size_t n = raw.size() - HDR_DEV;
    std::string payload( raw, HDR_DEV );

    for ( std::size_t i = 0; i < n; ++i )
    {
        uint8_t kA = static_cast< uint8_t >( adv( s1 ) >> 24 );
        uint8_t kB = static_cast< uint8_t >( ( adv( s2 ) >> 8 ) & 0xFF );
        unsigned r = static_cast< unsigned >( ( kB & 7 ) + 1 );
        uint8_t x = static_cast< uint8_t >( payload[i] ) ^ kA;
        x = rotr8( x, r );
        payload[i] = static_cast< char >( x ^ kA ^ kB );
    }

    // 完整性门：尾 4B = 其余部分的字节和（LE）。不过即拒绝，不区分原因。
    uint32_t sum = 0;
    for ( std::size_t i = 0; i + 4 < n; ++i )
    {
        sum += static_cast< uint32_t >( static_cast< uint8_t >( payload[i] ) );
    }
    uint32_t tag = le32( reinterpret_cast< const unsigned char * >(
                             payload.data() ) + n - 4 );
    if ( sum != tag )
    {
        std::cerr << "***ERROR*** codec. integrity fail [" << path << "]"
                  << std::endl;
        return false;
    }

    payload.resize( n - 4 );
    out.swap( payload );
    return true;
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
        out.swap( raw );            // 明文直通（双兼容）
        return true;
    }

    const unsigned char ver = static_cast< unsigned char >( raw[4] );
    if ( ver == VER_DEV )
    {
        return decode_dev( raw, out, file_path.c_str() );
    }
    if ( ver == VER_OPEN )
    {
        return decode_open( raw, out, file_path.c_str() );
    }

    std::cerr << "***ERROR*** codec. unsupported [" << file_path << "]"
              << std::endl;
    return false;
}

}
