// -*-c++-*-

/*!
  \file fm_params.h
  \brief FM数据库衍生的位置参数配置头文件

  本文件包含从FM（Football Manager）数据库分析得出的位置特定参数。
  参数来源：34,644名球员的属性数据，按位置分组统计后归一化映射到RoboCup参数范围。

  参数分类：
  1. 铲球概率（tackle prob）: 基于FM侵略性(Aggression)属性
  2. 体力分层（dash power tiers）: 基于FM耐力(Stamina)+工作投入(Work Rate)复合评分
  3. 镇定系数（composure）: 基于FM镇定(Composure)属性
  4. 决断系数（decision）: 基于FM决断(Decisions)属性
  5. 团队系数（teamwork）: 基于FM团队合作(Teamwork)属性
*/

#ifndef FM_PARAMS_H
#define FM_PARAMS_H

#include <rcsc/common/server_param.h>

namespace fm {

    /*!
      \brief 位置类别枚举
    */
    enum PosCategory {
        POS_GK  = 0,
        POS_CB  = 1,
        POS_SB  = 2,
        POS_DM  = 3,
        POS_OH  = 4,
        POS_SF  = 5,
        POS_CF  = 6
    };

    /*!
      \brief 将球员号码映射为位置类别 (PosCategory).

      统一 4-2-3-1 阵型的角色划分, 消除各模块中重复的
      `unum→pos_cat` 硬编码分支 (stamina_manager / receiver_intelligence
      / tactical_context 各有一份, 易在改阵型时漏改).
      映射: 1→GK, ≤3→CB, ≤5→SB, ==6→DM, ≤8→OH, ≤10→SF, else→CF.
    */
    inline PosCategory posCategory( const int unum )
    {
        if ( unum == 1 )  return POS_GK;
        if ( unum <= 3 )  return POS_CB;
        if ( unum <= 5 )  return POS_SB;
        if ( unum == 6 )  return POS_DM;
        if ( unum <= 8 )  return POS_OH;
        if ( unum <= 10 ) return POS_SF;
        return POS_CF;
    }

    /*!
      \brief 铲球概率阈值（基于FM侵略性属性）
      映射范围: [0.25, 0.85]
      越高越愿意铲球，越低越保守

      FM数据:
        CB: 12.52 → 0.85（最高，防守核心）
        DM: 12.22 → 0.79
        SB: 11.76 → 0.69
        OH: 11.09 → 0.55
        CF: 10.80 → 0.49
        SF: 介于OH和CF之间 → 0.52
        GK: 9.68 → 0.25（门将特殊处理）
    */
    inline double tackleProb( const int pos_cat )
    {
        static const double T[7] = {
            /* 0:GK */ 0.25,
            /* 1:CB */ 0.85,
            /* 2:SB */ 0.69,
            /* 3:DM */ 0.79,
            /* 4:OH */ 0.55,
            /* 5:SF */ 0.52,
            /* 6:CF */ 0.49,
        };
        if ( pos_cat < 0 || pos_cat > 6 ) return 0.5;
        return T[pos_cat];
    }

