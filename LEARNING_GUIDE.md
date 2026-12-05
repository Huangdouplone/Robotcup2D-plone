# Plone 球队上手指南

这份文档写给第一次接触这个 RoboCup 2D 球队项目的人。照着做，几天内能编译、跑比赛、动手改代码。

不需要先去啃上游的英文文档。代码里出现的英文标识符，下面都会用中文说明它是什么。

## 这是什么队

Plone 是一支学生维护的 RoboCup 2D 仿真球队，基于 agent2d / HELIOS 框架二次开发。它不是一个完工的工业项目。我们不靠拍脑袋，而是用真实比赛日志驱动，一批一批把它调强。

对学习者来说这反而是好事：你能看到一支队伍是怎么一点点变强的，包括每一次改砸了的批次。那些失败的批次和成功的批次一样有记录价值，第二章会讲怎么把失败变成信息。

构建默认是稳的。实验性特性全部用 `FM_ENABLE_*` 宏隔离、默认关闭，`make` 出来的常规版本永远是可用的基线，放心编译、跑比赛、改着玩。

下面这些数字来自 2026-08 的实测回归（对固定强队，每批 10 场）。数字会随迭代变，学的方法不变。

已经比较扎实的部分：

- **去中心化的实时决策。** 11 名球员各自基于本地感知独立决策，没有上帝视角，靠确定性规则保证协调一致，强对抗下不散架。
- **成型的战术体系。** 4-2-3-1 阵型，外加九种动态战术角色（追球、逼抢、补位、守位、接应、前插、套边、终结、盯人）。这套分工怎么运转见 6.3 节。
- **移动功率已经反超对手。** 这是 2026-08 体力重构的成果：全场巡航速度从被自研系统压制的 0.700 修到 0.927（对手 0.923），失球从 24.7 降到 20.8。整段历史和当前行为逻辑在 6.1 节。
- **控球** 从早期偏被动的 27% 提到 40% 上下，能跟对手周旋。

当前最大的短板，都有数据支撑，也都是你将来可以下手的地方：

- **球进不了三区。** 0 射门不是临门一脚的问题，球权根本到不了禁区。攻防禁区时间比 1 比 9.5（我们 14.3% 对手 1.5%）、单次控球中位只有 4 个周期、好不容易杀到射门窗口时 27% 的时刻 15 米内没有接应。修复思路排在 B3（二点球争夺）→ B4（边路接应）→ S11（三区接应体系）三批上，都还没跑。
- **门将被穿门斜射克制。** 对手 88% 的射门是斜穿门面的，我们门将站位跟着球走，射门瞬间离真实落点平均 12.3 米，于是 86-92% 的射门直接进球。飞扑动作其实一直在触发，只是从够不着的地方出发（6.2 节讲了这段考古）。B5 站位重写已落地待验证。
- **二点球争夺。** 31% 的球权转换段我们从头到尾没碰到球，明明我们离球更近。

## 这份文档怎么用

这是一份上手教学，不是源码说明书。每个部分都给了做什么、为什么、怎么验证。

仓库里有两份代码树：`agent2d_source/agent2d_改编/` 是基线快照，新人从这里入门，骨架最干净、没有实验宏；`agent2d_改编/` 是工作版，比赛实际在用的代码，在基线之上持续迭代。两版的对照关系在第三章。先读基线、再对照工作版，是推荐的学习路径。

读到不懂的行为逻辑，直接去日志里数。逐周期快照什么都能算出来，这比任何文档都快。

跳读地图：

| 你想干什么 | 去哪 |
|---|---|
| 从零搭环境、跑第一场球 | 第一章 |
| 学会"改完怎么验证"、建立自己的调优流程 | 第二章 |
| 知道代码哪些是我们写的、哪些是继承的 | 第三章 |
| 看懂代码架构与决策流程 | 第四章 |
| 搞懂各个核心系统 | 第五章 |
| 搞懂体力 / 门将 / 动态角色分工 | 第六章（这三块迭代最活跃） |
| 动手改代码（六个示例） | 第七章 |
| 忘命令、忘 API、忘坐标 | 速查手册 |

---

## 第一章　先跑起来

### 1.1 RoboCup 2D 是什么

RoboCup（机器人世界杯）是一个国际性机器人竞赛，2D 仿真组在一个二维平面上模拟足球比赛。

- **场地**：105 米 × 68 米的虚拟足球场（坐标范围 x: -52.5~52.5，y: -34~34）
- **每队**：11 个自主智能体（agent，也就是"球员"）+ 1 个教练（coach）
- **通信**：每个 agent 是独立进程，通过 UDP 与服务器通信。每 100 毫秒一个仿真周期，每个周期发一次动作指令

几个关键概念：

- **Agent（智能体）**：每个球员是一个独立进程，只能看到自己视野范围内的信息（部分可观测）
- **Server（服务器）**：rcssserver，仿真比赛服务器
- **Monitor（监视器）**：rcssmonitor，可视化观看比赛

### 1.2 需要的软件

```bash
# Ubuntu / Debian 安装依赖
sudo apt-get install g++ make libboost-all-dev

# 需要的 RoboCup 工具
# rcssserver  - 比赛服务器
# rcssmonitor - 可视化监视器
# librcsc     - 客户端库（本项目已自带在仓库 rcsc/ 目录里，不用单独装）
```

### 1.3 编译本项目

```bash
cd agent2d_改编
make clean && make
```

编译产物输出到 `../Agent-EXE/`（与源码目录同级）：

- `agent_Player` — 球员可执行文件（11 名球员都用它，用 `start` 脚本按号码拉起）
- `agent_Coach` — 教练可执行文件
- `agent_Trainer` — 训练员可执行文件

完整的命令清单（含怎么跑回归、对比 KPI）在文末速查手册。

### 1.4 跑一场测试赛

```bash
# 终端1：启动服务器
rcssserver

# 终端2：启动监视器
rcssmonitor

# 终端3：启动我方 11 个球员（在 EXE 目录下）
./start 127.0.0.1 ./ 1   # 参数：服务器地址 队名 号码；1~11 为球员，12 为教练

# 终端4：启动对方（用于测试）
# 可以启动另一个球队或使用内置球队
```

EXE 目录里的 `start` 脚本负责拉起球员进程，每个球员通过命令行参数指定服务器地址、队名和号码。

### 1.5 需要的前置技能

| 技能 | 要求 | 说明 |
|---|---|---|
| C++ | 基础即可 | 会用 class、虚函数、标准库容器 |
| Linux 命令行 | 基础 | 会 cd / ls / make / 编译运行 |
| 足球基本规则 | 了解 | 越位、任意球、角球等 |

按需查的资料：

1. RoboCup 2D 官方文档：https://rcsoccersim.github.io/
2. agent2d 原始项目：https://github.com/helios-base/agent2d
3. 下一章的调优流程：我们自己的方法论，比上面两个都贴近实际

---

## 第二章　改代码的规矩

前面教你跑起来，这一章教你**怎么知道一个改动是好是坏**。没有这套流程，后面做的事都悬。改代码本身不难，难的是判断改完到底变强了还是变弱了。

这套流程不是一开始就有的，是被教训逼出来的。最早的几轮调优我们也拍过脑袋：改个参数、看两场球、觉得"应该有用"就留着。后来才明白，那种改法积累的不是实力，是说不清的技术债。

### 2.1 立项：先把毛病变成数字

看到一个"毛病"，第一反应不该是改代码，而是把它变成数字。"门将不行"没有信息量。"对手射门 86% 转化为进球、门将站位与落点平均偏差 12.3 米、球 9 周期到门线而门将极限位移 6.4 米"，这些才有用：它能告诉你瓶颈是站位还是反应，值不值得立项，以及修好之后大概能换回多少失球。

