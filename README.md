<p align="center">
  <strong>Plone</strong><br>
  RoboCup 2D Simulation League 球队<br>
  基于 agent2d/HELIOS 二次开发 · 目标：能赢球的球队
</p>

---

## 目录

- [球队简介](#球队简介)
- [谱系与技术底座](#谱系与技术底座)
- [战术体系](#战术体系)
- [支撑系统](#支撑系统)
- [当前状态](#当前状态)
- [构建与运行](#构建与运行)
- [回归测试与日志分析](#回归测试与日志分析)
- [路线图](#路线图)
- [English Overview](#english-overview)

---

## 球队简介

Plone 是一支参加 RoboCup 2D 仿真联赛的球队。11 名球员智能体与 1 名教练在部分可观测、实时对抗的环境里自主协作：每个 100ms 周期，每名球员依据**本地**感知独立决策，只能通过有限的音频通道与队友协调——没有全局指挥者。

我们的路线是务实的：**以日志实证驱动迭代**。每一批改动都经过"修复 → 10 场回归 → KPI 对比 → 保留或回退"的闭环，不凭感觉调参。

**阵型**：4-2-3-1（Delaunay 三角剖分插值，115 球位采样；三套主态势 normal/defense/offense + 定位球阵型，位于 `data/formations-dt/`）。

```
          11(CF)
    9(SF)      10(SF)
  7(OH)  6(DM)  8(OH)
4(SB) 2(CB)  3(CB)  5(SB)
          1(GK)
```

## 谱系与技术底座

```
agent2d (HELIOS, Hidehisa Akiyama)
  └─ CYRUS 系动作链分支（strict-check 传球/射门生成器）
       └─ 战术角色层（TacticalContext 九角色）
            └─ Plone（本队）：体力/对手建模/接球智能/定位球/回归工具链
```

- **rcsc 引擎库**（仓库内含全量源码）：几何（Delaunay/Voronoi）、动作原语（`Body_SmartKick` 多步踢等）、感知建模、通信编解码。
- **动作链决策**：最佳优先搜索 + 整链评估，射门经严格校验生成器选路线。
- **架构铁律**：严格去中心化——只用本地 `WorldModel`（`wm.`），禁止 `WorldModel::i()` 等全知接口。

## 战术体系

**动态战术角色（TacticalContext，去中心化）**：每名球员每周期独立评估自己应扮演的角色，经"体力检查 → 球区修正 → 防守回收 → 并发上限 → 磁滞"后处理管道输出九种角色之一：

BALL_CHASER（追球）/ PRESSER（逼抢）/ COVER（补位）/ HOLD_POSITION（守位）/ SUPPORT（接应）/ RUNNER（前插）/ OVERLAP（套边）/ FINISH（终结）/ MARK（盯人）

并发上限（如 FINISH≤2、PRESSER≤3）用"低 unum 优先"做确定性 tie-break，保证全队收敛；磁滞过滤防角色抖动。

**防守**：CB/SB/DM 统一防线公式（stopper/sweeper 差异保留）；禁区危急时盯防半径扩大且门线跑位者必盯；攻防三阵型切换（带 5 周期磁滞）；丢球后反抢（counter-press）机制。

**进攻**：持球遇 2m 内逼抢强制出球（PRESSURE_ESCAPE，防原地被断）；前压的 CF/SF/RUNNER 三位一体；直塞生成器（actgen_through_pass）；接球智能（卡位防截 + 快球早拦截 + 预测拦截点）。

## 支撑系统

| 系统 | 说明 |
|---|---|
| 体力管理 | 双能量（有氧 stamina + 无氧 sprint_budget）、疲劳负债（三种曲线按位置）、五阶段配速；紧急冲刺按体力收敛防"后期跑不动" |
| 对手自适应 | OpponentModel（逼抢频率/防线深度画像）→ ParamEngine → 射门距离/逼抢距离/激进度三个消费端，`FM_ENABLE_OPPONENT_ADAPTATION` 宏门控，默认关闭 |
| FM 数据映射 | 34,644 名 Football Manager 球员属性 → 7 位置类参数（抢断倾向/冲刺/冷静/决策/协作/失误率） |
| 定位球 | 角球三战术择优、任意球人墙分析与绕墙、界外球前后场差异化、定位球防守盯人排序去重（按威胁分配） |
| 通信 | 轮值广播协议（球/球员/门将/越位线信息），号码置信度惩罚 |
| 比赛日志 | 教练逐周期 JSON 快照（59942 快照/10场）+ 事件检测，驱动全部分析 |

## 当前状态

**2026-08 迭代期**。已完成三轮全量代码诊断（累计修复 30+ 处 bug，每处带版本化注释可追溯），正在验证行为批次。诚实数据（对 YuShan2023，2026-08-16 十场基线）：控球 27%、持球中位 5 周期、场均失球 ~30——**距离强队尚远，但每个短板都已有对应的已提交改动等待验证**（逼抢收紧、锋线前压、遇压出球、禁区盯人、接球智能等）。

与世界强队（HELIOS/CYRUS/YuShan 级别）的差距认知明确：**执行层**（多脚踢球出球速度、解析式拦截/球权预测）与**信息层**（视觉信息价值分配、观测去噪、可学习评估器）——这两层正是路线图的主攻方向。

## 构建与运行

**环境**：Ubuntu 20.04+，g++，librcsc（仓库内含源码，可用 `Robocup2dInstall-master_19-lyn/install.sh` 一键安装）。

```bash
cd agent2d_改编
make clean && make          # 默认构建
# 对手自适应实验构建：
# make CPPFLAGS="-DFM_ENABLE_OPPONENT_ADAPTATION"
```

产物输出至 `../Agent-EXE/`：`agent_Player`（×11）、`agent_Coach`、`agent_Trainer`。

单场比赛（xterm 窗口观赛，打完自动收尾）：见 `D:/下载/FM/start_match_auto.sh`（拷入虚拟机使用）。

## 回归测试与日志分析

`tools/` 内置 VM 安全回归套件（进程组管理、断点续跑、内存门槛）：

```bash
cd tools
./run_regression.sh 1 ~/smoke_test    # 冒烟一场
./run_regression.sh 10 ~/batch_xx     # 正式批次（服务器自启自退，
                                      # .rcg/.rcl 与 match_log.json 自动归档）
# Windows 侧 KPI 对比：
python tools/compare_batches.py <旧批次> <新批次>
```

核心验收指标：持球中位周期、CF 前压位置、对手持球时最近防守者距离、失球时防守距离、快速转换失球数。

## 路线图

1. **验证当前批**（逼抢/前压/遇压出球/盯人）→ 按数据微调或单项回退
2. **出球速度**：评估器快球奖励 + 噪声复检（复用 simulateDashes）
3. **视觉信息价值规划**：激活并升级 ViewTactical
4. **结构修复**：COVER 统一防线、evaluate() 纯函数化、陈旧位置过滤
5. **可学习评估器**：传球成功率模型（日志攒够 50 场后离线训练、查表上线）
6. **对手自适应 A/B**（宏门控，已就绪）

详细方案见 `任务报告/`（诊断、规划、审计文档）。

## English Overview

Plone is a RoboCup 2D simulation league team built on the agent2d/HELIOS framework with the CYRUS-style action-chain generators. Formation 4-2-3-1 with Delaunay interpolation. Key systems: a decentralized 9-role tactical assignment layer (TacticalContext) with concurrency caps and hysteresis; a dual-energy biomimetic stamina model coupled into behavior; opponent modeling behind a compile-time macro; set-play tactics with threat-sorted defensive marking; receiver intelligence (shielding, early fast-ball interception, predicted intercept points); and a VM-safe regression toolchain (`tools/`) with automated KPI comparison driving a log-evidence-based iteration loop. The project is in active iteration (2026-08): three full diagnostic passes have fixed 30+ bugs, with behavioral batches (pressing, forward runs, pressure escape, box marking) awaiting 10-match validation against the YuShan2023 baseline.

Acknowledgments: Hidehisa AKIYAMA and the HELIOS team (agent2d/librcsc), the RoboCup 2D community (Cyrus2D, WrightEagle base, Gliders2d) whose public work informs our roadmap.

---

> 本项目基于 agent2d/HELIOS 架构二次开发。原始项目版权归 Hidehisa AKIYAMA 及贡献者所有。
> This project builds upon agent2d/HELIOS. Original copyright belongs to Hidehisa AKIYAMA and contributors.