    /*!
      \brief 体力分层dash power（基于FM耐力复合评分）

      根据比赛cycle数分3档:
        tier1: 0-2000 cycle（高体力期）
        tier2: 2000-4000 cycle（中体力期）
        tier3: 4000+ cycle（低体力期）

      FM耐力复合排名:
        DM: 12.18 → 90%/80%/70%（最高耐力，全场跑动）
        SB: 12.05 → 89%/79%/68%
        OH: 11.73 → 86%/75%/64%
        CB: 11.63 → 85%/74%/63%
        CF: 11.63 → 85%/74%/63%
        SF: 介于OH和CF → 86%/75%/64%
        GK: 9.06 → 60%/45%/30%（门将不需要大量跑动）

      【审计状态 2026-08-05】闲置（0 调用点），按"只增不删"资源政策保留。
      复用候选：StaminaManager 的 dash power 分层。
      未接线原因：与 stamina_manager 既有 getMatchPhaseMultiplier() 及
      分阶段渐进调参机制功能重叠，强行接线会双重叠加体力模型，
      危及 26.7.20 基线。
    */
    inline double dashPowerTier( const int pos_cat, const int cycle )
    {
        // 3-tier cycle thresholds
        // 中文：3档cycle阈值
        // 0-2000: high stamina, 2000-4000: medium stamina, 4000+: low stamina
        // 中文：0-2000: 高体力, 2000-4000: 中体力, 4000+: 低体力
        static const double T[7][3] = {
            // tier1  tier2  tier3
            { 0.60,  0.45,  0.30 },  // 0:GK
            { 0.85,  0.74,  0.63 },  // 1:CB
            { 0.89,  0.79,  0.68 },  // 2:SB
            { 0.90,  0.80,  0.70 },  // 3:DM
            { 0.86,  0.75,  0.64 },  // 4:OH
            { 0.86,  0.75,  0.64 },  // 5:SF
            { 0.85,  0.74,  0.63 },  // 6:CF
        };
        if ( pos_cat < 0 || pos_cat > 6 ) return 0.7;

        int tier;
        if ( cycle < 2000 ) tier = 0;
        else if ( cycle < 4000 ) tier = 1;
        else tier = 2;

        return T[pos_cat][tier];
    }

    /*!
      \brief 基于当前体力比率的dash power（备选方案）

      如果不想用cycle-based，可以用stamina-based分层:
        stamina > 0.8: tier1
        stamina > 0.5: tier2
        stamina <= 0.5: tier3

      【审计状态 2026-08-05】闲置（0 调用点），按"只增不删"资源政策保留。
      定位：dashPowerTier 的体力比率备选方案（同一数据表）。
      未接线原因：同 dashPowerTier——与 stamina_manager 既有机制功能重叠，
      接线会双重叠加体力模型。
    */
    inline double dashPowerByStamina( const int pos_cat, const double stamina_rate )
    {
        static const double T[7][3] = {
            { 0.60,  0.45,  0.30 },  // 0:GK
            { 0.85,  0.74,  0.63 },  // 1:CB
            { 0.89,  0.79,  0.68 },  // 2:SB
            { 0.90,  0.80,  0.70 },  // 3:DM
            { 0.86,  0.75,  0.64 },  // 4:OH
            { 0.86,  0.75,  0.64 },  // 5:SF
            { 0.85,  0.74,  0.63 },  // 6:CF
        };
        if ( pos_cat < 0 || pos_cat > 6 ) return 0.7;

        int tier;
        if ( stamina_rate > 0.8 ) tier = 0;
        else if ( stamina_rate > 0.5 ) tier = 1;
        else tier = 2;

        return T[pos_cat][tier];
    }

    /*!
      \brief 镇定系数（基于FM镇定属性）
      映射范围: [0.70, 1.00]
      1.00 = 高压下完全不慌，0.70 = 高压下30%精度损失

      FM数据:
        DM: 11.39 → 1.000（全场最冷静）
        CF: 11.14 → 0.924
        OH: 11.10 → 0.913
        CB: 10.88 → 0.846
        SB: 10.76 → 0.808
        SF: 介于OH和CB → 0.877
        GK: 10.40 → 0.700
    */
    inline double composureFactor( const int pos_cat )
    {
        static const double C[7] = {
            /* 0:GK */ 0.700,
            /* 1:CB */ 0.846,
            /* 2:SB */ 0.808,
            /* 3:DM */ 1.000,
            /* 4:OH */ 0.913,
            /* 5:SF */ 0.877,
            /* 6:CF */ 0.924,
        };
        if ( pos_cat < 0 || pos_cat > 6 ) return 0.8;
        return C[pos_cat];
    }

    /*!
      \brief 决断系数（基于FM决断属性）
      映射范围: [0.60, 1.00]
      1.00 = 总是做最优选择，0.60 = 40%概率做出次优选择

      FM数据:
        DM: 11.81 → 1.000（中场指挥官）
        GK: 11.52 → 0.868
        CB: 11.51 → 0.861
        OH: 11.32 → 0.778
        SB: 11.19 → 0.717
        SF: 介于SB和CF → 0.658
        CF: 10.93 → 0.600（进攻手允许更多冒险选择）
    */
    inline double decisionFactor( const int pos_cat )
    {
        static const double D[7] = {
            /* 0:GK */ 0.868,
            /* 1:CB */ 0.861,
            /* 2:SB */ 0.717,
            /* 3:DM */ 1.000,
            /* 4:OH */ 0.778,
            /* 5:SF */ 0.658,
            /* 6:CF */ 0.600,
        };
        if ( pos_cat < 0 || pos_cat > 6 ) return 0.8;
        return D[pos_cat];
    }