量化没有捷径，就是拿比赛日志算。原始材料是逐周期快照：球和 22 个人的位置、速度、体力恢复率。从里面你能算出任何东西，射门轨迹追踪、两人间距分布、持球段结构都行。写个几十行的脚本，别怕重复造轮子。

**先机制，后代码。** 立项前做一次机制验证，确认你设想的因果链在数据里真的成立。吃过亏的例子：曾以为"后场出球点太少导致丢球"，立项前一算，出球点 98% 的时刻都存在，真正的漏点在别处。要是直接动手改出球逻辑，那个批次就白烧了。

### 2.2 暴露量预检：你改的代码每场跑几次

改动路径的实际触发次数，直接决定这批实验有没有信息量。一个每场触发几千次的决策逻辑，10 场能给你几十万样本；一个每场触发 4 次的冷门分支，10 场就是 40 个样本，噪声都能把它淹没。

我们自己栽过的坑：一次拦截竞速层的实验，5 场比赛里目标路径总共触发了 4 次，跑出来的"双指标退化"其实是噪声。那批白跑了，还差点据此回滚一个无辜的改动。

所以动手前，先在日志里数一数你要改的分支每场触发多少次。数不出来，说明你连改动的影响面都没搞清，先去搞清楚。

### 2.3 设计批次：一个变量，一扇门，一个指纹

**单变量。** 一批实验只回答一个问题。改了功率又改站位再改角色分配，跑出来变好变坏你都不知道该谢谁该怪谁。连续两批叠加改动后无法归因，是我们吃过最贵的一课，从此一批只动一个逻辑变量。

**宏门控。** 所有实验代码包进编译宏（我们用 `FM_ENABLE_*` 系列），默认关闭。这带来两个好处：默认构建永远是稳定基线；回滚等于换个编译命令，不用动代码。每处改动打上批次标记（我们用 `// S10-B2R:` 这种），将来搜标记就能枚举一次实验的全部落点。

**指纹。** 改完代码、构建之前，记录所有动过文件的 md5。虚拟机上同步文件后先核对指纹再编译——同步错版本这种事，发生一次你就会感谢这条规矩。回滚之后也要核对：回滚版的 md5 应该和改动前逐字节一致。

### 2.4 跑批与判读：判据先写后看

跑批本身简单：冒烟 1 场确认能跑，然后 10 场正式批，对手固定（我们固定用一支强队，这样批间可比）。讲究的是判据要先写后看——跑批之前就把通过线和守护线白纸黑字定下来，跑完对照。先看数据再定标准，人会不自觉地把标准挪到对自己有利的位置，这叫事后归因，是实验的大敌。

判据分两层。

主判据回答"我要的效果出现了吗"。用直接测量，不用中间指标——改移动速度就直接测每周期位移的分位数（p90），而不是看控球率涨没涨。位移是大样本指标，一场几万条，噪声极小（我们的 p90 批间波动 ±0.01），最适合当第一道判据。

守护判据回答"副作用能接受吗"。速度上去了，失球、崩盘人数有没有恶化？守护线越界，哪怕主判据全过也只能算部分通过。

口径纪律是判读里最容易翻车的地方，说三个我们真踩过的坑：

- 同一个"控球率"，教练口径和日志快照口径能差 10 个百分点——快照口径把球权不明的自由球周期全算进分母了。对比永远用同一口径的历史数字，跨口径对比等于没比。
- 我们长期 0 进球，历史两百余场只进过 6 球。0 进球是这支队的常态背景，不是你改坏的。判读前先把常态摸清楚，别把背景噪声当归因。
- 批间噪声量级要心里有数：失球 ±3 球、控球 ±4 个百分点。单批差异在这个量级内的，看方向和幅度的一致性，别下死结论。

### 2.5 处置：通过、回滚、还是留后手

三种结局。

全过，宏并入标准构建命令，这批代码成为新基线。

失败，精确回滚——删掉增量或关宏重编，回滚后的 md5 和改动前逐字节核对，然后跑批重验基线不受污染。

部分通过（主判据过、守护没过）。这时最诱惑人的是"再修一版"，要克制：先把失败归因写清楚，估一估下一版的边际收益和交互风险，再决定是继续修还是把杠杆记下来留给以后。

我们有一条 B2-R2 的教训值得整个抄录：为了让"体力触底"达标，在功率档位上加了一个 0.90 的巡航——结果档位只覆盖了三条功率路径中的一条，省下的油让球员在别的路径上暴露更多，触底不降反升，全局速度还掉了。在那套多层功率体系里，改任何档位之前先画出"这个体力区间的周期分别走哪条路径"，确认你的改动覆盖目标的全部路径，否则宁可不改。

最后那批是逐字节精确回滚的。它换来了上面这条纪律。

### 2.6 沉淀

每批实验（不管成败）都留三样东西：改动清单（文件+位置+指纹）、判读数据（判据对照表）、归因（成了为什么、败了为什么）。下一个人接手时，读完这些就知道哪些路走过、哪些坑填过，不用从零试错。

---

## 第三章　这支队是哪来的

这一章回答一个问题：工作版的每一行代码，是谁写的？结论来自对两棵代码树的实际逐文件比对（不是凭记忆），外加对版权头和移植注释的逐个溯源。

### 3.1 三层血统

这支队其实是三次"引种"的结果。

**第一层：agent2d 基线（HELIOS）。** `agent2d_source/agent2d_改编/` 是项目早期快照，就是 Helios 团队开源的 agent2d 框架，骨架、rcsc 底层库、动作链、阵型插值、上游行为全在这里。相当于出厂底盘。

**第二层：WrightEagle 融合。** 这一层最容易被忽略（连旧版指南都漏了），但它真实存在：我们移植了 WrightEagle 2D（中科大 MAS 实验室，BSD 协议，2016 BASE 版本）的拦截模块。

为什么移植？因为 agent2d 的拦截表只给整数周期（"对手 7 周期后到球"），做拦截竞速的时候这个精度不够；而 WrightEagle 有一套解析解，能算出对手沿这条线最早第几周期触球。移植的落点：

- `we_intercept.cpp/h` — 整体移植（版权头写明 "Ported from WrightEagle BASE SOURCE CODE RELEASE 2016"，S8-a 批引入，宏门控默认关）
- `we_math.h` — 配套的 WE 数学工具（部分移植）
- `fm_intercept.h` — 按 WE InterceptModel 思想封装的连续效用层，把整数拦截周期升级成连续值再喂给决策

工作版的 `sample_player`、`tactical_helpers`、几个 role 文件都接了这套 WE 拦截。原始实现在 `wrighteaglebase-master/`（对照阅读用，不参与编译）。

**第三层：Plone 自研。** 体力管理、对手建模、接球智能、阵型协调，全部是我们自己写的，没有外部底稿。详见 3.3。

学习路径：先拿基线入门，它没有实验宏、没有后来的一切，骨架最干净，适合把 agent2d 的原始设计想明白。然后带着 3.3 / 3.4 的表回到工作版，看每一块是谁的、为什么加。最后读工作版的第六章（体力、门将、角色分工），那是迭代最活跃、这份文档写得最细的地方。基线是静态快照，工作版才是比赛在用的代码，行为逻辑以第六章为准。

### 3.2 两个一眼可见的差异

**`// 中文：` 双语注释。** 工作版几乎所有团队文件都补了成对中文注释；基线完全没有这个规范（只有零散的 Doxygen 英文）。读基线会明显感觉"外语感"，那不是错觉。

**`FM_ENABLE_*` 宏门控。** 工作版的实验特性全部用编译宏隔离、默认关，基线没有这套东西。最要紧的一个是 `FM_ENABLE_MOVE_FIX`，S10 移动 / 体力重构的主力宏，B1b 健康让权、B2-R 统一功率出口、B5 门将斜射站位全挂在它上面（行为见 6.1 / 6.2）。其余历史宏散布在 `fm_intercept`、`we_intercept`、`actgen_through_pass`、`fm_through_diag`、`sample_field_evaluator`、`sample_player`、`tactical_context` 等文件。

