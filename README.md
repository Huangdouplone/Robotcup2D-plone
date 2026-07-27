<p align="center">
  <strong>Plone</strong><br>
  RoboCup 2D Simulation League<br>
  <em>多智能体协作与决策机制的研究平台</em>
</p>

---

## 目录 / Table of Contents

- [中文](#中文)
  - [项目速览](#项目速览)
  - [项目概述](#项目概述)
  - [背景与核心概念](#背景与核心概念)
  - [研究动机](#研究动机)
  - [系统总体架构](#系统总体架构)
  - [基础架构：rcsc 引擎层](#基础架构-rcsc-引擎层)
  - [技术探索方向](#技术探索方向)
    - [1. 动态战术角色分配系统](#1-动态战术角色分配系统)
    - [2. 体力建模与行为决策耦合](#2-体力建模与行为决策耦合)
    - [3. 外部数据驱动的参数映射](#3-外部数据驱动的参数映射)
    - [4. 阵型系统与空间管理](#4-阵型系统与空间管理)
    - [5. 定位球系统](#5-定位球系统)
    - [6. 赛后数据分析管线](#6-赛后数据分析管线)
  - [系统能力与研究路线](#系统能力与研究路线)
  - [术语表](#术语表)
  - [技术栈](#技术栈)
  - [项目结构](#项目结构)
  - [构建与运行](#构建与运行)
  - [贡献指南](#贡献指南)
  - [致谢](#致谢)
- [English](#english)
  - [Project Overview](#project-overview)
  - [Background & Core Concepts](#background--core-concepts)
  - [Research Motivation](#research-motivation)
  - [System Architecture](#system-architecture)
  - [Foundation: the rcsc Engine Layer](#foundation-the-rcsc-engine-layer)
  - [Technical Exploration Areas](#technical-exploration-areas)
  - [Capabilities & Research Directions](#capabilities--research-directions)
  - [Glossary](#glossary)
  - [Tech Stack](#tech-stack)
  - [Build & Run](#build--run)
  - [Contributing](#contributing)
  - [Acknowledgments](#acknowledgments)

---

## 中文

### 项目速览

> Plone 是一个基于 HELIOS agent2d 二次开发的 RoboCup 2D 仿真足球研究项目。11 名球员智能体在**部分可观测、实时对抗**的虚拟环境中自主协作，目标是深入探索多智能体系统的决策与协作机制。

**一眼看懂：**

- **底座**：HELIOS agent2d 框架 + rcsc 引擎库（几何 / 动作 / 感知 / 通信）
- **阵型**：4-2-3-1（Delaunay 三角剖分插值，115 球位样本；阵型文件位于 `data/formations-dt/`）
- **特色系统**：9 种动态战术角色、仿生双能量体力模型、FM 数据库参数映射、Voronoi 空间管理、赛后数据分析管线
- **架构铁律**：严格去中心化——每名球员仅持本地世界模型（`wm.`），不依赖任何全知全局接口
- **当前状态**：研究迭代中，尚未正式参赛；代码库已全量中英双语注释

### 项目概述

Plone 是一个面向 RoboCup 2D 仿真联赛的研究型项目，旨在通过实践探索多智能体系统在部分可观测、实时对抗环境下的协作与决策机制。项目基于 HELIOS agent2d 框架进行二次开发，当前处于研究与迭代阶段，尚未正式参赛。

项目的核心关注点并非竞赛成绩，而是通过对战术决策原理的深入理解，推动对分布式智能协作问题的研究。

**主阵型：4-2-3-1**（DelaunayTriangulation 插值，115 个球位样本）

```
          11(CF)
    9(SF)      10(SF)
  7(OH)  6(DM)  8(OH)
4(SB)  2(CB)  3(CB)  5(SB)
          1(GK)
```

**阵型数据来源：** 阵型完全由 `data/formations-dt/` 目录提供。该目录使用 DelaunayTriangulation 文本格式（`Begin Roles` / `Begin Samples`），包含 normal / defense / offense 三套主态势、before-kick-off，以及角球 / 任意球 / 界外球 / 球门球等定位球阵型。球队配置 `config_dir` 指向此目录，仓库内**不存在其它被加载的阵型目录**——切换阵型需在 `formations-dt/` 内按 DT 文本格式新增对应文件，而非引用其它目录。

### 背景与核心概念

若你初次接触 RoboCup 2D，下面几个概念有助于快速建立认知：

- **RoboCup 2D 仿真联赛**：参赛方控制 11 名"虚拟球员"在服务器（`rcssserver`）模拟的足球场上比赛。每个智能体在每个时间步（约 100ms）收到一帧感知、发出一条指令（跑 / 踢 / 转身 / 转头等），看不到完整球场。
- **agent2d / HELIOS**：本项目所基于的知名开源球队框架，提供成熟的 Action Chain 决策范式与去中心化架构。Plone 在其上做二次开发。
- **rcsc**：HELIOS 的基础引擎库（几何、动作原语、感知建模、通信等），是球队"智能"的真正来源，Plone 直接依赖它。
- **去中心化（Decentralized）**：球场上没有"总指挥"。11 名球员各自根据**本地**感知独立决策，仅靠有限的音频/消息与队友协调。这正是多智能体协作研究的核心难点与魅力。
- **部分可观测（Partial Observability）**：每名球员只能看到视野范围内的信息，无法获得全局状态——必须在不确定性中重建态势。
- **Action Chain（动作链）**：agent2d 的核心决策思想——把"下一步该做什么"建模成一段可搜索、可评估的动作序列，而非单步反应。

### 研究动机

RoboCup 2D 仿真联赛的核心技术挑战在于**部分可观测性**：每个智能体仅能感知自身视野范围内的局部信息，无法直接获取全局状态。智能体必须通过有限的通信机制与队友交换信息，在不确定性中构建对比赛态势的理解，并据此做出决策。

这一场景与无人机编队、自动驾驶车队、分布式传感器网络等现实问题具有结构同构性：每个节点仅能观测局部，但系统整体需表现出协调的集体行为。足球比赛提供了一个直觉上易于理解的实验载体，但其背后的核心问题是严格意义上的多智能体协作问题。

本项目选择 HELIOS agent2d 作为基础框架，原因在于其成熟的 Action Chain 决策体系与清晰的去中心化架构设计。在此基础上，项目围绕战术角色动态分配、体力建模、参数优化等方向展开系统性探索。

### 系统总体架构

Plone 的代码自下而上分为两层：**rcsc 引擎层**提供一切空间推理与行为原语，**策略层**在其之上做决策。每名球员智能体遵循"感知 → 本地建模 → 决策 → 执行 → 通信"的闭环，且全程去中心化。

```
┌──────────────────────────────────────────────────────────┐
│                    策略层 (Strategy Layer)                  │
│   战术角色分配 · 体力系统 · FM 参数映射 · 动作链决策          │
│   阵型空间管理 · 定位球 · 接球智能 · 门将逻辑                │
└───────────────────────────┬──────────────────────────────┘
                            │ 调用
┌───────────────────────────┴──────────────────────────────┐
│                  rcsc 引擎层 (自下而上)                     │
│   geom → action → common → coach ｜ rcg · ann · 支撑模块   │
└───────────────────────────┬──────────────────────────────┘
                            │ 运行于
┌───────────────────────────┴──────────────────────────────┐
│        rcssserver 仿真环境（11 球员 + 教练 + 训练员）        │
└──────────────────────────────────────────────────────────┘
```

单名球员智能体的闭环：
  感知(soccer_agent) → 本地 WorldModel 建模 → 策略层决策
       → action/ 执行 → 音频/消息通信（去中心化，无全局协调者）

### 基础架构：rcsc 引擎层

在策略层（战术角色、体力系统、FM 参数映射等）之下，项目依赖一套名为 **rcsc** 的基础引擎库（源自 HELIOS librcsc）。在完成 rcsc 全量源码的中文注释过程中，我们逐文件读通了这套"引擎室"，对球队的智能来源有了更具体的认知：**球队的决策能力并非凭空产生，而是建立在一个数学严谨、层次分明的基础之上。**

**rcsc 的层次结构（自下而上）：**

| 子系统 | 职责 | 注释中亲见的关键模块 |
|--------|------|----------------------|
| `geom/` 计算几何 | 一切空间推理的基石：向量、角度、线段、圆、三角、多边形、矩形、扇形，以及凸包、Delaunay 三角剖分、Voronoi 图 | `vector_2d` `angle_deg` `line_2d` `triangle_2d` `convex_hull` `delaunay_triangulation` `voronoi_diagram` |
| `action/` 动作原语 | 球员可执行的底层行为词汇：跑位、追球、带球、拦截、抢断、踢球、转头与扫描 | `body_go_to_point` `body_dribble` `body_intercept` `body_tackle_to_point` `body_smart_kick` `neck_scan_field` |
| `common/` 核心类型 | 服务器/球员/体力常量、音频编解码、日志、通信消息解析、客户端基类 | `server_param` `player_param` `player_type` `stamina_model` `audio_codec` `say_message_parser` `soccer_agent` |
| `coach/` 教练全局视图 | 持有全知世界模型的教练侧：全局视觉/听觉传感器、对手球员类型分析 | `global_world_model` `global_visual_sensor` `coach_audio_sensor` `player_type_analyzer` |
| `rcg/` 比赛日志 | 5 个版本的比赛日志读写与序列化，支撑复盘与数据分析 | `parser_v1~v5` `serializer_v1~v5` `holder` `types` |
| `ann/` 神经网络 | 内建的函数逼近/学习基底：反向传播、归一化高斯网络、径向基函数 | `bpn1` `ngnet` `rbf` |
| 支撑模块 | 网络（`net/`）、压缩（`gz/`）、计时（`time/`）、参数解析（`param/`）、训练员（`trainer/`）、监视器（`monitor/`） | `tcp_socket` `udp_socket` `gzcompressor` `timer` `cmd_line_parser` |

**由此获得的架构洞察：**

1. **几何核心即智能底座。** 上层的阵型插值（DelaunayTriangulation）、Voronoi 站位优化、协调补位，全部建立在 `geom/` 之上。没有这套几何库，任何战术都无从落地。
2. **清晰的感知—建模—决策—执行—通信链路。** 每名球员通过 `common/` 的 `soccer_agent` 感知，在本地 `WorldModel` 中建模（严格去中心化），经 `action/` 执行，并借助 `common/` 的音频/消息机制与队友通信；教练侧（`coach/`）则持有全局视图，是队伍级协调与对手建模的支点。
3. **学习与记录能力内建。** `ann/` 提供了现成的神经网络基底——可支撑后续的机器学习集成方向；`rcg/` 让每场比赛都可被完整记录与回放，直接驱动赛后数据分析管线。
4. **教练/球员的信息不对称是设计核心。** 球员仅持本地局部模型，教练持全局模型——这种不对称恰是"部分可观测多智能体问题"的真实映射，也是本项目研究动机的工程体现。

### 技术探索方向

#### 1. 动态战术角色分配系统

agent2d 原版的角色分配机制基于固定位置定义，无法根据实时比赛态势动态调整攻防倾向。本项目在其之上构建了包含 **9 种动态战术角色** 的分配与切换系统：

| 角色 | 职责描述 |
|------|----------|
| BALL_CHASER | 距球最近的外场球员，执行追球任务 |
| PRESSER | 第二接近者，对持球人实施压迫 |
| COVER | 其他防守球员，收缩防线并填补空档 |
| HOLD_POSITION | 默认角色，维持阵型结构稳定性 |
| SUPPORT | 队友持球时提供接应传球点 |
| RUNNER | 无球前插，拉扯对方防线 |
| OVERLAP | 边路球员执行套边跑位 |
| FINISH | 进入得分区域，准备完成射门 |
| MARK | 盯防特定对手，阻断其与球门之间的线路 |

**关键设计特性：**

- **去中心化计算**：每名球员独立通过自身 WorldModel 计算角色分配，不依赖全局信息，严格遵循 HELIOS 架构约束。
- **唯一声明者机制**：通过竞争式声明避免多名球员同时认领同一角色导致的聚集问题。
- **迟滞滤波器**：防止角色在帧间频繁抖动，确保行为稳定性。
- **侵略性因子**：根据比分差与比赛时间动态计算（0.0-1.0），实现防守压力的自适应调节。
- **空位检测与协调补位**：`isSlotVacant()` 检测阵型空位，`computeGapFillOffset()` 实现去中心化的协调补位。

**协作示例：** 当对手持球时，系统按距离竞争分配角色——距球最近者成为 `BALL_CHASER` 上前逼抢；次近者成为 `PRESSER` 对持球人施压；其余防守球员经 `COVER` 收缩防线，并借 `coordinatedGapFill` 的"唯一认领者"机制填补空缺区域；无球进攻球员则切换为 `SUPPORT` / `RUNNER` 提供接应与拉扯。整个过程**没有任何全局协调者**，完全依赖各智能体的本地 `WorldModel` 与竞争式声明——这正是去中心化协作的直观体现。

该系统的核心研究问题在于：在完全分布式的前提下，如何使 11 个独立智能体形成有意义的协作行为，而非简单堆叠个体策略。

#### 2. 体力建模与行为决策耦合

原版 agent2d 的体力管理仅依赖服务器下发的 stamina 值进行简单阈值判断。本项目构建了一套**双能量、多阶段、位置分化**的仿生体力模型：

**双能量系统：**

- **有氧系统**（对应服务器 stamina）：基础耐力，持续消耗与恢复。
- **无氧系统**（sprint_budget）：冲刺能力储备，每次冲刺消耗，正常节奏中恢复。

**疲劳负债机制：**

- 冲刺时累积，休息时衰减，对行为决策产生非线性影响。
- 三种疲劳曲线建模：线性（CB/GK/OH）、指数（SB/SF/CF，爆发型）、对数（DM，耐力型）。
- `getFatigueDecisionModifier()`（0.5-1.0）：疲劳状态下球员倾向于更保守的决策。

**5 个比赛阶段：**

| 阶段 | 周期 | 策略特征 |
|------|------|----------|
| OPENING | 0-1000 | 试探期，保留体力 |
| MAIN | 1000-3500 | 主攻期，正常强度 |
| MIDLATE | 3500-5000 | 中后期，根据体力调整 |
| FATIGUE | 5000-5500 | 疲劳期，主动降速 |
| ENDGAME | 5500-6000 | 终场冲刺，肾上腺素爆发 |

**7 种位置专属档案**，每种包含 26 个可调参数，覆盖模式切换阈值、冲刺功率比率、预算动态、负债曲线、阶段强度乘数等。

**特殊机制：** 主动恢复检测、肾上腺素爆发（关键时刻紧急覆盖）、第二次呼吸（重度疲劳后恢复脉冲）、FM 冷静度效率映射。

#### 3. 外部数据驱动的参数映射

本项目从 Football Manager 数据库的 **34,644 名球员属性** 中提取位置相关统计特征，归一化后映射至 RoboCup 参数范围。通过统一的 `fm::posCategory(unum)` 函数消除跨模块重复逻辑。

**7 个位置类别：** GK、CB、SB、DM、OH、SF、CF

**6 类映射参数：**

| 参数 | 对应 FM 属性 | 范围 | 最高位置 | 最低位置 |
|------|-------------|------|---------|---------|
| 抢断概率 | Aggression | 0.25-0.85 | CB: 0.85 | GK: 0.25 |
| 冲刺能力（3 档） | Stamina + Work Rate | 0.30-0.90 | DM: 0.90 | GK: 0.30 |
| 冷静度因子 | Composure | 0.70-1.00 | DM: 1.00 | GK: 0.70 |
| 决策因子 | Decisions | 0.60-1.00 | DM: 1.00 | CF: 0.60 |
| 团队协作因子 | Teamwork | 0.40-0.90 | DM: 0.90 | GK: 0.40 |
| 失误率 | Concentration（反转） | 0.02-0.15 | CB/DM: 0.02 | CF: 0.15 |

该映射使不同位置球员在抢断倾向、体力分配、传球决策、失误概率等方面表现出符合足球领域知识的差异化行为。

#### 4. 阵型系统与空间管理

**阵型系统：** 当前阵型由 `data/formations-dt/` 目录的 DelaunayTriangulation 文本格式文件统一提供（详见[项目概述](#项目概述)中的说明）。每套阵型文件含 `Begin Roles`（11 个标准角色槽：Goalie / CenterBack / SideBack / DefensiveHalf / OffensiveHalf / SideForward / CenterForward）与 `Begin Samples`（球位 + 11 人位的离散采样点）。运行时，按当前球的位置在 Delaunay 三角网中插值，平滑得出每名球员的 home position。

在 DelaunayTriangulation 插值基础上，本项目新增三层空间管理机制：

- **区域覆盖检测**（`ownZoneUncovered`）：检测本方负责区域是否存在无人覆盖状态。
- **协调补位**（`coordinatedGapFill`）：通过唯一声明者机制避免多人同时补位同一空档。
- **Voronoi 站位优化**（`VoronoiPositioning`）：基于 Voronoi 图的空间分析，优化球员分布密度，已扩展至 HOLD、SUPPORT、COVER 三种战术角色。

#### 5. 定位球系统

- **角球**：3 种战术（近门柱 / 远门柱 / 短角球），带可见性守卫（`posCount()>10`）。
- **进攻任意球**：快发、直接射门（球门距离 <25m 且人墙 ≤1）、弧线球（人墙 ≥3）。
- **界外球**：快掷 + 前场（推进 >5m，上限 35m）/ 后场（安全短传 ≤15m）。

#### 6. 赛后数据分析管线

基于 Python + SQLite 的完整赛后分析工具链：

- **逐帧数据导入**：支持 24,000+ 帧快照、500,000+ 球员位置记录。
- **控球分析**：1,000+ 控球段统计，攻防模式识别。
- **对手侦察**：阵型热力图、传球网络、射门分布。
- **事件提取**：854+ 事件自动分类（进球、射门、抢断、犯规等）。
- **输出格式**：CSV 导出、.mark 文件生成、JSON 对比报告。

### 系统能力与研究路线

**当前系统已包含的能力：**

- **战术决策**：9 种动态战术角色分配与切换、严格去中心化计算、唯一声明者防聚集、迟滞滤波、侵略性自适应。
- **体力建模**：双能量、多阶段、位置分化的仿生体力系统，并耦合至行为决策。
- **参数体系**：基于 FM 34,644 名球员属性的位置差异化参数映射（`fm::posCategory`）。
- **阵型与空间管理**：DelaunayTriangulation 阵型插值、`data/formations-dt/` 单一数据源、阵型区域覆盖检测、协调补位、Voronoi 站位优化。
- **定位球**：角球 / 任意球 / 界外球的多套战术。
- **数据分析**：Python + SQLite 赛后分析管线（逐帧导入、控球分析、对手侦察、事件提取）。
- **代码文档**：rcsc 引擎层（343 文件）与项目源码 `src/`（175 文件）全量中英双语注释。

> 说明：上述系统均已实现并集成于代码库；其中部分高级机制（如动作链评估优化、仿生体力模型）尚待通过正式比赛的实证验证，当前处于研究迭代阶段。

**主要研究方向（探索中）：**

- 防线整体协同：CB / SB / DM 同步移位机制。
- 智能门将：站位优化、出击决策、扑救反应、发球分布。
- 无球跑动系统：接应意识与空间创造。
- 对手建模：阵型识别、行为预测、动态策略调整。
- 机器学习集成：xG 模型、传球评估神经网络、强化学习探索。

### 术语表

| 术语 | 含义 |
|------|------|
| RoboCup 2D | 机器人世界杯 2D 仿真联赛；智能体在离散时间步上控制虚拟球员对抗 |
| agent2d / HELIOS | 知名开源 2D 球队框架，本项目的基础 |
| rcsc | HELIOS 的基础引擎库（几何 / 动作 / 感知 / 通信），本项目直接依赖 |
| 去中心化 | 无全局控制器，每名球员仅依据本地感知独立决策 |
| WorldModel | 球员本地维护的比赛态势模型（代码中以 `wm.` 访问） |
| 部分可观测 | 球员只能看到视野范围内的信息，无法获知全局状态 |
| Action Chain | agent2d 核心决策范式：把"做什么"建模为可搜索、可评估的动作序列 |
| Delaunay 插值 | 用三角剖分在离散阵型样本间平滑插值出任意球位的目标坐标 |
| Voronoi 图 | 按"最近者负责"划分空间，用于站位优化与区域覆盖 |

### 技术栈

| 层级 | 技术 |
|------|------|
| 核心框架 | agent2d v3.1.0 / librcsc v4.1.0 (HELIOS) |
| 编程语言 | C++11（球队逻辑）、Python 3（分析工具） |
| 构建系统 | Makefile (g++, C++11, -O -Wall -ggdb) |
| 阵型算法 | DelaunayTriangulation (115 samples)，数据源 `data/formations-dt/` |
| 数据存储 | SQLite（比赛数据）、CSV（FM 球员属性） |
| 依赖库 | Boost、zlib |
| 运行环境 | Ubuntu 20.04+（编译/比赛）、Windows（开发） |

### 项目结构

```
FM/
├── agent2d_改编/                  # 主代码库（Modified agent2d base）
│   ├── src/                       # 球队源代码（100+ 文件）
│   │   ├── chain_action/          #   Action Chain 决策系统（~35 文件）
│   │   ├── tactical_context.*     #   战术上下文引擎
│   │   ├── tactical_helpers.*      #   防线公式、辅助函数
│   │   ├── stamina_manager.*       #   生物仿生体力系统
│   │   ├── formation_coverage.*    #   阵型覆盖与 Voronoi
│   │   ├── formation_coordinator.* #   阵型空隙检测与协调
│   │   ├── voronoi_positioning.*   #   Voronoi 空间站位
│   │   ├── fm_params.h             #   FM 数据库参数映射
│   │   ├── receiver_intelligence.* #   接球智能
│   │   ├── sample_communication.*  #   球员通信系统（~2300 行）
│   │   └── role_*.cpp              #   10 种角色实现
│   ├── data/                      # 配置与阵型数据
│   │   ├── formations-dt/         #   唯一生效的阵型目录（DelaunayTriangulation 文本格式，37 个文件）
│   │   └── opponent_data/         #   对手侦察数据
│   └── rcsc/                      # librcsc 库源码
├── analysis_tools/                # 数据分析工具
│   ├── match_analyzer.py          #   比赛分析器（~43KB）
│   └── match_data.db              #   SQLite 比赛数据库（~29MB）
├── LEARNING_GUIDE.md              # 学习指南（中文）
└── Robocup2dInstall-master_19-lyn/# 环境安装工具集
```

> **阵型目录说明：** 仓库历史上曾存在一套 HELIOS 原版遗留的 JSON 格式阵型库（`data/formations/`），因其格式（`{"method":"DelaunayTriangulation"/"Static", "role":[…]}`）与当前代码加载的 DelaunayTriangulation **文本格式**（`Begin Roles` / `Begin Samples`）不兼容，且 `config_dir` 始终指向 `data/formations-dt/`，该目录从未被加载、属于死库，已于 2026-07-24 移除。当前阵型唯一来源即为 `data/formations-dt/`。如需新增阵型（如 4-3-3 / 4-4-2），应在 `formations-dt/` 内按 DT 文本格式新增对应文件，而非恢复旧 JSON 目录。

### 构建与运行

**环境要求：** Ubuntu 20.04+、g++、Boost、librcsc

> **Windows 用户说明：** 本项目编译与比赛运行需在 Linux 环境下执行。Windows 用户请通过 WSL2 或虚拟机安装 Ubuntu 20.04+ 进行编译，Windows 仅用于日常代码编辑。

```bash
# 步骤 1：安装系统依赖
sudo apt-get update
sudo apt-get install g++ make libboost-all-dev libz-dev

# 步骤 2：编译安装 librcsc
# 本项目仓库内已包含 librcsc 源码，可使用提供的安装脚本一键安装：
cd Robocup2dInstall-master_19-lyn
./install.sh    # 自动编译安装 rcssserver、librcsc、rcssmonitor 等组件

# 步骤 3：编译球队代码
cd agent2d_改编
make clean && make
```

编译产物输出至 `../Agent-EXE/`，包含三个可执行文件：`agent_Player`（场上球员 ×11）、`agent_Coach`（教练）、`agent_Trainer`（训练员）。

```bash
# 步骤 4：启动比赛
# 终端 1：启动服务器
rcssserver

# 终端 2：启动监视器
rcssmonitor

# 终端 3：启动球队
cd agent2d_改编/data
./start
# 该脚本自动启动 11 个 agent_Player 进程与 1 个 agent_Coach 进程。
# 前提条件：rcssserver 已处于运行状态。
```

**架构约束：** 严格遵循 HELIOS 去中心化架构，仅允许本地 `WorldModel`（`wm.`）访问。禁止使用 `Ball::i()`、`WorldModel::i()` 等全知视角全局接口。

### 贡献指南

欢迎 Fork 与 Pull Request。提交代码前请确保：

- 遵循去中心化架构约束——不使用 `WorldModel::i()`、`Ball::i()` 等全局接口，仅通过本地 `wm.` 访问比赛状态。
- 涉及战术逻辑的修改需附带比赛数据对比（修改前 vs 修改后）。
- 代码风格与现有 agent2d 保持一致。

### 致谢

本项目深深受益于以下开源项目与社区：

- **Hidehisa AKIYAMA** 及 HELIOS 团队——agent2d 与 librcsc 的原作者，为 RoboCup 2D 仿真联赛奠定了坚实的技术基础。
- **RoboCup 2D Simulation League 社区**——包括 Cyrus2D、Gliders2d 等优秀开源球队，其公开的技术思路为本文提供了重要的学习参考。
- **RoboCup 联合会**——创造了这一将人工智能与体育结合的独特研究平台。

对上述项目与社区的开放精神表示衷心感谢。

---

## English

### Project Overview

Plone is a research-oriented project for the RoboCup 2D Simulation League, aiming to explore multi-agent collaboration and decision-making mechanisms in partially observable, real-time adversarial environments. Built on the HELIOS agent2d framework, the project is currently in the research and iteration phase and has not yet competed formally.

The core focus is not competitive performance, but rather advancing understanding of distributed intelligent collaboration through deep comprehension of tactical decision principles.

**Primary Formation: 4-2-3-1** (DelaunayTriangulation interpolation, 115 ball-position samples)

**Formation data source:** All formations are provided by the `data/formations-dt/` directory. It uses the DelaunayTriangulation text format (`Begin Roles` / `Begin Samples`), containing three main situations (normal / defense / offense), a before-kick-off set, and set-piece formations (corner / free kick / throw-in / goal kick). The team's `config_dir` points to this directory; **there is no other loaded formation directory in the repository** — switching formations means adding a DT-format file under `formations-dt/`, not referencing another directory.

### Background & Core Concepts

If you are new to RoboCup 2D, the following concepts help build intuition quickly:

- **RoboCup 2D Simulation League**: competitors control 11 "virtual players" on a simulated pitch run by a server (`rcssserver`). Each agent receives a perception frame and issues one command (dash / kick / turn / turn-neck, etc.) per cycle (~100ms), and never sees the whole field.
- **agent2d / HELIOS**: the well-known open-source team framework this project is built upon, providing a mature Action Chain decision paradigm and a clean decentralized architecture. Plone extends it.
- **rcsc**: HELIOS's foundational engine library (geometry, action primitives, perception modeling, communication) — the true source of the team's intelligence, used directly by Plone.
- **Decentralized**: there is no "central commander" on the pitch. All 11 players decide independently from their *local* perception alone, coordinating with teammates only through limited audio/message channels. This is both the core difficulty and the appeal of multi-agent collaboration research.
- **Partial Observability**: each player sees only what is within its view cone and cannot access global state — it must reconstruct the match situation under uncertainty.
- **Action Chain**: agent2d's core decision idea — model "what to do next" as a searchable, evaluable sequence of actions rather than a single-step reaction.

### Research Motivation

The core technical challenge of the RoboCup 2D Simulation League lies in **partial observability**: each agent can only perceive local information within its field of view and cannot directly access global state. Agents must exchange information with teammates through limited communication mechanisms, construct understanding of the match situation under uncertainty, and make decisions accordingly.

This scenario is structurally isomorphic to real-world problems such as drone swarms, autonomous vehicle fleets, and distributed sensor networks: each node observes only locally, but the system as a whole must exhibit coordinated collective behavior. Football matches provide an intuitively understandable experimental vehicle, but the underlying core problem is strictly a multi-agent collaboration problem.

This project selects HELIOS agent2d as the base framework due to its mature Action Chain decision system and clear decentralized architecture design. Building upon this foundation, the project conducts systematic exploration in directions including tactical role dynamic assignment, stamina modeling, and parameter optimization.

### System Architecture

Plone's code is organized bottom-up into two layers: the **rcsc engine layer** provides all spatial reasoning and behavioral primitives, and the **strategy layer** makes decisions on top of it. Each player agent follows a "perceive → locally model → decide → act → communicate" loop, fully decentralized.

```
┌──────────────────────────────────────────────────────────┐
│                     Strategy Layer                         │
│   Role assignment · Stamina · FM mapping · Action Chain    │
│   Formation spatial mgmt · Set pieces · Receiver · Goalie   │
└───────────────────────────┬──────────────────────────────┘
                            │ uses
┌───────────────────────────┴──────────────────────────────┐
│                  rcsc Engine Layer (bottom-up)              │
│   geom → action → common → coach ｜ rcg · ann · support     │
└───────────────────────────┬──────────────────────────────┘
                            │ runs on
┌───────────────────────────┴──────────────────────────────┐
│      rcssserver sim env (11 players + coach + trainer)      │
└──────────────────────────────────────────────────────────┘
```

Single player agent loop:
  perceive (soccer_agent) → model in local WorldModel → strategy decision
       → act via action/ → audio/message communication (no global coordinator)

### Foundation: the rcsc Engine Layer

Beneath the strategy layer (tactical roles, stamina system, FM parameter mapping, etc.) lies a foundational engine library named **rcsc** (derived from HELIOS librcsc). While producing comprehensive Chinese annotations for the entire rcsc source tree, we read through this "engine room" file by file and gained a much more concrete understanding of where the team's intelligence comes from: **the team's decision capability does not arise from nothing — it is built upon a mathematically rigorous, clearly layered foundation.**

**The layered structure of rcsc (bottom-up):**

| Subsystem | Responsibility | Key modules encountered in the annotations |
|-----------|----------------|--------------------------------------------|
| `geom/` computational geometry | The bedrock of all spatial reasoning: vectors, angles, segments, circles, triangles, polygons, rectangles, sectors, plus convex hull, Delaunay triangulation, and Voronoi diagrams | `vector_2d` `angle_deg` `line_2d` `triangle_2d` `convex_hull` `delaunay_triangulation` `voronoi_diagram` |
| `action/` action primitives | The low-level behavioral vocabulary a player can execute: positioning, ball chasing, dribbling, interception, tackling, kicking, turning and scanning | `body_go_to_point` `body_dribble` `body_intercept` `body_tackle_to_point` `body_smart_kick` `neck_scan_field` |
| `common/` core types | Server / player / stamina constants, audio codec, logging, communication message parsing, and the client base class | `server_param` `player_param` `player_type` `stamina_model` `audio_codec` `say_message_parser` `soccer_agent` |
| `coach/` coach global view | The coach side holding an omniscient world model: global visual/audio sensors and opponent player-type analysis | `global_world_model` `global_visual_sensor` `coach_audio_sensor` `player_type_analyzer` |
| `rcg/` match logs | Reading, writing, and serialization of five versions of match logs, supporting review and data analysis | `parser_v1~v5` `serializer_v1~v5` `holder` `types` |
| `ann/` neural networks | A built-in function-approximation / learning substrate: backpropagation, normalized Gaussian networks, radial basis functions | `bpn1` `ngnet` `rbf` |
| Support modules | Networking (`net/`), compression (`gz/`), timing (`time/`), parameter parsing (`param/`), trainer (`trainer/`), monitor (`monitor/`) | `tcp_socket` `udp_socket` `gzcompressor` `timer` `cmd_line_parser` |

**Architectural insights gained:**

1. **The geometry core is the intelligence foundation.** The upper-layer formation interpolation (DelaunayTriangulation), Voronoi positioning optimization, and coordinated gap filling all rest on `geom/`. Without this geometry library, no tactic can be implemented.
2. **A clear perceive–model–decide–act–communicate chain.** Each player perceives through `common/`'s `soccer_agent`, models locally in its own `WorldModel` (strictly decentralized), acts via `action/`, and communicates with teammates through `common/`'s audio/message mechanisms. The coach side (`coach/`) holds the global view and serves as the pivot for team-level coordination and opponent modeling.
3. **Learning and recording are built in.** `ann/` provides ready-to-use neural-network substrates that can support future ML-integration work; `rcg/` lets every match be fully recorded and replayed, directly driving the post-match analysis pipeline.
4. **Coach/player information asymmetry is a design core.** Players hold only local partial models while the coach holds the global model — this asymmetry is precisely the real-world mapping of the "partially observable multi-agent problem" and the engineering embodiment of this project's research motivation.

### Technical Exploration Areas

#### 1. Dynamic Tactical Role Assignment System

agent2d's original role assignment mechanism is based on fixed position definitions, unable to dynamically adjust offensive-defensive tendencies according to real-time match situations. This project builds a **9-role dynamic tactical assignment and switching system** upon it:

- **BALL_CHASER** — Closest outfield player to ball, executes pursuit
- **PRESSER** — Second-closest defender, pressures ball carrier
- **COVER** — Remaining defenders, contracts defensive line and fills gaps
- **HOLD_POSITION** — Default role, maintains formation structural stability
- **SUPPORT** — Provides passing options when teammate has ball
- **RUNNER** — Off-ball forward run to stretch opponent's defensive line
- **OVERLAP** — Wing player executes outside overlapping run
- **FINISH** — Enters scoring area, ready to complete shot
- **MARK** — Tracks specific opponent, blocks path to goal

**Key Design Features:** Fully decentralized computation (each player computes independently via local WorldModel), unique claimant mechanism to prevent clustering, hysteresis filter to prevent role flickering, aggression factor computed from goal difference and match time (0.0-1.0), vacancy detection with coordinated gap fill.

**Collaboration example:** When the opponent has the ball, roles are assigned competitively by distance — the closest becomes `BALL_CHASER` and presses; the second-closest becomes `PRESSER` and pressures the carrier; remaining defenders contract via `COVER` and fill vacant zones through `coordinatedGapFill`'s unique-claimant mechanism; off-ball attackers switch to `SUPPORT` / `RUNNER` to offer options and stretch the line. The whole process has **no global coordinator** — it relies entirely on each agent's local `WorldModel` and competitive claims, which is the decentralized collaboration in action.

#### 2. Stamina-Behavior Coupling

A **dual-energy, multi-phase, position-differentiated** biomimetic stamina model: aerobic + anaerobic energy systems, fatigue debt with non-linear impact on decision quality (three curve types: Linear, Exponential, Logarithmic), 5 match phases with different intensity strategies, and 7 position-specific profiles with 26 tunable parameters each.

Special mechanics include active rest detection, adrenaline burst for critical moments, "second wind" recovery pulse, and FM Composure efficiency mapping.

#### 3. External Data-Driven Parameter Mapping

Position-aware parameters extracted from **34,644 Football Manager player profiles**, normalized to RoboCup ranges across 7 position categories (GK, CB, SB, DM, OH, SF, CF) and 6 parameter types (tackle probability, dash power tiers, composure, decision, teamwork, error rate), unified via `fm::posCategory(unum)`.

#### 4. Formation System & Spatial Management

**Formation system:** The current formation is provided entirely by the `data/formations-dt/` directory using the DelaunayTriangulation text format (see the [Project Overview](#project-overview) note). Each formation file contains `Begin Roles` (11 standard role slots: Goalie / CenterBack / SideBack / DefensiveHalf / OffensiveHalf / SideForward / CenterForward) and `Begin Samples` (discrete samples of ball position + 11 player positions). At runtime, the current ball position is interpolated across the Delaunay triangulation to smoothly yield each player's home position.

On top of DelaunayTriangulation interpolation, this project adds a three-layer spatial management mechanism:

- **Zone coverage detection** (`ownZoneUncovered`): detects whether the player's own zone is left uncovered.
- **Coordinated gap fill** (`coordinatedGapFill`): unique-claimant mechanism prevents multiple players from filling the same gap.
- **Voronoi-based positioning** (`VoronoiPositioning`): Voronoi-diagram spatial analysis optimizing player distribution density, extended to HOLD, SUPPORT, and COVER roles.

#### 5. Set-Piece System

Corner kicks (3 tactics: NearPost / FarPost / ShortCorner with visibility guards), attacking free kicks (quick restart, direct shot, wall-bending), and throw-ins (quick throw with front-field / back-field options).

#### 6. Post-Match Analysis Pipeline

Python + SQLite analysis toolchain supporting cycle-level data import (24,000+ snapshots, 500,000+ player positions), possession analysis (1,000+ segments), opponent scouting (formation heatmaps, passing networks), event extraction (854+ events), and multi-format output (CSV, .mark, JSON).

### Capabilities & Research Directions

**Capabilities currently integrated in the codebase:**

- **Tactical decision:** 9-role dynamic assignment & switching, strictly decentralized computation, unique-claimant anti-clustering, hysteresis filter, adaptive aggression.
- **Stamina modeling:** dual-energy, multi-phase, position-differentiated biomimetic system coupled into behavior decisions.
- **Parameter system:** position-differentiated mapping from 34,644 FM player profiles via `fm::posCategory`.
- **Formation & spatial management:** DelaunayTriangulation formation interpolation, `data/formations-dt/` as the single data source, zone-coverage detection, coordinated gap fill, Voronoi positioning optimization.
- **Set pieces:** multiple tactics for corners / free kicks / throw-ins.
- **Data analysis:** Python + SQLite post-match pipeline (cycle import, possession analysis, opponent scouting, event extraction).
- **Code documentation:** full rcsc engine-layer (343 files) and project `src/` (175 files) bilingual annotation.

> Note: all the above systems are implemented and integrated. Some advanced mechanisms (e.g., action-chain evaluation optimization, the biomimetic stamina model) are still pending empirical validation through formal matches and remain in the research-iteration phase.

**Main research directions (in exploration):**

- Defensive line coordination: CB / SB / DM synchronized shifting.
- Smart goalkeeper: positioning, rushing decisions, saving reactions, distribution.
- Off-ball movement: receiving awareness and space creation.
- Opponent modeling: formation recognition, behavior prediction, dynamic strategy adjustment.
- ML integration: xG model, pass-evaluation neural network, reinforcement learning exploration.

### Glossary

| Term | Meaning |
|------|---------|
| RoboCup 2D | RoboCup 2D Simulation League; agents control virtual players on discrete cycles |
| agent2d / HELIOS | Well-known open-source 2D team framework; the base of this project |
| rcsc | HELIOS's foundational engine library (geometry / action / perception / communication) |
| Decentralized | No global controller; each player decides from local perception only |
| WorldModel | The match-state model maintained locally by a player (accessed as `wm.` in code) |
| Partial Observability | A player sees only within its view cone and cannot access global state |
| Action Chain | agent2d's core decision paradigm: model "what to do" as a searchable, evaluable action sequence |
| Delaunay interpolation | Use triangulation to smoothly interpolate target coordinates between discrete formation samples |
| Voronoi diagram | Partition space by "closest agent responsible"; used for positioning and zone coverage |

### Tech Stack

| Layer | Technology |
|-------|-----------|
| Core Framework | agent2d v3.1.0 / librcsc v4.1.0 (HELIOS) |
| Languages | C++11 (team logic), Python 3 (analysis tools) |
| Build System | Makefile (g++, C++11, -O -Wall -ggdb) |
| Formation Algorithm | DelaunayTriangulation (115 samples), source `data/formations-dt/` |
| Data Storage | SQLite (match data), CSV (FM player attributes) |
| Dependencies | Boost, zlib |
| Runtime | Ubuntu 20.04+ (build/match), Windows (development) |

### Build & Run

**Requirements:** Ubuntu 20.04+, g++, Boost, librcsc

> **Note for Windows users:** Compilation and match execution require a Linux environment. Windows users should use WSL2 or a virtual machine running Ubuntu 20.04+ for compilation. Windows is intended for code editing only.

```bash
# Step 1: Install system dependencies
sudo apt-get update
sudo apt-get install g++ make libboost-all-dev libz-dev

# Step 2: Build and install librcsc
# Source is included in this repo; alternatively use the provided installer:
cd Robocup2dInstall-master_19-lyn
./install.sh    # Automatically builds rcssserver, librcsc, rcssmonitor, etc.

# Step 3: Build team code
cd agent2d_改编
make clean && make
```

Build outputs go to `../Agent-EXE/`: `agent_Player` (×11 on-field players), `agent_Coach`, `agent_Trainer`.

```bash
# Step 4: Start a match
# Terminal 1: Start the server
rcssserver

# Terminal 2: Start the monitor
rcssmonitor

# Terminal 3: Launch the team
cd agent2d_改编/data
./start
# This script automatically launches 11 agent_Player processes and 1 agent_Coach process.
# Prerequisite: rcssserver must be running.
```

**Architecture constraint:** Strictly follows HELIOS decentralized architecture — only local `WorldModel` (`wm.`) access. Omniscient global interfaces like `Ball::i()` and `WorldModel::i()` are forbidden.

### Contributing

Forks and Pull Requests are welcome. Before submitting, please ensure:

- Decentralization constraints are respected — no global interfaces like `WorldModel::i()` or `Ball::i()`; use only local `wm.` access.
- Tactical logic changes should include comparative match data (before vs. after).
- Code style is consistent with existing agent2d conventions.

### Acknowledgments

This project is deeply indebted to the following open-source projects and communities:

- **Hidehisa AKIYAMA** and the HELIOS team — original authors of agent2d and librcsc, laying a solid technical foundation for the RoboCup 2D Simulation League.
- **The RoboCup 2D Simulation League community** — including excellent open-source teams such as Cyrus2D and Gliders2d, whose publicly shared technical insights have served as important learning references.
- **The RoboCup Federation** — for creating this unique research platform at the intersection of artificial intelligence and sports.

We express sincere gratitude for the open spirit of the above projects and communities.

---

> 本项目基于 agent2d/HELIOS base 架构。原始项目版权归 Hidehisa AKIYAMA 及其他贡献者所有。
>
> This project is built upon the agent2d/HELIOS base architecture. All rights to the original project belong to Hidehisa AKIYAMA and other contributors.
