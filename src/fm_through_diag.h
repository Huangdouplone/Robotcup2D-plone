// -*-c++-*-

/*
 *Copyright:

 Copyright (C) 2026 FM Plone Team

 This code is free software; you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation; either version 3, or (at your option)
 any later version.

 This code is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.

 You should have received a copy of the GNU General Public License
 along with this code; see the file COPYING.  If not, write to
 the Free Software Foundation, 675 Mass Ave, Cambridge, MA 02139, USA.

 *EndCopyright:
 */

// ============================================================
// fm_through_diag.h — S9 第一步：直塞候选生成漏斗诊断（纯诊断）
// 中文：fm_through_diag.h — 直塞候选生成漏斗诊断（纯诊断，零行为变更）
//
// 【Purpose】Count how many through-pass candidates survive each filter of
//            ActGen_ThroughPass::generate(), to locate which stage kills the
//            candidates (observed: only ~0.3 through passes per match).
// 中文：【作用】统计 ActGen_ThroughPass::generate() 各级过滤器放行/否决的
//            候选数，定位"直塞仅 0.3 次/场"的真实瓶颈在哪一级。
//
// 【Discipline】Fully gated by FM_ENABLE_THROUGH_DIAG. Without the flag every
//            macro expands to ((void)0): no code, no data, no runtime cost —
//            the binary behaves identically to baseline. Header-only, so no
//            subdir.mk changes are needed.
// 中文：【纪律】由宏 FM_ENABLE_THROUGH_DIAG 完全门控。未定义时所有宏展开为
//            ((void)0)，无代码、无数据、无运行时开销，行为与基线一致。
//            仅头文件实现，无需修改 subdir.mk。
//
// 【Output】Every 300 generate() invocations, one line to stderr AND appended
//            to ./through_diag_<unum>.txt (player's working directory).
//            On a process's first flush a FM_TD_START banner (epoch seconds)
//            is written, so multi-match batches can be split by banner.
// 中文：【输出】每 300 次 generate() 调用，向 stderr 输出一行，并追加写入
//            球员工作目录下的 through_diag_<unum>.txt。进程首次落盘前先写
//            FM_TD_START 横幅（含纪元秒），多场比赛可按横幅切分。
//
// 【Fields】
//   inv     generate() 调用总次数
//   uniq    出现过调用的不同周期数（去重）
//   g1..g4  四道守卫各自否决次数（链首 / PlayOn / 持球者 / x≥−7.9）
//   samp    进入采样循环的接球点总数（每次通过守卫后采样 3 点）
//   nrecv   25m 半径内找不到接应队友而放弃的采样点数
//   lane    SimplePassChecker 判线路被封而放弃的采样点数
//   racechk 到达竞速过滤的采样点数
//   race    竞速过滤否决数（对手估算 + 1.0 早于球到）
//   mb*     竞速否决按安全余量分桶：mb12=[1,2) mb25=[2,5) mb510=[5,10)
//           mb10p=[10,∞)；余量=球到达周期−对手到达估算，越大说明
//           对手赢得越轻松（若大量落在高桶，说明过滤在砍明显慢的球，
//           问题更可能在更上游的目标点选择）
//   acc     通过全部过滤、进入结果集的候选数
//   acccyc  有至少一个候选被接受的不同周期数
//   dlx     防线 x 估算均值（仅统计通过四道守卫的调用）
//   graw    S9-3：空档候选原始点数（含未过净空）
//   gok     S9-3：通过 5m 净空筛选的点数
//   drl/dbl S9-3：对决判据两类否决（跑动者到不了 / 球比人晚太多）
//   sel     S9-4：最优链首动作是 Pass 且目标点命中本轮被接受接球点的次数
//           （选择层探针——acc 高而 sel≈0 说明瓶颈在链搜索的价值比较，
//             sel≈acc 而执行仍低说明瓶颈在执行/被断，需收紧对决估算）
//   selcyc  有至少一次命中的不同周期数
// ============================================================

#ifndef FM_THROUGH_DIAG_H
#define FM_THROUGH_DIAG_H

#include <cstdio>
#include <ctime>
#include <vector>
#include <rcsc/geom/vector_2d.h>

namespace fm {

#ifdef FM_ENABLE_THROUGH_DIAG

/*-------------------------------------------------------------------*/
/*!
  \brief Funnel counters for ActGen_ThroughPass. Singleton.
  中文：直塞生成漏斗计数器（单例）。
*/
class ThroughDiag {
private:

    //! flush 间隔（generate() 调用次数计）
    static const int FLUSH_INTERVAL = 300;