### 3.3 工作版新增的模块

按血统分两栏看。

WrightEagle 移植（BSD，见 3.1）：

| 文件 | 说明 |
|---|---|
| `we_intercept.cpp/h` | WE 解析拦截，整体移植，S8-a 引入（宏 `FM_ENABLE_WE_INTERCEPT` 门控） |
| `we_math.h` | WE 数学工具，部分移植 |

Plone 自研（没有外部底稿）：

| 文件 | 说明 |
|---|---|
| `stamina_manager.cpp/h` | 体力管理 v4.0（S10 重构为"健康让权 + 低位守护"，见 6.1） |
| `receiver_intelligence.cpp/h` | 接球智能：卡位防截、快球早拦截、预测拦截点 |
| `fm_intercept.cpp/h` | 拦截价值连续效用层（借鉴 WE 思想、我们自己写的封装） |
| `opponent_model.cpp/h` | 对手画像：逼抢频率 / 防线深度 / 进攻偏好 |
| `param_engine.cpp/h` | 对手画像映射成战术参数（宏门控，默认关） |
| `fm_params.h` | FM 参数集中定义 |
| `fm_through_diag.h` | 直塞球诊断（漏斗 / 竞速 / 对决过滤，宏门控，S9） |
| `chain_action/actgen_through_pass.cpp/h` | 直塞球生成器（宏门控，S9） |
| `chain_action/actgen_hold.cpp/h` | 持球生成器（找不到好传球时先控住） |
| `formation_coordinator.cpp/h` | 阵型协调 |
| `voronoi_positioning.cpp/h` | Voronoi 站位计算 |

### 3.4 基线就有、但被大改过的文件

两版共有的文件里，改动量大的不少（diff 行数逐个数过）。按深度分三档。

动得最多的，几百行到上千行的重构级：

- 全部七个 `role_*.cpp`，每个都改了 800-1400 行。角色行为是我们动得最狠的地方（SUPPORT 站位、逼抢开关、内切逻辑、S10-B1b 的功率门控都在里面）
- `tactical_context.cpp`（687 行）：角色分配引擎，6.3 节的主角
- `sample_player.cpp`（673 行）：球员总调度，接入 WE 拦截、接球智能、广播
- `sample_communication.cpp`（639 行）与 `sample_field_evaluator.cpp`（618 行）：通信与场面评估，权重几乎重调过
- `role_goalie.cpp`（833 行）：门将状态机整体，6.2 节的 State 0-2 就在这里
- `strategy.cpp`（573 行）：战术总管。S10-B2-R 的改造集中在 `get_normal_dash_power`（约 1398-1580 行），紧急旁路统一、出口 safety 钳制
- `sample_coach.cpp`（544 行）：教练侧

中等改动，一百到三百行：`tactical_helpers.cpp`、`intention_receive.cpp`、`bhv_goalie_basic_move.cpp`（258 行，S10-B5 的斜射外推站位就在这里，见 6.2）、`bhv_set_play_*` 系列定位球、`bhv_penalty_kick.cpp`、`bhv_goalie_free_kick.cpp`、`bhv_basic_offensive_kick.cpp` 等。

小修（注释、参数、合规化）：`strategy.h`、`tactical_context.h`、`sample_communication.h`、`sample_trainer.cpp` 等。

读这些文件有个窍门：工作版里所有 S10 增量都带 `// S10-B1b:` / `// S10-B2R:` / `// S10-B5:` 标记、包在 `FM_ENABLE_MOVE_FIX` 宏内，搜 "S10-" 就能枚举全部迭代点，每处标记旁边的注释写了为什么改。更早的迭代没有统一标记，就靠 `git log` 和对照基线看。

### 3.5 两端一致、没动过的部分

- `rcsc/` 底层库：几何、动作原语、感知建模、通信编解码，两棵树完全一致
- `chain_action/` 里的严格校验生成器（`actgen_strict_check_pass`、`bhv_strict_check_shoot`、`strict_check_pass_generator`）：上游原样
- `data/formations-dt/` 阵型文件：格式和 DT 插值没变（样本内容我们调过）
- 基线独有、工作版已删：`simple_pass_checker.cpp`（功能被 S9 的动作链改造吸收）

---

## 第四章　代码地图

### 4.1 目录结构

下图是工作版（`agent2d_改编/`）的目录。基线快照的同名目录在 `agent2d_source/agent2d_改编/`，结构相同但没有自研模块，两版差异对照见第三章。

```
agent2d_改编/
├── Makefile              # 顶层 makefile
├── config.h / config.mk   # 编译配置
├── init.mk               # 初始化 make 配置
├── src/                  # 【核心：你的代码在这里】
│   ├── main_player.cpp   # 球员入口
│   ├── main_coach.cpp    # 教练入口
│   ├── main_trainer.cpp  # 训练员入口
│   ├── sample_player.cpp/h  # 【核心】球员主类（总调度）
│   ├── strategy.cpp/h    # 【核心】战术策略
│   ├── soccer_role.cpp/h # 角色基类
│   ├── role_*.cpp/h      # 具体角色实现
│   ├── bhv_*.cpp/h       # 行为实现
│   ├── chain_action/     # 【核心】动作链（决策核心）
│   ├── fm_*/we_*.cpp/h   # 【Plone 自研】拦截 / 体力 / 对手建模等模块
│   └── ...
├── data/                 # 配置文件
│   └── formations-dt/    # 【重要】阵型文件
├── rcsc/                 # 底层库 librcsc（继承自上游，基本不动）
└── tools/                # 回归测试 / KPI 对比脚本
```

### 4.2 每周期决策流程

每个仿真周期，每个球员的决策过程如下：

```
actionImpl() 被调用（每个周期一次）
    │
    ├─ 1. 更新 Strategy（判断当前局势）
    ├─ 2. 更新 FieldAnalyzer（分析场上态势）
    ├─ 3. 准备 ActionChain（动作链评估系统）
    │
    ├─ 4. doPreprocess() 预处理检查
    │   ├── 被铲球冻结？ → 等待
    │   ├── 开球前/进球后？ → 走到初始位置
    │   ├── 看不到球？ → 转头找球
    │   ├── 可以射门？ → 射门
    │   ├── 有等待中的意图？ → 执行意图
    │   └── 听到传球指令？ → 跑位接球
    │
    ├─ 5. 创建当前角色的 Role 对象
    │
    ├─ 6. 如果 PlayOn 模式 → role->execute()
    │    │
    │    ├── 踢得到球？
    │    │   ├── Bhv_ChainAction() ← 动作链决策（评估射门/传球/盘带，选最优）
    │    │   └── Bhv_BasicOffensiveKick() ← 默认进攻踢球
    │    └── 踢不到球？
    │        └── Bhv_BasicMove() ← 跑位（铲球 / 追球 / 去阵型指定位置）
    │
    ├─ 7. 如果 点球模式 → Bhv_PenaltyKick()
    └─ 8. 如果 其他死球 → Bhv_SetPlay()
```

### 4.3 核心类职责

