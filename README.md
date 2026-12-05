<p align="center">
  <strong>Plone</strong><br>
  RoboCup 2D 仿真联赛球队 · 基于 agent2d / HELIOS 二次开发<br>
  一支用真实比赛日志、一步一步把球队调强的学生战队
</p>

---

## 目录

- [球队简介](#球队简介)
- [上手指南](#上手指南)
- [从哪里来（技术谱系）](#从哪里来技术谱系)
- [在场上怎么踢（战术体系）](#在场上怎么踢战术体系)
- [支撑系统](#支撑系统)
- [项目现状](#项目现状)
- [构建与运行](#构建与运行)
- [回归测试与日志分析](#回归测试与日志分析)
- [路线图](#路线图)
- [开源许可](#开源许可)
- [English Overview](#english-overview)

---

## 球队简介

Plone 是一支参加 RoboCup 2D 仿真联赛的学生球队。11 名球员智能体与 1 名教练，在**部分可观测、实时对抗**的虚拟球场里自主协作：每个 100ms 周期，每名球员只凭自己的本地感知独立决策，再靠有限的"喊话"频道和队友协调——没有坐在场边的全局上帝，也没有人替你喊战术。

我们做这支球队的方式很"笨"也很实在：**用日志说话**。每一处改动都跑满 10 场回归、用统一的指标对比，有效果就留下、没效果就回退，不靠拍脑袋调参。所以这份代码不只"能跑"，更是一份**可被学习的、真实战队成长记录**——这也是它作为学习材料最有价值的地方。

**阵型**：4-2-3-1（用 Delaunay 三角剖分插值，115 个球位采样；normal / defense / offense 三套主态势 + 定位球阵型，位于 `data/formations-dt/`）。

```
          11(CF)
    9(SF)      10(SF)
  7(OH)  6(DM)  8(OH)
4(SB) 2(CB)  3(CB)  5(SB)
          1(GK)
```

---

## 上手指南

**第一次接触本项目、想亲手编译跑起来？** 直接看 **[LEARNING_GUIDE](LEARNING_GUIDE.md)**——一份从零开始的中文上手指南：几天内带你完成编译、跑比赛、读懂代码结构、按我们的"日志回归"方法动手改球队，文末附带完整速查手册。本文 README 是项目概览，那份指南才是动手手册。

---

## 从哪里来（技术谱系）

Plone 不是从零写起的。它站在 RoboCup 2D 社区几十年的肩膀上：

- **agent2d / HELIOS**（Hidehisa Akiyama 等）：业界广泛使用的开源基础框架，自带 `rcsc` 底层引擎库（几何计算、动作原语、感知建模、通信编解码），以及一套成熟的决策骨架。
- **CYRUS 系动作链分支**：在 HELIOS 之上，用"严格校验"的方式生成传球与射门方案，让进攻决策更稳、更少自爆。
- **Plone（本队）**：在前面这套底座上，叠加上我们自己的研究与工程——体力管理、对手建模、接球智能、定位球战术，以及一套"VM 安全的回归测试工具链"。

> 一句话：**我们继承了一套能跑的强队底座，然后把"让它更聪明、更适合我们"的那部分，一点点改成自己的。**

设计上有一条铁律贯穿始终：**严格去中心化**。所有决策只用每个球员自己的本地世界模型（`WorldModel`，即 `wm.`），绝不使用能"偷看全场"的全知接口。这让球队在信息受限的真实比赛里依旧稳健。

---

## 在场上怎么踢（战术体系）

**动态战术角色。** 每周期，每名球员会独立判断"我现在该扮演什么角色"，经过"体力检查 → 球区修正 → 防守回收 → 并发上限 → 防抖"的处理后，从九种角色里选一个：

追球 / 逼抢 / 补位 / 守位 / 接应 / 前插 / 套边 / 终结 / 盯人

为了避免全员抢着做同一件事，角色有并发上限（比如同时最多 2 人终结、3 人逼抢），并用"号码小的优先"做确定性裁决，保证全队收敛；防抖机制则避免角色频繁跳动。

**防守。** 后卫 / 边卫 / 后腰共用一套统一的防线逻辑；禁区危急时自动扩大盯防范围、门线附近的人必盯；攻防三套阵型带磁滞切换，丢球后立刻反抢（counter-press）。

**进攻。** 持球者一旦被贴身（约 2 米内）就强制出球，避免原地被断；前锋、边锋、前插跑动构成前压组合；直塞与接球智能（卡位防截、快球早拦截、预测拦截点）负责把球送到最有威胁的位置。

---

## 支撑系统

| 系统 | 说明 |
|---|---|
| 体力管理 | 双能量模型（有氧 + 无氧）、按位置区分的疲劳曲线与五阶段配速；紧急冲刺按体力收敛，防止"后期跑不动" |
| 对手自适应 | 先给对手画像（逼抢频率 / 防线深度 / 进攻偏好），再把画像转成战术参数。该研究模块以编译开关隔离，默认关闭，不影响常规构建 |
| 前场渗透研究 | 针对"控球转射门"难点的受控实验模块，含直塞球生成与选择、竞速与空档分析等探针，同样以编译开关隔离，默认关闭 |
| FM 数据映射 | 将 34,644 名 Football Manager 球员属性映射为 7 类位置参数（抢断倾向 / 冲刺 / 冷静 / 决策 / 协作 / 失误率） |
| 定位球 | 角球三战术择优、任意球绕墙、界外球前后场差异、定位球防守按威胁排序去重盯人 |
| 通信 | 轮值广播协议（球 / 球员 / 门将 / 越位线信息），带号码置信度惩罚 |
| 比赛日志 | 教练逐周期 JSON 快照 + 事件检测，驱动全部数据分析 |

---

## 项目现状

Plone 是一支仍在持续迭代的学生战队。我们采用「日志实证驱动」的开发方式：每一轮改动都会跑满 10 场回归、用统一的指标对比来验证，有效果就保留、没效果就回退——不靠拍脑袋调参。所有实验性的新特性都通过编译开关隔离，默认的常规构建永远是经过验证的稳定版本，可以放心编译运行。

**目前球队已经具备的能力：**

- **去中心化的实时决策**：11 名球员各自基于本地感知独立决策并互相协调，没有"全局上帝视角"，能在部分可观测、强对抗的环境里稳定协作。
- **成型的战术体系**：4-2-3-1 阵型与九角色动态分配，攻防转换有清晰的行为逻辑，并带防抖机制避免角色频繁跳动。
- **扎实的支撑系统**：双能量体力模型、定位球战术、通信广播协议、逐周期比赛日志与自动指标分析——让球队能跑满整场、跑得动、也看得清场上局面。
- **稳步提升的控球能力**：通过针对性的传球与拦截调整，球队从早期偏被动的控球（约 27%）提升到能与对手周旋的约 40% 量级，球权不再轻易丢失。

**我们也在诚实地面对差距：** 当前最大的挑战是**把控球转化为真正有威胁的进攻**——在"把球送到对方禁区、完成射门"这一环还比较薄弱；防守端在控球提升后仍有失球偏多的问题。这两点是我们下一阶段的重点攻关方向，已用同样的受控实验方法推进。

与 HELIOS、CYRUS、YuShan 等世界强队相比，差距主要在**执行精度**（出球速度、拦截与球权预测）和**信息利用**（感知去噪、可学习评估器）。作为学生战队，目标很朴素：**先把基础能力做扎实，再一步步逼近国际赛事竞争力。**

---

## 构建与运行

**环境**：Ubuntu 20.04+，g++，librcsc（仓库内含源码，可用 `Robocup2dInstall-master_19-lyn/install.sh` 一键安装）。

```bash
cd agent2d_改编
make clean && make          # 默认构建（稳定版）
# 开启实验特性（研究用，默认关）：
# make CPPFLAGS="-DFM_ENABLE_OPPONENT_ADAPTATION"
```

产物输出至 `../Agent-EXE/`：`agent_Player`（×11）、`agent_Coach`、`agent_Trainer`。

单场手动观赛（xterm 窗口，打完自动收尾）与回归脚本的使用：见 [LEARNING_GUIDE](LEARNING_GUIDE.md) 第二章与文末速查手册。

**关于配置文件格式**：本仓库的比赛配置文件（`data/formations-dt/` 阵型配置、`player.conf` / `coach.conf`）以编码格式存储，程序运行时自动透明解码，**明文与编码格式双兼容**——不影响编译、运行与二次开发，详见 [OBFUSCATION_NOTICE](OBFUSCATION_NOTICE.md)。

---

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

---

## 路线图

Plone 的发展按"先打牢基础、再逼近强队"的节奏推进。下面是给外部读者看的宏观方向，具体的技术规划与实验记录都整理在 `任务报告/` 目录里。

**近期重点**
- 提升前场渗透的完成率：让球队真正能把球送到对方禁区并完成射门（接应站位、二点球保护等）。
- 压低失球数：在控球提升后，单独针对防守结构做实验，减少被反击打穿的情况。

**中期方向**
- 提升出球与拦截的执行速度。
- 优化感知信息价值分配，让球员"看"得更聪明。

**长期目标**
- 结构层面的修复与重构，提升代码可维护性。
- 引入可学习的评估器（基于比赛日志离线训练、查表上线）。
- 对手自适应的对战策略验证。

> 想了解每一步背后的细节、数据与方法论，可以翻阅 `任务报告/` 下的诊断、规划与实验记录文档。

---

## 开源许可

**本仓库以 [GNU GPL v3.0 or later](LICENSE) 授权。**

严格说，这个许可证不是我们"挑"的，而是继承来的。本仓库是 agent2d / HELIOS Base 的衍生作品，`src/` 与 `rcsc/` 的源文件头部早已分别声明 GPL-3.0-or-later 与 LGPL-3.0-or-later。GPL 的 copyleft 要求衍生作品整体沿用同一许可，因此我们无权把它改成 MIT / BSD / Apache 这类宽松许可证。全库已逐文件核验，不存在 "GPL v2 only"（不带 or later）的文件，统一在 GPLv3 下分发没有兼容性冲突。

对使用者而言规则很简单：**阅读、修改、编译、拿去打比赛、写论文、改造成你自己的队伍——全部允许，无需向我们申请**；唯一的义务是，你在再发布时也要以同样的许可开放源码。

需要留意的是版权是分层的：`rcsc/` 归 Hidehisa AKIYAMA 及 librcsc 贡献者，`src/` 归 AKIYAMA 及 HELIOS / CYRUS 社区贡献者，Plone 所做的修改归本队。完整的版权分层、非代码资产的处理（比赛日志与实验数据库**不在**授权范围内），以及署名与引用请求，见 **[NOTICE](NOTICE)**。

---

## English Overview

Plone is a RoboCup 2D simulation team built on the agent2d/HELIOS framework with CYRUS-style action-chain generators, playing a 4-2-3-1 formation with Delaunay interpolation. We run a log-evidence-driven development loop: every change is validated against 10-game regressions with fixed metric comparison, and experimental features are isolated behind compile-time switches so the default build is always stable and validated.

**What the team can do today:**
- Fully decentralized real-time decision-making — 11 players each decide from local perception and coordinate with teammates, with no global view, staying robust under partial observability and strong adversarial pressure.
- A mature tactical system: a 9-role dynamic assignment layer, clear attack/defense transition logic, and anti-jitter hysteresis.
- Solid supporting systems: a dual-energy stamina model, set-piece tactics, a broadcast communication protocol, and per-cycle match logging with automated metric analysis.
- Steadily improving possession: through targeted pass/interception tuning, possession has climbed from a passive ~27% to a competitive ~40%.

**Where we are honest about the gap:** the biggest current challenge is converting possession into genuine attacking threat — getting the ball into the opponent's box and finishing — and reducing goals against after possession improved. Compared with world-class teams (HELIOS, CYRUS, YuShan), the gap lies mainly in execution sharpness and information utilization. As a student team, our goal is straightforward: build these foundations solid first, then approach international competitiveness.

A hands-on Chinese learning guide ([LEARNING_GUIDE.md](LEARNING_GUIDE.md)) walks newcomers from building the team to running matches and iterating on it with our log-driven regression method.

Acknowledgments: Hidehisa AKIYAMA and the HELIOS team (agent2d/librcsc), and the RoboCup 2D community whose public work informs our roadmap.

---

> 本项目基于 agent2d/HELIOS 架构二次开发。原始项目版权归 Hidehisa AKIYAMA 及贡献者所有。
> This project builds upon agent2d/HELIOS. Original copyright belongs to Hidehisa AKIYAMA and contributors.
>
> 本项目整体以 GNU GPL v3.0 or later 授权，详见 [LICENSE](LICENSE) 与 [NOTICE](NOTICE)。
> This project as a whole is licensed under GNU GPL v3.0 or later; see [LICENSE](LICENSE) and [NOTICE](NOTICE).