    /*!
      \brief 团队系数/传球偏好（基于FM团队合作属性）
      映射范围: [0.40, 0.90]
      0.90 = 极度倾向传球配合，0.40 = 倾向个人突破

      FM数据:
        DM: 12.92 → 0.900（全队最高，组织核心）
        SB: 12.28 → 0.739
        CB: 12.15 → 0.705
        OH: 11.94 → 0.653
        SF: 介于OH和CF → 0.531
        CF: 10.97 → 0.410（前锋更独）
        GK: 10.93 → 0.400

      【审计状态 2026-08-05】闲置（0 调用点），按"只增不删"资源政策保留。
      复用候选：chain_action 评估器中的传球/盘带选择偏置。
      未接线原因：场域评估器权重已按基线调优（eval 权重渐进 2→3→4 的
      教训），引入新偏置需先跑完整 10 场回归，暂不接线。
    */
    inline double teamworkFactor( const int pos_cat )
    {
        static const double W[7] = {
            /* 0:GK */ 0.400,
            /* 1:CB */ 0.705,
            /* 2:SB */ 0.739,
            /* 3:DM */ 0.900,
            /* 4:OH */ 0.653,
            /* 5:SF */ 0.531,
            /* 6:CF */ 0.410,
        };
        if ( pos_cat < 0 || pos_cat > 6 ) return 0.6;
        return W[pos_cat];
    }

    /*!
      \brief 防守失误率（基于FM集中力属性，取反）
      映射范围: [0.02, 0.15]
      0.02 = 极少失误，0.15 = 经常失误

      FM数据:
        CB: 11.27 → 0.020（最专注）
        DM: 11.27 → 0.020
        GK: 11.21 → 0.027
        SB: 10.91 → 0.064
        OH: 10.56 → 0.106
        SF: 介于OH和CF → 0.128
        CF: 10.19 → 0.150（最不专注防守）

      【审计状态 2026-08-05】闲置（0 调用点），按"只增不删"资源政策保留。
      未接线原因：语义失配——铲球/踢球成败由服务器判定，agent 侧不存在
      可注入"失误率"的决策点，当前架构内无安全消费端。
    */
    inline double errorRate( const int pos_cat )
    {
        static const double E[7] = {
            /* 0:GK */ 0.027,
            /* 1:CB */ 0.020,
            /* 2:SB */ 0.064,
            /* 3:DM */ 0.020,
            /* 4:OH */ 0.106,
            /* 5:SF */ 0.128,
            /* 6:CF */ 0.150,
        };
        if ( pos_cat < 0 || pos_cat > 6 ) return 0.05;
        return E[pos_cat];
    }

    // ================================================================
    // --- Goalkeeper distribution strategy ---
    // 中文：─── 门将发球策略 ───
    // ================================================================

    /*!
      \brief 门将短传倾向（基于FM踢球/传球属性）

      映射范围: [0.30, 0.70]
      高值 = 门将更倾向短传给后卫而非盲目大脚清球
      低值 = 门将更保守，优先安全清球

      FM数据:
        GK kicking 一般在 9-13 之间

      【审计状态 2026-08-05】闲置（0 调用点），按"只增不删"资源政策保留。
      复用候选：role_goalie.cpp doKick 与 bhv_goalie_free_kick.cpp doKick
      的短传决策阈值（现为 0.3）。
      未接线原因：语义失配——那两处 0.3 是"接球点质量评分阈值"
      （(max_dist-dist)/max_dist），并非概率；若以 0.55 替换会大幅收窄
      GK 短传接受范围，属 P0 位置高风险行为变更，暂缓待独立回归批次。
    */
    inline double gkShortPassProb()
    {
        // GK prefers short pass ~55% of the time (moderate distribution)
        // 中文：门将约 55% 的时间偏好短传（适度分配）
        return 0.55;
    }