| 类（英文标识符） | 文件 | 中文一句话职责 |
|---|---|---|
| `SamplePlayer` | sample_player.cpp/h | 球员主控，总调度 |
| `Strategy` | strategy.cpp/h | 战术总管：局势判断、阵型、跑位 |
| `SoccerRole` | soccer_role.cpp/h | 角色基类 |
| `RoleCenterForward` | role_center_forward.cpp/h | 中锋角色 |
| `RoleSideBack` | role_side_back.cpp/h | 边后卫角色 |
| `Bhv_SetPlay` | bhv_set_play.cpp/h | 所有死球情况的处理入口 |
| `Bhv_BasicMove` | bhv_basic_move.cpp/h | 比赛进行中、无球时的跑位 |
| `Bhv_BasicOffensiveKick` | bhv_basic_offensive_kick.cpp/h | 比赛进行中、有球时的进攻 |
| `Bhv_ChainAction` | chain_action/bhv_chain_action.cpp/h | 动作链核心决策 |
| `SampleFieldEvaluator` | sample_field_evaluator.cpp/h | 评估场上局势好坏 |
| `FieldAnalyzer` | chain_action/field_analyzer.cpp/h | 分析场上态势 |

### 4.4 哪些是自己的、哪些是继承的

搞清楚这个，改代码时能少踩坑。

```
RoboCup 2D 社区
  └─ agent2d（HELIOS，作者 Hidehisa Akiyama）
       ├─ librcsc 底层引擎库（几何 / 动作原语 / 感知 / 通信，仓库内全量源码）
       └─ 我们在此基础上二次开发，得到 Plone 本队
```

从上游继承、两端一致、基本不动的文件：

- `rcsc/**`：底层引擎库（几何、动作原语、感知建模、通信编解码）
- `chain_action/actgen_strict_check_pass.*`、`bhv_strict_check_shoot.*`、`strict_check_pass_generator.*`：上游的严格校验传球 / 射门生成器
- `data/formations-dt/`：阵型文件（Delaunay 三角剖分插值）

几个"看起来怪但请忽略"的文件：

- `src/*.backup`、`src/*.backup_final`：改代码前的自动备份，别当源码读
- `data/在这个文件下make`：一个手滑留下的占位空文件，无作用，可删
- `data/opponent_data/*.formation` / `*.mark`：对手阵型 / 盯人参考文件（YuShan、Alkaid、MT 等），用于分析对手

---

## 第五章　核心系统

### 5.1 Strategy（战术系统）

**文件**：`src/strategy.cpp`、`src/strategy.h`

`Strategy` 是单例（全局只有一个实例，通过 `Strategy::i()` 访问）。核心功能：

1. **局势判断**（`updateSituation`）：根据谁能先碰到球，判断当前是争球 / 我方进攻 / 我方防守 / 死球
2. **阵型切换**（`getFormation`）：根据比赛模式（开球、界外球、角球、任意球、门球）返回对应阵型
3. **位置计算**（`updatePosition`）：根据球的位置和阵型，计算每个球员应该站的位置

阅读路径：`strategy.h`（看成员变量）→ `strategy.cpp` 的 `updateSituation()` → `updatePosition()` → `getFormation()`。

### 5.2 Role（角色系统）

**文件**：`src/soccer_role.h`、`src/role_*.cpp`

每个位置都有一个对应的 Role 类，都继承 `SoccerRole`，必须实现 `execute()` 方法。几乎所有 Role 都遵循同一套模式：

```cpp
bool RoleXxx::execute(PlayerAgent* agent) {
    // 判断自己是否真的踢得到球（排除队友更近的情况）
    bool kickable = agent->world().self().isKickable();
    if (存在踢得到球的队友 && 队友比我还近) {
        kickable = false;   // 让更近的队友处理
    }

    if (kickable) {
        doKick(agent);   // 有球：进攻决策（走动作链）
    } else {
        doMove(agent);   // 无球：跑位
    }
    return true;
}
```

角色在阵型文件里的分配（`data/formations-dt/normal-formation.conf`）：

```
Begin Roles
1 Goalie 0          ← 1 号是守门员
2 CenterBack -1     ← 2 号是中后卫
3 CenterBack 2      ← 3 号也是中后卫（对称站位）
4 SideBack -1       ← 4 号左边后卫
5 SideBack 4        ← 5 号右边后卫
6 DefensiveHalf 0   ← 6 号防守型中场
7 OffensiveHalf -1  ← 7 号进攻型中场
8 OffensiveHalf 7   ← 8 号进攻型中场
9 SideForward -1    ← 9 号左边锋
10 SideForward 9    ← 10 号右边锋
11 CenterForward 0  ← 11 号中锋
End Roles
```

注意区分这里的 Role（编制，1 号永远门将）和 6.3 节讲的 TacticalRole（临时工种，每周期重新分配）。

### 5.3 阵型文件格式

**文件位置**：`data/formations-dt/*.conf`

阵型文件使用 Delaunay 三角剖分（DT）算法计算球员站位。格式：

```
Formation DelaunayTriangulation 2    ← 阵型类型
Begin Roles
<号码> <角色名> <对称号码>           ← 角色分配
...
End Roles
Begin Samples 2 115                  ← 采样点：2 组(对称) 115 个样本
----- 0 -----                        ← 第 0 个样本
Ball 54.5 -36                        ← 球的位置
1 -50 0                              ← 1 号球员应该站的位置
2 -0.72 -12                          ← 2 号球员应该站的位置
...
End Samples
```

工作原理：当球在某个位置时，系统查找附近的采样点，用 DT 算法插值计算每个球员应该站的位置。

### 5.4 动作链（Action Chain）

**目录**：`src/chain_action/`

这是决定控球时做什么的系统（射门、传球、带球）。流程：

```
Bhv_ChainAction::execute()
    │
    ├─ ActionChainHolder：管理搜索
    │   ├─ ActionGenerator：生成候选动作
    │   │   ├── ActGen_Shoot        → 射门候选
    │   │   ├── ActGen_StrictCheckPass → 传球候选（上游严格校验）
    │   │   ├── ActGen_Cross        → 传中候选
    │   │   ├── ActGen_ShortDribble → 短带球候选
    │   │   └── ActGen_SelfPass     → 大力趟球候选
    │   │
    │   └─ FieldEvaluator：评估每个动作序列的得分
    │
    └─ 选择最高分的动作执行
```

关键文件：

| 文件 | 中文说明 |
|---|---|
| `action_chain_holder.cpp/h` | 动作链管理器 |
| `action_generator.h` | 动作生成器基类 |
| `field_evaluator.h` | 场面评估器基类 |
| `actgen_shoot.cpp/h` | 射门动作生成 |
| `actgen_strict_check_pass.cpp/h` | 传球动作生成（上游） |
| `actgen_cross.cpp/h` | 传中动作生成 |
| `actgen_short_dribble.cpp/h` | 短带球动作生成 |
| `actgen_self_pass.cpp/h` | 大力趟球动作生成 |
| `bhv_chain_action.cpp/h` | 动作链行为入口 |
| `sample_field_evaluator.cpp/h` | 场面评估实现 |

### 5.5 行为（Bhv）系统

**文件**：`src/bhv_*.cpp/h`

行为是执行具体动作的类，每个都有一个 `execute(PlayerAgent*)` 方法，返回 bool。

| 文件 | 触发场景 |
|---|---|
| `bhv_set_play.cpp` | 所有死球的总入口（Plone 修改过） |
| `bhv_set_play_kick_off.cpp` | 开球（Plone 修改过） |
| `bhv_set_play_kick_in.cpp` | 界外球（Plone 修改过） |
| `bhv_set_play_free_kick.cpp` | 直接任意球（Plone 修改过） |
| `bhv_set_play_indirect_free_kick.cpp` | 间接任意球（Plone 修改过） |
| `bhv_set_play_goal_kick.cpp` | 球门球 |
| `bhv_basic_move.cpp` | 比赛进行中、无球移动 |
| `bhv_basic_offensive_kick.cpp` | 比赛进行中、有球进攻 |
| `bhv_basic_tackle.cpp` | 铲球判断 |
| `bhv_goalie_basic_move.cpp` | 守门员移动 |
| `bhv_penalty_kick.cpp` | 点球 |

### 5.6 通讯系统

**文件**：`src/sample_communication.cpp/h`