    bool      M_started;          //!< 本进程是否已写过 START 横幅
    int       M_last_seen_cycle;  //!< 上次出现调用的周期（去重用）
    int       M_last_accept_cycle;//!< 上次有候选被接受的周期（去重用）
    int       M_flush_countdown;  //!< 距下次落盘剩余调用数

    long long M_invocations;
    long long M_unique_cycles;
    long long M_guard_reject[4];
    long long M_samples;
    long long M_no_receiver;
    long long M_lane_blocked;
    long long M_race_checked;
    long long M_race_rejected;
    long long M_accepted;
    long long M_accept_cycles;
    long long M_margin_bucket[4]; //!< [1,2) [2,5) [5,10) [10,∞)
    double    M_dlx_sum;
    long long M_dlx_count;
    long long M_gap_raw;        //!< S9-3: gap candidate points generated
    long long M_gap_ok;         //!< S9-3: candidates clearing 5 m clearance
    long long M_duel_recv_lost; //!< S9-3: duel lost (runner slower than chaser)
    long long M_duel_ball_late; //!< S9-3: ball flight mismatches runner arrival
    long long M_selected;       //!< S9-4: best chain's first action hits a pending through point
    long long M_selected_cycles;//!< S9-4: unique cycles with at least one hit
    int       M_last_sel_cycle; //!< dedup stamp for selection hits

    std::vector< rcsc::Vector2D > M_pending; //!< accepted receive points of the current cycle
    int       M_pending_cycle;  //!< cycle stamp of M_pending (cleared on change)

    /*!
      \brief private constructor (singleton)
      中文：私有构造（单例）。
    */
    ThroughDiag()
        : M_started( false ),
          M_last_seen_cycle( -1 ),
          M_last_accept_cycle( -1 ),
          M_flush_countdown( FLUSH_INTERVAL ),
          M_invocations( 0 ),
          M_unique_cycles( 0 ),
          M_samples( 0 ),
          M_no_receiver( 0 ),
          M_lane_blocked( 0 ),
          M_race_checked( 0 ),
          M_race_rejected( 0 ),
          M_accepted( 0 ),
          M_accept_cycles( 0 ),
          M_dlx_sum( 0.0 ),
          M_dlx_count( 0 ),
          M_gap_raw( 0 ),
          M_gap_ok( 0 ),
          M_duel_recv_lost( 0 ),
          M_duel_ball_late( 0 ),
          M_selected( 0 ),
          M_selected_cycles( 0 ),
          M_last_sel_cycle( -1 ),
          M_pending_cycle( -1 )
    {
        for ( int i = 0; i < 4; ++i ) M_guard_reject[i] = 0;
        for ( int i = 0; i < 4; ++i ) M_margin_bucket[i] = 0;
    }

    /*!
      \brief append one cumulative-funnel line to file + stderr
      中文：把一行累计漏斗追加写入文件并输出到 stderr。
    */
    void
    writeLine( int unum,
               int cycle )
    {
        char path[64];
        std::snprintf( path, sizeof( path ), "through_diag_%d.txt", unum );

        char buf[512];
        std::snprintf( buf, sizeof( buf ),
                       "FM_TD u=%d cyc=%d"
                       " inv=%lld uniq=%lld"
                       " g1=%lld g2=%lld g3=%lld g4=%lld"
                       " samp=%lld nrecv=%lld lane=%lld"
                       " racechk=%lld race=%lld"
                       " acc=%lld acccyc=%lld"
                       " mb12=%lld mb25=%lld mb510=%lld mb10p=%lld"
                       " dlx=%.1f"
                       " graw=%lld gok=%lld drl=%lld dbl=%lld"
                       " sel=%lld selcyc=%lld\n",
                       unum, cycle,
                       M_invocations, M_unique_cycles,
                       M_guard_reject[0], M_guard_reject[1],
                       M_guard_reject[2], M_guard_reject[3],
                       M_samples, M_no_receiver, M_lane_blocked,
                       M_race_checked, M_race_rejected,
                       M_accepted, M_accept_cycles,
                       M_margin_bucket[0], M_margin_bucket[1],
                       M_margin_bucket[2], M_margin_bucket[3],
                       ( M_dlx_count > 0
                         ? M_dlx_sum / static_cast< double >( M_dlx_count )
                         : 0.0 ),
                       M_gap_raw, M_gap_ok,
                       M_duel_recv_lost, M_duel_ball_late,
                       M_selected, M_selected_cycles );

        if ( std::FILE * fp = std::fopen( path, "a" ) )
        {
            std::fputs( buf, fp );
            std::fclose( fp );
        }

        std::fputs( buf, stderr );
    }

public:

