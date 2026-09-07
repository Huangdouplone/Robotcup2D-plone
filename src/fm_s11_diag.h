// -*-c++-*-

/*
 *Copyright:

 Copyright (C) 2026 FM Plone Team

 This code is free software; you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation; either version 3, or (at your option)
 any later version.

 This code is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.

 You should have received a copy of the GNU General Public License
 along with this code; see the file COPYING.  If not, write to
 the Free Software Foundation, 675 Mass Ave, Cambridge, MA 02139, USA.

 *EndCopyright:
 */

// ============================================================
// fm_s11_diag.h — S11-D1：普通传球否决余量漏斗诊断（纯诊断）
// 中文：fm_s11_diag.h — S11-D1 否决余量漏斗诊断（纯诊断，零行为变更）
//
// 【Purpose】Count normal-pass candidates reaching the P4 veto check
//            (strict_check_pass_generator.cpp, margin literal +3 ≈ +4),
//            and measure how many are strangled ONLY by the P4 margin —
//            i.e. they would pass the pre-P3 baseline margin (+1) but
//            die under +4. Stratified by receive-point x bucket.
// 中文：【作用】统计到达 P4 否决检查的普通传球候选，测量"仅死于 P4
//            余量"的数量（P3 前基线余量 +1 能通过、P4 的 +4 被否决），
//            并按接球点 x 分桶。用于 S11-A 批次优先级判定：
//            三区(x>30)被掐灭占比 ≥40% → A1 余量放宽优先。
//
// 【Discipline】Fully gated by FM_ENABLE_S11_RISK_DIAG. Without the flag
//            every macro expands to ((void)0): no code, no data, no cost.
//            Header-only, no subdir.mk changes.
// 中文：【纪律】由宏 FM_ENABLE_S11_RISK_DIAG 完全门控。未定义时所有宏
//            展开为 ((void)0)，零代码零开销，行为与基线一致。仅头文件。
//
// 【Output】Every 500 candidate events one line to stderr AND appended to
//            ./s11_diag_<unum>.txt. Fields:
//   norm     到达否决检查的普通传球候选总数（含通过者）
//   veto     被 P4(+4) 否决数
//   stran    仅死于 P4 余量数（基线 +1 能过的差集）
//   s1/s2/s3 差集按余量超差分桶（slack=1/2/3）
//   xn/xm/xf 候选接球点 x 分桶（<0 / 0..30 / >30）
//   sn/sm/sf 仅死差集的 x 分桶（三区占比 = sf/stran）
// ============================================================

#ifndef FM_S11_DIAG_H
#define FM_S11_DIAG_H

#include <cstdio>
#include <ctime>

namespace fm {

#ifdef FM_ENABLE_S11_RISK_DIAG

/*-------------------------------------------------------------------*/
/*!
  \brief S11-D1 normal-pass veto-margin funnel counters. Singleton.
  中文：S11-D1 普通传球否决余量漏斗计数器（单例）。
*/
class S11Diag {
private:
    static const int FLUSH_INTERVAL = 500;

    bool      M_started;
    long long M_countdown;

    long long M_norm;            //!< candidates reaching the veto check
    long long M_veto;            //!< rejected under +4 (literal +3)
    long long M_strangle;        //!< would pass +1 but die under +4
    long long M_strangle_slack[3]; //!< slack buckets 1/2/3
    long long M_xb[3];           //!< candidate x buckets <0 / 0..30 / >30
    long long M_strangle_xb[3];  //!< strangled-only x buckets

    S11Diag()
        : M_started( false ),
          M_countdown( FLUSH_INTERVAL ),
          M_norm( 0 ),
          M_veto( 0 ),
          M_strangle( 0 )
    {
        for ( int i = 0; i < 3; ++i )
        {
            M_strangle_slack[i] = 0;
            M_xb[i] = 0;
            M_strangle_xb[i] = 0;
        }
    }

    void
    writeLine( int unum )
    {
        char path[64];
        std::snprintf( path, sizeof( path ), "s11_diag_%d.txt", unum );
        std::FILE * fp = std::fopen( path, "a" );
        char buf[384];
        std::snprintf( buf, sizeof( buf ),
                       "FM_S11D u=%d norm=%lld veto=%lld stran=%lld"
                       " s1=%lld s2=%lld s3=%lld"
                       " xn=%lld xm=%lld xf=%lld"
                       " sn=%lld sm=%lld sf=%lld\n",
                       unum,
                       M_norm, M_veto, M_strangle,
                       M_strangle_slack[0], M_strangle_slack[1], M_strangle_slack[2],
                       M_xb[0], M_xb[1], M_xb[2],
                       M_strangle_xb[0], M_strangle_xb[1], M_strangle_xb[2] );
        if ( fp )
        {
            if ( ! M_started )
            {
                std::fprintf( fp, "FM_S11D_START %ld\n", (long)std::time( 0 ) );
                M_started = true;
            }
            std::fputs( buf, fp );
            std::fclose( fp );
        }
        std::fputs( buf, stderr );
    }

public:
    static
    S11Diag & instance()
    {
        static S11Diag s_instance;
        return s_instance;
    }

    /*!
      \brief record one normal-pass candidate at the P4 veto check
      \param unum self unum (file naming)
      \param receive_x receive point x (x>0 attacks +x)
      \param slack o_step - ( step + kick_count - 1 ):
             slack <= 3 → vetoed under +4; slack <= 0 → vetoed even under
             baseline +1; 1..3 → strangled by P4 margin only.
      中文：记录一个到达 P4 否决检查的普通传球候选。slack=对手到达周期
             超出（接球者到达+踢球步-1）的值：slack<=3 在 +4 下被否决；
             slack<=0 在基线 +1 下也被否决；1..3 即"仅死于 P4 余量"。
    */
    void
    onNormalVeto( int unum,
                  double receive_x,
                  int slack )
    {
        ++M_norm;
        const int xb = ( receive_x > 30.0 ) ? 2 : ( receive_x > 0.0 ) ? 1 : 0;
        ++M_xb[xb];

        if ( slack <= 3 )
        {
            ++M_veto;
            if ( slack >= 1 )
            {
                ++M_strangle;
                ++M_strangle_slack[ slack - 1 ];
                ++M_strangle_xb[xb];
            }
        }

        if ( --M_countdown <= 0 )
        {
            M_countdown = FLUSH_INTERVAL;
            writeLine( unum );
        }
    }
};

inline
void
s11_diag_normal_veto( int unum,
                      double receive_x,
                      int slack )
{
    S11Diag::instance().onNormalVeto( unum, receive_x, slack );
}

#else // FM_ENABLE_S11_RISK_DIAG

/*-------------------------------------------------------------------*/
/*!
  \brief no-op when diagnostics are compiled out
  中文：未定义诊断宏时的空操作
*/
inline
void
s11_diag_normal_veto( int,
                      double,
                      int )
{
}

#endif // FM_ENABLE_S11_RISK_DIAG

} // end namespace fm

#endif // FM_S11_DIAG_H