球员之间通过 say 消息通讯，带宽很有限，每个周期只能说少量字节。消息类型（在 `sample_player.cpp` 构造函数中注册）：传球消息、拦截消息、守门员消息、越位线消息、防守线消息等。

### 5.7 视野与转头

**文件**：`src/neck_*.cpp/h`、`src/view_tactical.cpp/h`

- **Neck（脖子）**：控制球员转头看哪里
- **View（视野）**：控制视野策略（广角 / 窄角）

球员视野有限，需要主动转头获取信息，这是 RoboCup 里很关键的一环。

---

## 第六章　三个还在改的系统

这三块是迭代最活跃的地方，也是文档写得最细的地方。行为逻辑以本章为准，早期文档里的相关描述已经过时。

### 6.1 体力系统（StaminaManager）

> 本节是 S10 体力重构（B1→B1b→B2-R，共三批 29 场实测）之后的现状。早期文档里"my_inc × 1.7 / s_recover_mode"式的描述已过时，现在的入口逻辑完全不同。

**文件**：`src/stamina_manager.cpp/h`（核心）、`src/strategy.cpp`（`get_normal_dash_power` 主入口，约 1398 行）、`src/receiver_intelligence.cpp`（接球冲刺路径）。

架构是两层：底下是服务器原生的体力模型（stamina / effort / recovery，谁也改不了），上面是我们自己写的仿生管理 v4.0，塞了 7 套位置画像、无氧预算、疲劳债务、第二春、肾上腺素，花活不少。

历史上它出过大问题：全队被它压着跑不动。所以 S10 重构后只剩一条核心原则，**健康时让权**。服务器说这个球员从没跌破过崩溃线（`recovery()=1.0`）而且体力还有一半以上，那内部一切限速全部闭嘴，功率给满；只有真正伤过油箱的球员才归自研系统管。

#### 三个必须知道的阈值

后面所有逻辑都围着这三个数字转：

- **崩溃线**：体力率 0.30。低于它服务器开始衰减 effort（实际输出打折）和 recovery（恢复效率永久性下降）
- **recovery 一旦 <1.0（穿线一次）**：需要约 300-500 周期才能恢复，期间让权永久失效、球员全程走管理配速。这是"一次透支、半场废掉"的机制根源
- **recovery_min = 0.5** 是服务器硬地板（触底）：触到地板的球员实质瘫软（实测触底后位移 p50 仅 0.18，全队中位约 0.6）

#### 每周期功率决策树

下面是每个球员每周期选功率的完整路径（`strategy.cpp: get_normal_dash_power`）。第一遍读只看主干，括号里的细节第二遍再看：

```
① 球在我方禁区（门前救险）────────── 满功率直返，经 getSafetyDashPower 钳制
② 防线被穿(LINE_BREACH) / 越位回撤 ── is_urgent=true，落入 StaminaManager
② 自由球(20m内) / 得分机会 ────────── is_urgent=true，落入 StaminaManager
④ 常规 → getDashPowerRatio:
   【让权块】非紧急 && recovery=1.0 && 体力率>0.50:
       周期 3500-5500 且非落后 2+ → 阶段配速 0.82-0.95（唯一主动降速窗口）
       其余（开局/主攻/终场/落后2+）→ 1.0 满功率
   【管理路径】让权不满足（紧急/已穿线/体力≤50%）:
       紧急 → 肾上腺素（预算<0.3 且冷却好 → 满功率+债务+0.5，50周期冷却）
              否则满功率经 taper：<45%→0.85，<25%→0.65
       非紧急 → 模式机（NORMAL≈0.95 / CONSERVE 地板 0.32-0.60）
                × 体力微调 × 无氧预算修正 × 疲劳债务惩罚(≤-40%)
                × 阶段乘数 × 比分感知（落后2+ ×1.35，体力<45% 豁免）
                × 终场加成 → clamp 0.20-1.0
   → 出口统一 getSafetyDashPower 钳制（体力率<31% 才生效，防单次 dash 穿线）
```

#### 状态变量与半场重置

每球员一份状态，半场由服务器重置 stamina/recovery，我们同步重置内部 8 个字段消除"幻影疲劳"：无氧预算 sprint_budget（冲刺扣、休息回）、疲劳债务 fatigue_debt（连续冲刺累积、休息衰减，超阈值最多 -40% 功率）、第二春（重度疲劳后充分休息触发一次恢复脉冲）、肾上腺素冷却。冲刺的判定方式是"本周期 stamina 下降 >1.0"。

#### 实测成绩与已知边界

**实测成绩（B2-R 批 9 场，vs YuShan2023）**：巡航速度 p90 从 0.700（旧限速体系）→ **0.927（反超对手 0.923）**；失球 24.7 → **20.8**；触底 7.4 → 5.3 人次 / 场。

已知的边界，都是花过批次学费换来的：

1. **"落后 2+ 满功率"条款**：我们大比分落后是常态，满功率狂奔正是触底的唯一场景。曾在让权块加"落后低体力巡航 0.90"（B2-R2 批），因让权 / 管理双路径的行为迁移（省油 → recovery 保持 1.0 更久 → 更多周期暴露在其他高功率段）反而全面恶化，已精确回滚。教训：改任何功率档位前，先画出该体力区间的路径归属图（让权 / 管理 / 紧急各覆盖哪段），确认改动覆盖目标的全部路径。
2. 管理路径 0.50-0.45 区间存在 trail_burn ×1.35 空隙（护栏只豁免 <0.45），B2-R3 后手已定位未启动。
3. 接球路径（`receiver_intelligence.cpp`）的贴防冲刺没有出口 safety 钳制。
4. 门将不走本系统，见 6.2。

**版本基准**：`stamina_manager.cpp = fe14f53c`、`strategy.cpp = 1d976c5d`（B2-R 定稿版）。所有 S10 体力改动在宏 `FM_ENABLE_MOVE_FIX` 内、默认关，宏开构建命令见速查手册第 2 条。

### 6.2 门将（GK）

**文件**：`src/role_goalie.cpp`（状态机）、`src/bhv_goalie_basic_move.cpp`（站位与功率）。

#### 门将不走体力系统

门将完全不走 StaminaManager（画像里的 GK 参数对移动是死代码），有自己的功率函数 `getBasicDashPower`：低强度移动用 `staminaIncMax × recovery`（只花本周期能补回来的功率），满功率只留给真正危险的场景。

这套逻辑是全队最健康的功率设计，10 场实测门将 recovery 全程恒 1.0、从不触底。全队的功率体系可以参考它。

#### 每周期动作链

`role_goalie.cpp: execute`，按优先级：

```
可接球（球距<2.1m 且在我方禁区）→ doCatch          ← 扑救的最终形态
可踢球 → doKick（短传后卫 → 落后情境长传 → 清球）
否则 doMove 多状态机:
  State 0  飞扑 DIVE SAVE（最高优先）
  State 1  出击拦截（门将先到球且球在大禁区内）
  State 1b 追球（Bhv_GoalieChaseBall，受场地约束）
  State 1c 扑救后回位
  State 2  动态站位（getTargetPoint）
```

#### 飞扑的真相与 B5

飞扑（State 0）的触发条件是：球速 >1.7、球速方向正对球门（cos>0.45）、距门 <35m。实测 95% 的对手射门满足触发条件，飞扑一直在触发。

但触发之后，门将要从站位冲刺到球的路径上，而射门瞬间站位与球落点平均偏差 12.3m，球 9 周期到门线、门将极限位移 6.4m。结果：实测仅 11% 的射门球进入门将 2.2m 可接范围，34% 停在 2.2-3.5m"差一步"。

**飞扑代码没有 bug，是站位让它从不可达的位置出发。** S10-B5 修站位即修复飞扑，预期可接率 11% → ≥25%。

当前站位逻辑的三个缺陷（B5 立项依据，`getTargetPoint`）：