    /*!
      \brief singleton accessor
      中文：单例访问。
    */
    static
    ThroughDiag &
    instance()
    {
        static ThroughDiag s_instance;
        return s_instance;
    }

    /*!
      \brief called at the very top of generate()
      中文：generate() 最顶端调用：计一次调用，并对周期去重。
    */
    void
    begin( int cycle )
    {
        ++M_invocations;
        if ( cycle != M_last_seen_cycle )
        {
            ++M_unique_cycles;
            M_last_seen_cycle = cycle;
        }
        // S9-4：generate() 会被同一周期的多次链展开反复调用，
        // 只在周期变化时清空登记点，保证同一周期内所有被接受的接球点都保留。
        // 中文：S9-4 clear the pending registry only when the cycle advances.
        if ( cycle != M_pending_cycle )
        {
            M_pending.clear();
            M_pending_cycle = cycle;
        }
    }

    /*!
      \brief guard index (1..4) rejected the call
      中文：第 idx 道守卫（1..4）否决了本次调用。
    */
    void
    guardReject( int idx )
    {
        if ( idx >= 1 && idx <= 4 )
        {
            ++M_guard_reject[idx - 1];
        }
    }

    /*!
      \brief accumulate defense line estimate (guards all passed)
      中文：累计防线 x 估算（仅统计通过四道守卫的调用）。
    */
    void
    defenseLineX( double x )
    {
        M_dlx_sum += x;
        ++M_dlx_count;
    }

    //! one receive point enters the sampling loop
    //中文：一个接球点进入采样循环。
    void sample() { ++M_samples; }

    //! no valid teammate within 25 m of the receive point
    //中文：接球点 25m 半径内无有效队友。
    void noReceiver() { ++M_no_receiver; }

    //! SimplePassChecker rejected the lane
    //中文：SimplePassChecker 判定传球线路被封。
    void laneBlocked() { ++M_lane_blocked; }

    //! candidate reached the temporal race filter
    //中文：候选到达竞速过滤阶段。
    void raceChecked() { ++M_race_checked; }

    /*!
      \brief race filter rejected; margin = ball travel cycles - opp estimate
      中文：竞速过滤否决；余量 = 球到达周期 − 对手到达估算。
    */
    void
    raceRejected( double margin )
    {
        ++M_race_rejected;
        const int b = ( margin < 2.0 ) ? 0
            : ( margin < 5.0 ) ? 1
            : ( margin < 10.0 ) ? 2
            : 3;
        ++M_margin_bucket[b];
    }

    //! S9-3: gap candidates generated / cleared (once per generate() call)
    //中文：S9-3：空档候选生成数 / 通过 5m 净空数（每次 generate 计一次）。
    void gapRaw( int n ) { M_gap_raw += n; }
    void gapOk( int n )  { M_gap_ok  += n; }

    //! S9-3 duel losses; both also count into the generic race-reject total
    //中文：S9-3 对决失败两类；同时计入通用竞速否决总数。
    void duelRecvLost() { ++M_race_rejected; ++M_duel_recv_lost; }
    void duelBallLate() { ++M_race_rejected; ++M_duel_ball_late; }

    /*!
      \brief candidate accepted into the result set
      中文：候选通过全部过滤，进入结果集。
    */
    void
    accepted( int cycle )
    {
        ++M_accepted;
        if ( cycle != M_last_accept_cycle )
        {
            ++M_accept_cycles;
            M_last_accept_cycle = cycle;
        }
    }

    //! S9-4: register an accepted candidate's receive point for this cycle
    //中文：S9-4：登记本轮被接受候选的接球点，供链搜索结束后比对。
    void
    pendingPoint( const rcsc::Vector2D & p )
    {
        M_pending.push_back( p );
    }

    /*!
      \brief S9-4 selection probe: called once per calculateResult() with the
             best chain's first action target; counts a hit when the action is
             a Pass whose target point coincides with a pending receive point.
      中文：S9-4 选择层探针：calculateResult() 结束后用最优链首动作调用一次；
             首动作是 Pass 且目标点与登记接球点重合（<1m）则计一次命中。
    */
    void
    noteBestChain( const rcsc::Vector2D & pt,
                   bool is_pass,
                   int cycle )
    {
        if ( ! is_pass
             || cycle != M_pending_cycle
             || M_pending.empty() )
        {
            return;
        }

        for ( std::size_t i = 0; i < M_pending.size(); ++i )
        {
            if ( M_pending[i].dist2( pt ) < 1.0 )
            {
                ++M_selected;
                if ( cycle != M_last_sel_cycle )
                {
                    ++M_selected_cycles;
                    M_last_sel_cycle = cycle;
                }
                break;
            }
        }
    }

