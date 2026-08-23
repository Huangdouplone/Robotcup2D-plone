// -*-c++-*-

/*!
  \file tools/test_we_intercept.cpp
  \brief S8-a 对拍测试：WE 拦截资产 vs 两套独立 ground truth
  中文：S8-a 对拍测试：WE 拦截资产 vs 两套独立 ground truth

  编译（VM，仓库根目录下；无需 ServerParam/整套 make）：
    g++ -O2 -std=c++11 -I. -Ircsc -Isrc \
        tools/test_we_intercept.cpp src/we_intercept.cpp \
        -lm -o /tmp/test_we_intercept

  运行（默认 20000 组随机样本，可带参数覆盖）：
    /tmp/test_we_intercept [样本数]

  双判定门（都过才允许宏开上场）：
   门1 discreteInterceptCycle vs 独立逐周期仿真：|err|<=1 占比 >= 95%
       —— 检验运行时消费端转录正确性（应接近 100%）。
   门2 calcInterception(解析) vs 连续模型二分真值：|err|<=0.01 占比 >= 95%
       —— 检验牛顿求解器数学正确性。

  已知且接受的模型间隙（2026-08-24 数值实验结论，勿当作 bug 修）：
  解析解是连续时间理想化，服务器只在整数周期判触球；“球擦身而过、
  触球窗口极窄”的位形下离散首触可比连续首触晚 20-80 周期。因此
  运行时消费端用 discreteInterceptCycle（整数语义精确），
  解析解仅作其扫描起点与 S9 数学资产。
  中文：cd 语义与 WE 原始一致——“观测陈旧 => 对手已预跑 cd 周期”
  的保守项（reach(n) = vp*(n+cd)），不是反应延迟。
*/

#include <we_intercept.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>
#include <algorithm>

namespace {

const double DECAY = 0.94; // rcssserver v19 默认 ball_decay

struct Sample {
    rcsc::Vector2D ball_pos;
    rcsc::Vector2D ball_dir; // 单位向量
    double spd;
    rcsc::Vector2D player_pos;
    double vp, ka, cd;
};

/*-------------------------------------------------------------------*/
/*!
  独立 ground truth 1：逐周期仿真（整数语义）。
  cd 为预跑补偿：reach(n) = vp*(n+cd)。
*/
int
simulate_discrete( const Sample & s, const int max_cycles = 250 )
{
    rcsc::Vector2D b = s.ball_pos;
    rcsc::Vector2D v = s.ball_dir * s.spd;
    for ( int n = 0; n <= max_cycles; ++n )
    {
        const double reach = s.vp * ( n + s.cd );
        if ( s.player_pos.dist( b ) <= reach + s.ka )
        {
            return n;
        }
        b += v;
        v *= DECAY;
    }
    return -1;
}

/*-------------------------------------------------------------------*/
/*!
  独立 ground truth 2：连续模型首触（细扫 + 二分，不依赖牛顿法）。
  g(x) = pt(x) - bt(x)；返回首个 g<=0 的 bt(x)，无则 -1。
*/
double
simulate_continuous( const Sample & s )
{
    const rcsc::Vector2D rel = s.player_pos - s.ball_pos;
    const double x0 = rel.x * s.ball_dir.x + rel.y * s.ball_dir.y;
    const double y0 = -rel.x * s.ball_dir.y + rel.y * s.ball_dir.x;
    const double max_x = s.spd / ( 1.0 - DECAY );

    if ( std::sqrt( x0 * x0 + y0 * y0 ) <= s.ka + s.cd * s.vp )
    {
        return 0.0;
    }

    const int steps = static_cast< int >( max_x / 0.05 ) + 2;
    double prev_x = 0.0;
    for ( int i = 1; i <= steps; ++i )
    {
        const double x = std::min( max_x - 1.0e-4, 0.05 * i );
        const double dist = std::sqrt( ( x - x0 ) * ( x - x0 ) + y0 * y0 );
        const double pt = std::max( 0.0, ( dist - s.ka ) / s.vp - s.cd );
        const double bt = std::log( 1.0 - x * ( 1.0 - DECAY ) / s.spd )
                          / std::log( DECAY );
        if ( pt <= bt )
        {
            // 在 (prev_x, x] 内二分
            double a = prev_x, b = x;
            for ( int k = 0; k < 60; ++k )
            {
                const double m = 0.5 * ( a + b );
                const double dd = std::sqrt( ( m - x0 ) * ( m - x0 ) + y0 * y0 );
                const double pp = std::max( 0.0, ( dd - s.ka ) / s.vp - s.cd );
                const double bb = std::log( 1.0 - m * ( 1.0 - DECAY ) / s.spd )
                                  / std::log( DECAY );
                if ( pp <= bb ) b = m; else a = m;
            }
            const double xr = 0.5 * ( a + b );
            return std::log( 1.0 - xr * ( 1.0 - DECAY ) / s.spd )
                   / std::log( DECAY );
        }
        prev_x = x;
    }
    return -1.0;
}

Sample
make_sample( std::mt19937 & rng, std::uniform_real_distribution< double > & u )
{
    Sample s;
    s.ball_pos = rcsc::Vector2D( ( u( rng ) - 0.5 ) * 100.0,
                                 ( u( rng ) - 0.5 ) * 64.0 );
    s.spd = 0.2 + u( rng ) * 4.3;
    s.ball_dir = rcsc::Vector2D::polar2vector( 1.0, u( rng ) * 360.0 );
    const double pdist = 0.3 + u( rng ) * 24.7;
    s.player_pos = s.ball_pos + rcsc::Vector2D::polar2vector( pdist, u( rng ) * 360.0 );
    s.vp = 0.85 + u( rng ) * 0.40;
    s.ka = 0.55 + u( rng ) * 0.50;
    s.cd = std::floor( u( rng ) * 3.0 ); // 0/1/2
    return s;
}

} // anonymous namespace