1. 对手持球时完全不外推（`existKickableOpponent` 分支直接用球当前点），退化为跟球 y 站位
2. 自由球时外推上限 5 周期（真实球飞行 9-13 周期，预测永远落后半程）
3. 连线基准点在门后 7m 中点，所有预测线被向门中心收缩。而对手 88% 射门是穿门斜射（起点 / 落点相关 -0.5）、专打远角，这个几何恰好永远站到远角对面

### 6.3 战术角色分工（TacticalContext）

**文件**：`src/tactical_context.cpp/h`、`src/fm_params.h`（角色门槛参数）

5.2 节讲的 Role 是编制（1 号永远门将、6 号永远后腰），这一节讲的 TacticalRole 是临时工种，每周期根据场上态势给 11 个人重新分配的动态职责。同一个 8 号球员，这一周期是接应、下一周期可能就变成前插。

这套东西是我们在上游骨架之上自己写的，也是全队"踢得像不像一个整体"的关键。

九个工种，从防守到进攻排：

| 角色 | 人话解释 |
|---|---|
| BALL_CHASER | 追球的人，全场最多一个，功率给满不商量 |
| PRESSER | 贴身逼抢持球对手 |
| COVER | 补位，队友上抢后替他守住身后的空间 |
| HOLD_POSITION | 守住自己的结构位置，别乱跑 |
| SUPPORT | 接应，无球跑向持球人周围，提供出球点 |
| RUNNER | 前插，往对方防线身后跑 |
| OVERLAP | 套边，边后卫沿着边路超车套上 |
| FINISH | 终结，冲进禁区抢点射门 |
| MARK | 盯人，贴住特定对手 |

**分配是去中心化的。** 没有总指挥逐个点名，每个球员只拿自己的本地感知独立算出"我现在该是什么工种"。这带来一个问题：11 个人各自算，怎么保证大家不吵起来？答案是把每条规则都写成确定性的，同样的局势输入，任何人算出来的分工都一致，天然收敛。

在去中心化系统里，任何"大家要商量一致"的东西都必须靠确定性规则，不能靠随机。

**角色如何变成跑位目标：偏移模型。** 工种不是抽象标签，它直接决定你往哪跑。目标点 = 你的阵型位置（5.3 节的 DT 插值点）+ 一个偏移，每个工种的偏移上限不同。这个上限表在 `getRoleMaxOffsetX/Y`（约 1523 行）：

- SUPPORT 只允许 ±8m、HOLD_POSITION 只有 ±2m，它们是安分工种，不许离阵型位置太远
- FINISH ±20、OVERLAP ±25、RUNNER ±15，进攻工种才给大偏移
- BALL_CHASER 基本不设限（追球是天职）

**角色并发上限（v14 Design B）。** 光有偏移上限还不够，如果 11 个人都判定自己该 FINISH，阵型就散架了。所以每个进攻工种都有编制数，且判定规则全队一致：FINISH 最多 2 人（9/10/11 号里离对方门最近的两个，第三人自动降为 SUPPORT）、RUNNER/OVERLAP 最多 2 人（只留位置最靠前的两个）、PRESSER 最多 3 人。

这套上限的另一面是降级瀑布：被挤出编制的人一律降为 SUPPORT。

**角色磁滞。** 角色每周期重算容易抖动（这周期 SUPPORT、下周期 COVER、再下周期 SUPPORT），所以有个 3 周期防抖：新角色要顶住旧角色 3 周期才能换，除非是追球这种紧急切换。实现在 `applyHysteresis`。

**体力系统怎么介入分工**：`canExecuteRole` / `hasStaminaForRole` 在分派高强度工种（RUNNER/OVERLAP）前会查无氧预算和疲劳债务，油箱见底的人不被派去冲刺（见 6.1）。反过来，门将恒为 HOLD_POSITION、无条件通过（见 6.2）。

**我们已经知道的病（S11 立项，动手前先读）**：这套分工在防守端工作良好，但进攻三区有问题。SUPPORT 的 ±8 钳制把接应者钉死在阵型位置周围，FINISH 编制只有前锋（7/8 号进攻中场永远拿不到终结工种），被降级的人全挤进 SUPPORT 又没有分离约束（多个 SUPPORT 目标点重叠，就是你在画面上看到的小范围抱团）。

量化后果：射门窗口 27% 的时刻 15m 内没有任何接应，窗口持球段只有 4% 最终形成射门。修复分三批（偏移放宽、新增窗口插入点、接应分离力），设计已立项未实施。如果你接手这块，先读代码把上面这套机制在脑中跑通，再动。

---

## 第七章　动手改代码

### 7.1 修改难度分级

| 难度 | 改什么 | 举例 |
|---|---|---|
| 零风险 | 只动 `data/formations-dt/*.conf` 站位坐标 | 让中锋站得更靠前 |
| 低风险 | 调 `strategy.cpp` 里的阈值参数 | 体能恢复阈值、跑动速度 |
| 中风险 | 新建 / 改 Role、改行为逻辑 | 新建一个"超级前锋"角色 |
| 高风险 | 改 `chain_action/` 决策逻辑 | 加新的动作生成器 |

任何改动跑满 10 场回归、用 KPI 对比验证后再决定是否保留（见速查手册第 3、4 条）。规矩本身在第二章。

### 7.2 示例 1：调整球员站位（零代码）

**目标**：让中锋（11 号）在进攻时站得更靠前。

打开 `data/formations-dt/offense-formation.conf`，找到球的样本点，修改 11 号坐标。比如球在 (54.5, 0) 的样本，原来：

```
11 45.6 -1.65
```

改为更靠前：

```
11 50.0 -1.65
```

同样在 `normal-formation.conf` 中也可以调整。**验证**：`make` 后运行比赛观看效果。

### 7.3 示例 2：调整巡航功率（改画像参数）

**目标**：让某个位置的球员巡航更快或更省（消耗更多 / 更少体能）。

注意：旧版教程里的 `my_inc * 1.7` / `s_recover_mode` 代码已不存在。现在的功率决策全部走 6.1 节的决策树，改参数前先读那一节。

打开 `src/stamina_manager.cpp` 构造函数（约 50 行起），有 7 套位置画像（GK/CB/SB/DM/OH/SF/CF），每套 26 个参数。改巡航功率就动对应画像的：

```cpp
/* 常规功率 */ 0.72,     // ← NORMAL 模式的基准比率（M_profiles[4] OH 的例子）
```

**提醒**：宏 `FM_ENABLE_MOVE_FIX` 开启时 NORMAL 模式实际取的是 `sprint_power`（见 L689 附近的 #ifdef 注释），且健康球员根本不走画像（让权）。所以调画像只影响体力 ≤50% 或已穿线的球员。想调健康球员的速度，改 6.1 决策树里的让权值，而不是画像。

### 7.4 示例 3：修改节能地板（conserve 地板）

**目标**：调整"体力低于多少开始深度节能"。

旧版的 `s_recover_mode` / `0.5` 阈值已不存在。现行逻辑在 `stamina_manager.cpp` 的 `computeDashPowerRatio`：

```cpp
// S10-B1: 节能地板抬到崩溃线之上
const double conserve_thr = std::max( p.conserve_threshold, 0.32 );   // ← 这个 0.32
```

- `conserve_thr` 之下进入 CONSERVE 模式（功率 0.35-0.60），之上走 NORMAL（≈0.95）
- 不要把地板抬太高（比如 >0.45），那等于全队提前减速，p90 会掉；也不要低于 0.30，崩溃线以下 server 会衰减 effort/recovery，省不出油还伤恢复
- 改完按速查手册第 3 条跑 10 场回归，对比三个数：巡航速度分位（p90，怎么算见 2.4）、失球、触底人次（recovery 碰到 0.5 地板的球员数，每场数一遍）。有哪个数不会算，回第二章照口径抄

