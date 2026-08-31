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
# S11：支持临时换主队（三方矩阵 C 用基线当主队时覆盖）：
#   export TEAM_DATA_DIR_OVERRIDE="<基线exe目录>" 后再跑 run_one_match.sh
TEAM_DATA_DIR="${TEAM_DATA_DIR_OVERRIDE:-/home/huangdou/桌面/2D/Agent-EXE}"

# --- 对手 ---
# 中文：─── 对手 ───
# 一条完整命令拉起对手全队（与手动比赛时完全一致的调用方式）。
# S11：支持临时覆盖对手命令（本文件 source 时会无条件重赋 OPP_CMD，
# 直接 export OPP_CMD 无效——必须用 OPP_CMD_OVERRIDE）：
#   export OPP_CMD_OVERRIDE='cd "<对手目录>" && ./start.sh' 后再跑 run_one_match.sh
# 中文：与手动比赛一致的对手启动命令；覆盖变量见上
_DEFAULT_OPP_CMD='cd "/home/huangdou/桌面/2D/autotest2d-master2024/autotest2d-master/teams/YuShan2023_正式" && ./start.sh'
OPP_CMD="${OPP_CMD_OVERRIDE:-$_DEFAULT_OPP_CMD}"

# --- 对手 B（基线陪练，S11-0 建制：每批双对手 10+10） ---
# 中文：─── 对手 B：基线 zhangguanhua（agent2d_source 原件+当前 conf+旧体力）───
# 用法：run_one_match.sh source 前先 export OPP_CMD_BASELINE，或手动替换
# OPP_CMD 后 source 本文件。基线 exe 目录按 VM 实际路径调整（占位）。
# 中文：基线陪练常驻配置；路径为占位，VM 上按 zhangguanhua 实际目录改
OPP_CMD_BASELINE='cd "/home/huangdou/桌面/2D/autotest2d-master2024/autotest2d-master/teams/zhangguanhua" && ./start.sh'
# 对手 B 的日志侧（analyze.bat 分流用）：yushen | plone
# 中文：跑基线时日志放 日志/plone，跑 YuShan 放 日志/yushen
OPP_LOG_SIDE_DEFAULT='yushen'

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
