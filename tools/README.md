# 回归测试套件（VM 安全版 v2）— tools/

## 为什么安全（旧脚本导致 VM 死机的根因与对策）

| # | 旧脚本问题 | 后果 | 新脚本对策 |
|---|---|---|---|
| 1 | 假设 rcssserver 常驻，循环 10 场不重启服务器 | 第 2 场起 24 个球员进程无限重连自旋，CPU/内存打满 | 每场自起服务器，打完全场服务器自动退出 = 结束信号 |
| 2 | 零进程清理 / 按二进制名 pkill 杀不净 | 进程逐场泄漏累积 | **setsid 进程组**：我方、对手各成一组，整组终止，与进程命名无关 |
| 3 | 瞬时拉起 12+ 进程 | 内存尖峰过载 | 球员 2s 错峰拉起；每场前查 MemAvailable <900MB 直接中止 |

## 文件

- `match_env.sh` — 配置。**默认值已按真实比赛环境填写**（Agent-EXE / YuShan2023_正式）
- `run_one_match.sh <输出目录>` — 单场完整生命周期
- `run_regression.sh [N=10] [输出目录]` — 顺序跑 N 场，断点续跑、场间冷却
- `compare_batches.py <批次A> <批次B>` — KPI 对比（Windows 也可跑）

## 日志产出（每场比赛目录内）

| 文件 | 来源 |
|---|---|
| `*.rcg` / `*.rcl` | rcssserver（cwd=比赛目录）→ **供你的手动分析脚本使用** |
| `match_log.json` | 我方教练自动产出（比赛结束自动收集） |
| `server_stdout.log` / `team_spawn.log` / `opp_spawn.log` | 启动诊断用 |
| `plone.csv` / `debug_log.txt` | **你的分析脚本生成，本套件不碰** |

## 首次使用（Ubuntu VM）

1. 确认 `match_env.sh` 里的路径正确（已预填你的真实路径）：
   - `TEAM_DATA_DIR=/home/huangdou/桌面/2D/Agent-EXE`
   - `OPP_CMD='cd .../YuShan2023_正式 && ./start.sh'`（与手动比赛完全一致的调用）
2. **make 出新二进制后，先拷贝到 Agent-EXE 目录**再跑回归（回归用的是该目录的版本）
3. 冒烟一场，确认链路：
   ```bash
   cd agent2d_改编/tools
   ./run_regression.sh 1 ~/smoke_test
   ```
4. 正式跑批次：
   ```bash
   ./run_regression.sh 10 ~/batch_b2b3
   ```
5. 中断随时 Ctrl-C（清理进程组）；重跑同一输出目录自动跳过已完成场次。
6. 拷回 Windows 对比 KPI：
   ```
   python tools/compare_batches.py "D:/下载/FM/日志" "D:/下载/FM/batch_b2b3"
   ```

## VM 使用建议（防死机）

- 回归脚本无 GUI；跑批期间不需要 monitor，别额外开
- VM 内存 ≥4G；只有 2G 就把 `MIN_MEM_MB` 降到 600、场次减到 5
- 跑批期间宿主机（Windows）别跑大任务

## KPI 验收线（compare_batches.py 底部也会打印）

| 指标 | 2026-08-16 基线 | 目标 |
|---|---|---|
| 持球中位周期 | 5 | ≥15 |
| CF均x（我方持球时） | +3.2 | ≥+15 |
| 最近防距（对手持球） | 9.9m | <6m |
| 最近防距（失球时） | 13.4m | <8m |
| 快转失球（10 场） | 133 | 减半 |
