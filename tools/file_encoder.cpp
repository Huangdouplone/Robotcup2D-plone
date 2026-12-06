// -*-c++-*-

/*!
  \file file_encoder.cpp

  \brief 构建期配置编码工具（研发档，仅内部构建链使用）

  中文：make 期对 data/ 运行时配置执行容器化编码（研发档 ver02），
       与 rcsc/common/file_codec.cpp 读取端位级互逆；对齐性由编码端
       与读取端共用的锚点自检保障。幂等：已是容器格式的文件自动跳过，
       重复 make 不二次编码。明文文件编码后原地写回，文件名不变。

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
const unsigned char VER_DEV = 0x02;
const std::size_t HDR_DEV = 16;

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
rotl8( uint8_t v, unsigned n )
{
    n &= 7;
    if ( n == 0 )
    {
        return v;
    }
    return static_cast< uint8_t >( ( v << n ) | ( v >> ( 8 - n ) ) );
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
    // 多源混合：random_device 与地址/时间熵叠加，避免平台熵不足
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
encode_dev( const std::string & data, std::string & out )
{
    // 双参数随机器（每次构建不同；全零回退到非零锚点）
    uint32_t r1 = host_rand32();
    uint32_t r2 = host_rand32();
    if ( r1 == 0 && r2 == 0 )
    {
        r1 = 0x9E3779B9u;
        r2 = 0x85EBCA6Bu;
    }

    uint32_t s1 = r1 ^ 0x9E3779B9u;
    uint32_t s2 = r2 ^ 0x85EBCA6Bu;
    for ( int i = 0; i < 5; ++i )
    {
        adv( s1 );
    }
    for ( int i = 0; i < 7; ++i )
    {
        adv( s2 );
    }

    // 载荷 = 明文 + 尾部完整性门（前段字节和，LE）
    const unsigned char * dp
        = reinterpret_cast< const unsigned char * >( data.data() );
    uint32_t sum = 0;
    for ( std::size_t i = 0; i < data.size(); ++i )
    {
        sum += dp[i];
    }

    const std::size_t n = data.size() + 4;
    std::vector< unsigned char > payload( n );
    std::memcpy( &payload[0], dp, data.size() );
    put_le32( &payload[data.size()], sum );

    std::string result;
    result.reserve( HDR_DEV + n );
    result.append( HDR, 4 );
    result.push_back( static_cast< char >( VER_DEV ) );
    result.push_back( '\0' );
    result.push_back( '\0' );
    result.push_back( '\0' );
    unsigned char hb[4];
    put_le32( hb, r1 );
    result.append( reinterpret_cast< const char * >( hb ), 4 );
    put_le32( hb, r2 );
    result.append( reinterpret_cast< const char * >( hb ), 4 );

    for ( std::size_t i = 0; i < n; ++i )
    {
        uint8_t kA = static_cast< uint8_t >( adv( s1 ) >> 24 );
        uint8_t kB = static_cast< uint8_t >( ( adv( s2 ) >> 8 ) & 0xFF );
        unsigned r = static_cast< unsigned >( ( kB & 7 ) + 1 );
        uint8_t x = payload[i] ^ kA ^ kB;
        result.push_back( static_cast< char >( rotl8( x, r ) ^ kA ) );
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

        // 空文件编码后会低于读取端最小长度，保持明文并提示
        if ( raw.empty() )
        {
            std::cerr << "[ENCODER] skip(empty) " << path << std::endl;
            ++skipped;
            continue;
        }

        std::string out;
        if ( ! encode_dev( raw, out ) )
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
