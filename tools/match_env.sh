#!/bin/bash
#=======================================================
# match_env.sh — 回归测试配置（被 run_one_match.sh / run_regression.sh source）
# 路径默认值按实际比赛环境（start_match_simple.sh 中的真实路径）填写。
# 清理策略：setsid 进程组整组杀（与二进制命名无关），pkill 仅作兜底。
# 中文：配置文件。进程清理用进程组，避免按名字 pkill 杀不干净导致泄漏。
#=======================================================

# --- 我方球队 ---
# 中文：─── 我方球队 ───
# 比赛用 EXE 目录（含 ./s、./start 与球员二进制）。
# 注意：make 出新二进制后记得同步拷贝到这个目录再跑回归。
# 中文：编译后把新二进制同步过来
TEAM_DATA_DIR="/home/huangdou/桌面/2D/Agent-EXE"

# --- 对手 ---
# 中文：─── 对手 ───
# 一条完整命令拉起对手全队（与手动比赛时完全一致的调用方式）。
# 中文：与手动比赛一致的对手启动命令
OPP_CMD='cd "/home/huangdou/桌面/2D/autotest2d-master2024/autotest2d-master/teams/YuShan2023_正式" && ./start.sh'

# --- 服务器 ---
# 中文：─── 服务器 ───
SERVER_BIN="rcssserver"
SERVER_PORT=6000

# --- 资源保护（VM 安全核心） ---
# 中文：─── 资源保护 ───
MIN_MEM_MB=900          # 每场开打前 MemAvailable 低于此值则中止（MB）
SPAWN_INTERVAL=2        # 球员进程拉起间隔（秒）——禁止 0，防瞬时内存尖峰
MATCH_TIMEOUT=1000      # 单场硬超时（秒）：6000 周期 × 0.1s=600s + 冗余
COOLDOWN=10             # 两场之间的冷却（秒），让系统回收
MAX_TEAM_PROCS=40       # 我方进程组进程数自保护上限（12 进程正常，>40 异常）

# --- 日志 ---
# 中文：─── 日志 ───
# 每场结束后只收集这一个（教练 MatchLogger 自动写在其运行目录）。
# .rcg/.rcl 由服务器直接写在比赛目录（服务器 cwd=比赛目录），无需收集。
# plone.csv / debug_log.txt 由你的分析脚本生成，本套件不碰。
# 中文：只收教练自动产出；回放留在比赛目录；不碰手动分析文件
COACH_LOG="match_log.json"