    /*!
      \brief 门将领先时拖延系数

      领先时门将接球后的等待回合乘数
      >1.0 = 更多等待，拖延比赛时间

      【审计状态 2026-08-05】闲置（0 调用点），标记为"冲突封存"。
      未接线原因：与 bhv_goalie_free_kick.cpp 的坠球安全修复（扑球后
      立刻开球、"绝不长时间持球"，见该文件 v-修复·根因 注释块）
      架构性冲突——接线会复现已修复的服务器自动坠球 bug。
      按"只增不删"政策保留为 FM 数据存档，不设消费端。
    */
    inline double gkTimeWastingMultiplier( const int goal_diff )
    {
        if ( goal_diff >= 2 ) return 1.5;
        // Large lead: clearly stall
        // 中文：大比分领先：明显拖延
        if ( goal_diff == 1 ) return 1.2;
        // 1-goal lead: slight time-wasting
        // 中文：1球领先：轻度拖延
        return 1.0;
        // Draw or behind: no stalling
        // 中文：平局或落后：不拖延
    }

    /*!
      \brief 门将长传目标距离（基于比赛阶段）

      落后时传得更远（冒险），领先时传得更短（保守）

      【审计状态 2026-08-05】闲置（0 调用点），按"只增不删"资源政策保留。
      复用候选：role_goalie.cpp 边路清球的 30m 距离窗口（dist > 30.0）。
      未接线原因：语义失配（比分驱动的长传距离 vs 边路清球距离窗口过滤）；
      且其比分/cycle 依赖的动态调整属于 7.21 退化根因的"动态自适应"机制族，
      未经独立回归不得接入 GK 决策。
    */
    inline double gkLongPassDistance( const int goal_diff, const int cycle )
    {
        if ( goal_diff <= -1 ) return 45.0;
        // behind: full-power long pass
        // 中文：落后：全力长传
        if ( cycle > 5000 && goal_diff == 0 ) return 38.0;
        // Late-game draw: moderate risk-taking
        // 中文：比赛末段平局：适度冒险
        return 30.0;
        // Default/leading: conservative.
        // 中文：默认/领先：保守
    }

    // ================================================================
    // stamina management — tactical-role thresholds (StaminaManager ref)
    // 中文：─── 体力管理 — 战术角色阈值 (StaminaManager 引用) ───
    // ================================================================

    /*!
      \brief 战术角色体力阈值: 该角色需要多少体力率才能执行
      被 StaminaManager::canExecuteRole() 调用，
      同时叠加位置画像的 role_threshold_offset。
    */
    inline double roleStaminaThreshold( const int pos_cat,
                                        const int tactical_role )
    {
        // Base threshold
        // 中文：基础阈值
        const double base = 0.25;
        ( void ) pos_cat; // 位置画像通过 role_threshold_offset 叠加，此处暂不直接使用
        // 中文：位置画像通过 role_threshold_offset 叠加，此处暂不直接使用

        switch ( tactical_role )
        {
        // Correct TacticalRole enum: CHASER=1, PRESSER=2, COVER=3,
        // HOLD=4, SUPPORT=5, RUNNER=6, OVERLAP=7, FINISH=8, MARK=9
        case 1:  return base + 0.22;  // BALL_CHASER → ~0.47
        case 2:  return base + 0.14;  // PRESSER → ~0.39
        case 3:  return base + 0.06;  // COVER → ~0.31
        case 4:  return 0.0;          // HOLD_POSITION → no limit
        case 5:  return base + 0.04;  // SUPPORT → ~0.29
        case 6:  return base + 0.18;  // RUNNER → ~0.43
        case 7:  return base + 0.12;  // OVERLAP → ~0.37
        case 8:  return base + 0.10;  // FINISH → ~0.35
        case 9:  return base + 0.08;  // MARK → ~0.33
        default: return 0.0;
        }
    }

}
// namespace fm
// 中文：fm 命名空间

#endif // FM_PARAMS_H