    /*!
      \brief periodic flush (countdown by generate() invocations)
      中文：定期落盘（按 generate() 调用次数倒数）。首次落盘前写横幅。
    */
    void
    maybeFlush( int unum,
                int cycle )
    {
        if ( --M_flush_countdown > 0 )
        {
            return;
        }
        M_flush_countdown = FLUSH_INTERVAL;

        if ( ! M_started )
        {
            M_started = true;
            char path[64];
            std::snprintf( path, sizeof( path ), "through_diag_%d.txt", unum );
            if ( std::FILE * fp = std::fopen( path, "a" ) )
            {
                std::fprintf( fp, "FM_TD_START epoch=%ld unum=%d\n",
                              static_cast< long >( std::time( 0 ) ), unum );
                std::fclose( fp );
            }
        }

        writeLine( unum, cycle );
    }

};

#endif // FM_ENABLE_THROUGH_DIAG

} // end of namespace fm

// ---- macro gate ----------------------------------------------
// 中文：宏门控。关闭时全部展开为 ((void)0)，实参整体消失（均为纯表达式，
//       无副作用），编译产物与基线二进制等价。
#ifdef FM_ENABLE_THROUGH_DIAG

#define FM_TD_BEGIN(cyc)              fm::ThroughDiag::instance().begin((cyc))
#define FM_TD_GUARD(idx)              fm::ThroughDiag::instance().guardReject((idx))
#define FM_TD_DEFENSE_LINE(x)         fm::ThroughDiag::instance().defenseLineX((x))
#define FM_TD_SAMPLE()                fm::ThroughDiag::instance().sample()
#define FM_TD_NO_RECEIVER()           fm::ThroughDiag::instance().noReceiver()
#define FM_TD_LANE_BLOCKED()          fm::ThroughDiag::instance().laneBlocked()
#define FM_TD_RACE_CHECKED()          fm::ThroughDiag::instance().raceChecked()
#define FM_TD_RACE_REJECTED(margin)   fm::ThroughDiag::instance().raceRejected((margin))
#define FM_TD_ACCEPTED(cyc)           fm::ThroughDiag::instance().accepted((cyc))
#define FM_TD_MAYBE_FLUSH(unum, cyc)  fm::ThroughDiag::instance().maybeFlush((unum), (cyc))
#define FM_TD_GAP_RAW(n)              fm::ThroughDiag::instance().gapRaw((n))
#define FM_TD_GAP_OK(n)               fm::ThroughDiag::instance().gapOk((n))
#define FM_TD_DUEL_RECV_LOST()        fm::ThroughDiag::instance().duelRecvLost()
#define FM_TD_DUEL_BALL_LATE()        fm::ThroughDiag::instance().duelBallLate()
#define FM_TD_PENDING(pt)             fm::ThroughDiag::instance().pendingPoint((pt))
#define FM_TD_NOTE_BEST_CHAIN(pt, ispass, cyc) \
                                      fm::ThroughDiag::instance().noteBestChain((pt), (ispass), (cyc))

#else

#define FM_TD_BEGIN(cyc)              ((void)0)
#define FM_TD_GUARD(idx)              ((void)0)
#define FM_TD_DEFENSE_LINE(x)         ((void)0)
#define FM_TD_SAMPLE()                ((void)0)
#define FM_TD_NO_RECEIVER()           ((void)0)
#define FM_TD_LANE_BLOCKED()          ((void)0)
#define FM_TD_RACE_CHECKED()          ((void)0)
#define FM_TD_RACE_REJECTED(margin)   ((void)0)
#define FM_TD_ACCEPTED(cyc)           ((void)0)
#define FM_TD_MAYBE_FLUSH(unum, cyc)  ((void)0)
#define FM_TD_GAP_RAW(n)              ((void)0)
#define FM_TD_GAP_OK(n)               ((void)0)
#define FM_TD_DUEL_RECV_LOST()        ((void)0)
#define FM_TD_DUEL_BALL_LATE()        ((void)0)
#define FM_TD_PENDING(pt)             ((void)0)
#define FM_TD_NOTE_BEST_CHAIN(pt, ispass, cyc)  ((void)0)

#endif

#endif // FM_THROUGH_DIAG_H
