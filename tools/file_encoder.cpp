// -*-c++-*-

/*!
  \file tools/file_encoder.cpp

  \brief 构建期配置编码工具（开源档）

  中文：make 期对 data/ 运行时配置执行容器化编码（开源档 ver01，
       算法与 rcsc/common/file_codec.cpp 读取端一致并随之公开）。
       幂等：已是容器格式的文件自动跳过，重复 make 不二次编码。
       明文文件编码后原地写回，文件名不变。

  用法: file_encoder <conf...>
*/

#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <fstream>
#include <sstream>
#include <iostream>
#include <random>
#include <string>
#include <vector>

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
void
put_le32( unsigned char * p, uint32_t v )
{
    p[0] = static_cast< unsigned char >( v & 0xFF );
    p[1] = static_cast< unsigned char >( ( v >> 8 ) & 0xFF );
    p[2] = static_cast< unsigned char >( ( v >> 16 ) & 0xFF );
    p[3] = static_cast< unsigned char >( ( v >> 24 ) & 0xFF );
}

uint32_t
host_rand32()
{
    static bool seeded = false;
    static uint32_t st = 0;
    if ( ! seeded )
    {
        std::random_device rd;
        st = rd();
        uintptr_t a = reinterpret_cast< uintptr_t >( &seeded );
        st ^= static_cast< uint32_t >( a ) * 0x9E3779B9u;
        seeded = true;
    }
    adv( st );
    return st;
}

bool
encode_open( const std::string & data, std::string & out )
{
    uint32_t seed = host_rand32();
    if ( seed == 0 )
    {
        seed = 0x5D504C43u;   // 全零回退锚点
    }

    uint32_t s = seed;
    unsigned char hb[4];
    put_le32( hb, seed );

    std::string result;
    result.reserve( HDR_OPEN + data.size() );
    result.append( HDR, 4 );
    result.push_back( static_cast< char >( VER_OPEN ) );
    result.push_back( '\0' );
    result.push_back( '\0' );
    result.push_back( '\0' );
    result.append( reinterpret_cast< const char * >( hb ), 4 );

    const unsigned char * dp
        = reinterpret_cast< const unsigned char * >( data.data() );
    for ( std::size_t i = 0; i < data.size(); ++i )
    {
        uint8_t k = static_cast< uint8_t >( adv( s ) >> 24 );
        result.push_back( static_cast< char >( dp[i] ^ k ) );
    }

    out.swap( result );
    return true;
}

} // anonymous namespace

int
main( int argc, char ** argv )
{
    if ( argc < 2 )
    {
        std::cerr << "usage: " << argv[0] << " <conf...>" << std::endl;
        return 1;
    }

    int encoded = 0, skipped = 0, missing = 0;

    for ( int a = 1; a < argc; ++a )
    {
        const char * path = argv[a];

        std::ifstream fin( path, std::ios_base::binary );
        if ( ! fin )
        {
            std::cerr << "[ENCODER] skip(missing) " << path << std::endl;
            ++missing;
            continue;
        }
        std::ostringstream buf;
        buf << fin.rdbuf();
        const std::string raw = buf.str();
        fin.close();

        // 幂等闸：已是容器格式 → 跳过（重复 make 不二次编码）
        if ( raw.size() >= 4 && std::memcmp( raw.data(), HDR, 4 ) == 0 )
        {
            ++skipped;
            continue;
        }

        if ( raw.empty() )
        {
            std::cerr << "[ENCODER] skip(empty) " << path << std::endl;
            ++skipped;
            continue;
        }

        std::string out;
        if ( ! encode_open( raw, out ) )
        {
            std::cerr << "[ENCODER] FAIL " << path << std::endl;
            return 2;
        }

        std::ofstream fout( path, std::ios_base::binary | std::ios_base::trunc );
        if ( ! fout )
        {
            std::cerr << "[ENCODER] FAIL(write) " << path << std::endl;
            return 2;
        }
        fout.write( out.data(), static_cast< std::streamsize >( out.size() ) );
        fout.close();
        if ( ! fout )
        {
            std::cerr << "[ENCODER] FAIL(write) " << path << std::endl;
            return 2;
        }
        ++encoded;
    }

    std::cout << "[ENCODER] encoded=" << encoded
              << " skipped=" << skipped
              << " missing=" << missing << std::endl;
    return 0;
}