### 7.5 示例 4：修改铲球判断逻辑

**目标**：让球员更积极铲球。

打开 `src/bhv_basic_tackle.cpp`：

```cpp
bool Bhv_BasicTackle::execute( PlayerAgent * agent )
{
    const WorldModel & wm = agent->world();
    // 铲球条件：自己踢不到球、球距离自己 3 米内、有对手能踢到球
    if ( ! wm.self().isKickable()
         && wm.ball().distFromSelf() < 3.0   // ← 改这个，比如 3.0 → 4.5
         && wm.existKickableOpponent() )
    {
        // 执行铲球
    }
}
```

**修改**：把距离阈值从 `3.0` 改到 `4.5`，球员会在更远的距离尝试铲球。

### 7.6 示例 5：创建一个简单的自定义角色

**目标**：创建一个"超级前锋"角色，有球时优先射门。

**第 1 步**：创建 `src/role_super_forward.h`

```cpp
#ifndef ROLE_SUPER_FORWARD_H
#define ROLE_SUPER_FORWARD_H

#include "soccer_role.h"

class RoleSuperForward : public SoccerRole {
public:
    static const std::string NAME;
    static SoccerRole::Ptr create() {
        return SoccerRole::Ptr(new RoleSuperForward());
    }
    static const std::string& name() { return NAME; }
    virtual bool execute(rcsc::PlayerAgent* agent);
private:
    void doKick(rcsc::PlayerAgent* agent);
    void doMove(rcsc::PlayerAgent* agent);
};

#endif
```

**第 2 步**：创建 `src/role_super_forward.cpp`

```cpp
#include "role_super_forward.h"
#include "bhv_chain_action.h"
#include "bhv_basic_offensive_kick.h"
#include "bhv_basic_move.h"
#include "bhv_strict_check_shoot.h"

#include <rcsc/player/player_agent.h>
#include <rcsc/player/debug_client.h>
#include <rcsc/common/logger.h>

using namespace rcsc;

const std::string RoleSuperForward::NAME("SuperForward");

bool RoleSuperForward::execute(PlayerAgent* agent) {
    bool kickable = agent->world().self().isKickable();
    if (agent->world().existKickableTeammate()
        && agent->world().teammatesFromBall().front()->distFromBall()
           < agent->world().ball().distFromSelf()) {
        kickable = false;
    }
    if (kickable) { doKick(agent); }
    else          { doMove(agent); }
    return true;
}

void RoleSuperForward::doKick(PlayerAgent* agent) {
    // 在前场（x > 0）优先尝试射门
    if (agent->world().self().pos().x > 0.0
        && Bhv_StrictCheckShoot().execute(agent)) {
        return;
    }
    if (Bhv_ChainAction().execute(agent)) { return; }
    Bhv_BasicOffensiveKick().execute(agent);
}

void RoleSuperForward::doMove(PlayerAgent* agent) {
    // 无球时比默认位置更靠前 5 米（但不能越过越位线）
    Vector2D home_pos = Strategy::i().getPosition(agent->world().self().unum());
    home_pos.x += 5.0;
    if (home_pos.x > agent->world().offsideLineX() - 1.0) {
        home_pos.x = agent->world().offsideLineX() - 1.0;
    }
    double dash_power = Strategy::get_normal_dash_power(agent->world());
    Body_GoToPoint(home_pos, 0.5, dash_power).execute(agent);
    agent->setNeckAction(new Neck_TurnToBallOrScan());
}
```

**第 3 步**：注册角色。打开 `src/strategy.cpp`，添加 include 与注册：

```cpp
#include "role_super_forward.h"
// 在构造函数中 M_role_factory 处：
M_role_factory[RoleSuperForward::name()] = &RoleSuperForward::create;
```

**第 4 步**：在阵型中使用。打开 `data/formations-dt/normal-formation.conf`，把 11 号角色改为 `SuperForward`：

```
11 SuperForward 0
```

**第 5 步**：把新文件加入编译。编辑 `src/subdir.mk`，在 Player_Obj 部分添加 `role_super_forward.o`。

**第 6 步**：`make` 编译。

### 7.7 示例 6：添加新的动作生成器（高级）

**目标**：增加一个"回传"动作生成器，让球员在无法进攻时考虑回传。

这需要修改 `src/chain_action/`：

1. 创建 `actgen_back_pass.cpp/h`（参考 `actgen_direct_pass.cpp`）
2. 在 `sample_player.cpp` 的 `createActionGenerator()` 中注册新生成器
3. 在 `subdir.mk` 中添加编译

这个修改比较复杂，建议在理解动作链系统（5.4 节）后再尝试。

---

## 速查手册

> 命令默认在 Ubuntu（虚拟机）里跑；Windows 侧只做 KPI 对比与文件编辑。路径请按你自己的环境替换。

### 常用命令

**1. 编译（默认稳定版）**

```bash
cd agent2d_改编
make clean && make
```

产物输出到 `../Agent-EXE/`，包含 `agent_Player`（×11 名球员，用 `start` 脚本按号码拉起）、`agent_Coach`、`agent_Trainer`。

**2. 开启实验特性编译（可选，研究用）**

实验特性用编译宏隔离，默认关闭：

```bash
make CPPFLAGS='-std=c++11 -O -Wall -W -pipe -MMD -MP -MF "$(@:%.o=%.d)" -MT "$(@:%.o=%.d)" -MT "$@" -DFM_ENABLE_OPPONENT_ADAPTATION'   # 对手自适应
make CPPFLAGS='-std=c++11 -O -Wall -W -pipe -MMD -MP -MF "$(@:%.o=%.d)" -MT "$(@:%.o=%.d)" -MT "$@" -DFM_ENABLE_MOVE_FIX'               # S10 移动/体力重构（当前主力实验线，6.1/6.2 节的全部行为=此宏开启）
```

其他 `FM_ENABLE_*` 宏的含义见对应模块头文件注释。开启后记得把新二进制同步到回归用的 EXE 目录（见下）。**回滚任何实验 = 纯 `make clean && make`（宏关重编）。**

**3. 跑回归测试（验证你改动的"标准动作"）**

```bash
cd tools
./run_regression.sh 1  ~/smoke_test       # 先冒烟 1 场，确认能跑
./run_regression.sh 10 ~/batch_xx         # 正式 10 场（服务器自启自退，回放+日志自动归档）
```

- 配置都在 `tools/match_env.sh`：我方 EXE 目录、对手命令、内存门槛等
- **断点续跑**：某场已有 `match_log.json` 会自动跳过；中途 Ctrl-C 也只清理进程，重跑即续
- 每次 `make` 出新二进制后，先把 `agent_Player` / `agent_Coach` 拷到 `match_env.sh` 里 `TEAM_DATA_DIR` 指向的目录，再跑回归

**4. 对比两批 KPI（Windows 侧）**

```bash
python tools/compare_batches.py <旧批次目录> <新批次目录>
```

输出控球率、持球中位、失球、射门等核心指标的前后对比，是保留或回退的依据。

**5. 版本与改动查看**

```bash
git log --oneline -20     # 看开发历史
git status                # 看当前未提交改动
git diff                  # 看具体改了什么
```

**6. 单场手动观赛**（想用 monitor 看球）

参考 `README.md` 的"构建与运行"，或把仓库里的 `start_match_auto.sh` 拷到虚拟机按说明使用。

### 调试技巧

在 `config.h` 中取消注释需要调试的宏：

```cpp
#define DEBUG_PRINT           // 打印调试信息
// #define DEBUG_PRINT_PASSER  // 只打印传球相关
```

重新 `make` 后，球员会输出调试日志。在 rcssmonitor 中可以看到球员看到的 debug 信息（圆圈、线条、文字标签）。球员运行时生成的日志文件记录每个周期的决策过程，可以用文本编辑器查看。