int
main( int argc, char ** argv )
{
    const int N = ( argc > 1 ? std::atoi( argv[ 1 ] ) : 20000 );

    std::mt19937 rng( 20260824u );
    std::uniform_real_distribution< double > uni01( 0.0, 1.0 );

    // ---- 门1：discreteInterceptCycle vs 独立逐周期仿真 ----
    int d_ok1 = 0, d_fail = 0;
    double d_maxae = 0.0;
    for ( int i = 0; i < N; ++i )
    {
        const Sample s = make_sample( rng, uni01 );
        const int sim_n = simulate_discrete( s );
        const int got = we::discreteInterceptCycle( s.ball_pos,
                                                    s.ball_dir * s.spd,
                                                    s.player_pos,
                                                    s.vp, s.ka, s.cd,
                                                    DECAY, 150 );
        bool ok;
        if ( sim_n < 0 )
        {
            ok = ( got < 0 ); // 双方都不可达（>150 vs >250 视为一致）
        }
        else if ( got < 0 )
        {
            ok = ( sim_n > 150 ); // 仿真可达但超出本函数视野
        }
        else
        {
            const double ae = std::fabs( got - sim_n );
            d_maxae = std::max( d_maxae, ae );
            ok = ( ae <= 1.0 );
            if ( ae > 3.0 ) ++d_fail;
        }
        if ( ok ) ++d_ok1;
    }

    // ---- 门2：calcInterception 解析解 vs 连续二分真值 ----
    int a_ok = 0, a_fail = 0;
    double a_maxae = 0.0;
    for ( int i = 0; i < N; ++i )
    {
        const Sample s = make_sample( rng, uni01 );
        const double truth = simulate_continuous( s );
        const double got = we::calcInterception( s.ball_pos,
                                                 s.ball_dir * s.spd,
                                                 s.player_pos,
                                                 s.vp, s.ka, s.cd,
                                                 DECAY,
                                                 static_cast< we::InterceptSolution * >( 0 ) );
        bool ok;
        if ( truth < 0.0 )
        {
            ok = true; // 连续也不可达的位形在本采样域基本不存在
        }
        else if ( got < 0.0 )
        {
            ok = false; // 解析弃权（连续真值存在）
            ++a_fail;
        }
        else
        {
            const double ae = std::fabs( got - truth );
            a_maxae = std::max( a_maxae, ae );
            ok = ( ae <= 0.01 );
            if ( ae > 0.05 ) ++a_fail;
        }
        if ( ok ) ++a_ok;
    }

    const double d_pct = 100.0 * d_ok1 / N;
    const double a_pct = 100.0 * a_ok / N;
    std::printf( "=== S8-a we_intercept 对拍结果 ===\n" );
    std::printf( "样本数: %d\n", N );
    std::printf( "门1 离散精确版 vs 逐周期仿真: |err|<=1 占比 %.2f%% (门 >=95%%)"
                 "  max|err|=%.1f  fail=%d\n", d_pct, d_maxae, d_fail );
    std::printf( "门2 解析解   vs 连续二分真值: |err|<=0.01 占比 %.2f%% (门 >=95%%)"
                 "  max|err|=%.4f  fail=%d\n", a_pct, a_maxae, a_fail );

    const bool pass = ( d_pct >= 95.0 ) && ( a_pct >= 95.0 );
    std::printf( pass
                 ? "\n[通过] 允许以 make CPPFLAGS=\"-DFM_ENABLE_WE_INTERCEPT\" 开宏跑 A/B 批\n"
                 : "\n[未过] 禁止开宏；把本输出整段发回分析\n" );
    return pass ? 0 : 1;
}