### 常用代码

```cpp
const WorldModel& wm = agent->world();

// 球的信息
wm.ball().pos()          // 球的位置（二维向量）
wm.ball().vel()          // 球的速度
wm.ball().distFromSelf() // 球离自己的距离

// 自己的信息
wm.self().pos()           // 自己的位置
wm.self().unum()          // 自己的号码（1-11）
wm.self().isKickable()    // 是否踢得到球
wm.self().stamina()       // 当前体能
wm.self().goalie()        // 是否是守门员

// 比赛模式
wm.gameMode().type()      // 当前模式
// GameMode::PlayOn       → 比赛进行中
// GameMode::BeforeKickOff → 开球前
// GameMode::KickOff_     → 开球
// GameMode::KickIn_      → 界外球
// GameMode::GoalKick_    → 球门球
// GameMode::CornerKick_  → 角球

// 拦截信息
wm.interceptTable()->selfReachCycle()      // 自己多少周期能碰到球
wm.interceptTable()->teammateReachCycle()  // 队友多少周期
wm.interceptTable()->opponentReachCycle()  // 对手多少周期

// 战术信息
Strategy::i().getPosition(unum)    // 获取某个球员的战术位置
Strategy::i().getSituation()       // 当前局势（进攻 / 防守 / 正常）
```

执行动作：

```cpp
// 走到目标点
Body_GoToPoint(target, dist_threshold, dash_power).execute(agent);

// 拦截球
Body_Intercept().execute(agent);

// 踢球到目标点（最大力量）
Body_KickOneStep(target, speed).execute(agent);

// 转向球
Body_TurnToBall().execute(agent);

// 设置转头动作
agent->setNeckAction(new Neck_TurnToBallOrScan());

// 设置视野
agent->setViewAction(new View_Tactical());
```

### 场地与禁区坐标

**球场坐标**

以球场中心发球点 (0,0) 构建 xy 轴划分左右半场。球场有效边界为 x 轴从左到右 -52.5 至 52.5（球场长 105 米，半长 52.5），y 轴从上到下 -34.0 至 34.0（球场宽 68 米，半宽 34.0）。球门向场外凸出约 2 米（门柱位于 x=±52.5，网底约 x=±54.5），但有效比赛区域不超过 ±52.5 / ±34.0。

**球门坐标**

左半场球门上下坐标为 (-52.50, 7.50) 至 (-52.50, -7.50)，左右坐标为 (-52.50, 0.00) 至 (-54.50, 0.00)。右半场球门上下坐标为 (52.50, 7.50) 至 (52.50, -7.50)，左右坐标为 (52.50, 0.00) 至 (54.50, 0.00)。

**球队阵型文件说明**

阵营文件中球队默认位于左半场，按左半场坐标进行更改。

**守门员禁区说明**

大小禁区皆为正方向，禁区坐标以左上角开始顺时针依次排列：

```
左侧大禁区 (-52.50, -20.00) (-36.00, -20.00) (-36.00, 20.00) (-52.50, 20.00)
左侧小禁区 (-52.50,  -9.00) (-47.00,  -9.00) (-47.00,  9.00) (-52.50,  9.00)
右侧大禁区 ( 52.50, -20.00) ( 36.00, -20.00) ( 36.00, 20.00) ( 52.50, 20.00)
右侧小禁区 ( 52.50,  -9.00) ( 47.00,  -9.00) ( 47.00,  9.00) ( 52.50,  9.00)
```

注：原文此处左侧大禁区第四个点写作 (36.00, 20.00)，漏了负号，按顺时针闭合应为 (-36.00, 20.00)。

---

## 四周路线图

```
第1周  □ 理解 RoboCup 2D 概念，能编译运行比赛
       □ 通读第二章（改代码的规矩）
       □ 完成示例 1、2

第2周  □ 深入理解 Strategy（战术切换、阵型加载）
       □ 深入理解 Role 系统 + 战术角色分工（5.2 / 6.3）
       □ 完成示例 3、4

第3周  □ 理解 ActionChain 系统（动作生成和评估）
       □ 理解 Behavior 系统 + 体力系统（6.1）+ 门将（6.2）
       □ 完成示例 5

第4周  □ 理解通讯系统、阵型 DT 算法
       □ 跑一整轮"改动 → 回归 → 判读 → 处置"
       □ 尝试修改动作链（示例 6）

第5周+ □ 阅读 librcsc 库代码，理解底层 API
       □ 从「这是什么队」的三个短板里挑一个立项，走完自己的第一批实验
       □ 优化、调试、比赛
```

---

## 附录：许可证速查（为什么这对你重要）

这支队不是从零写的。基线是 agent2d（Helios，GPL），拦截模块移植自 WrightEagle（BSD），你自己写的每一行也自动获得版权。推到 GitHub/Gitee 之前不搞清许可证，等于带债上路。这里只讲必须懂的，细节去查原文。

**两大阵营**：宽松型（MIT、BSD、Apache）几乎只要求"保留我的版权声明"，闭源、商用都随你；传染型（GPL 家族）要求**分发**时以相同许可证开放整个衍生作品。分界线就是"分发"。公开仓库、发二进制都算，自己内部用不算（例外：AGPL 连网络服务都算）。

主流许可证一句话版：

- **MIT**：保留版权声明即可，其他随便。最短最常用。
- **BSD-3**：MIT + 一条"不得用原作者名义做背书"。WrightEagle 的 LICENSE 属于这族。
- **Apache-2.0**：MIT 级宽松 + 显式专利授权 + 修改声明 + NOTICE 文件。企业最爱，专利条款最明确。
- **GPL-3**：分发即须以 GPL 开源全部衍生作品、附完整源码、标注修改。传染性最强，自带专利授权。
- **GPL-2**：同思路，但**不兼容 Apache-2.0**（专利条款冲突），细节坑比 3 多。
- **LGPL**：弱化的 GPL，专为库设计——别人可以闭源链接你的库，但库本身的修改必须开源。rcssserver/librcsc 是这族。
- **AGPL**：GPL + "网络服务也算分发"，堵 SaaS 漏洞，比赛代码用不上但要认识。
- **MPL-2.0**：文件级传染——改过的 MPL 文件必须开源，可以和闭源文件混编。想保持核心开源又不想传染全项目的折中选择。
- **CC 系列（CC-BY 等）不适合代码**，那是给文档和数据的；给代码选 CC 是经典错误。

**Plone 的实际处境（2026-08 就地取证）**：基线 `src/` 所有文件头是 Hidehisa AKIYAMA 的 **GPL v3 or later**，整个 Plone 作为衍生作品，开源时**只能选 GPL-3 兼容的许可证**，没有自由度；WrightEagle 部分是 BSD，义务是保留其版权声明（`we_intercept` 头部的 "Ported from WrightEagle BASE SOURCE CODE RELEASE 2016" 就是正确姿势，开源时原样保留）；`rcsc/` 目录快照内没带许可证文件，其上游 librcsc 属 LGPL 族，正式开源前向 Helios 上游确认一下副本身份。

**建议的做法**：整体以 GPL-3.0-or-later 发布；仓库根放完整 GPL-3 文本；README 里写清楚三个来源（Helios 基线 / WrightEagle 移植 / Plone 自研）各自的版权与许可证；自研文件的版权头统一为 Plone 版权 + GPL-3，移植文件保留原声明 + 移植说明。GitHub 和 Gitee 同步同一份，别两边不同版本。


---

本指南基于 agent2d / HELIOS 架构二次开发的 Plone 球队。原始项目版权归 Hidehisa AKIYAMA 及其他贡献者所有。文中的对比与数据都来自我们自己 2026 年 8 月的实测回归；方法不一定是最优的，但每一条都是跑过比赛验证过的。
