#!/bin/bash
#=======================================================
# run_one_match.sh — 单场完整生命周期（VM 安全版 v2）
# 用法: ./run_one_match.sh <输出目录>
#
# v2 修正（对照真实比赛环境复查后）：
#   1. 双方球队均用 setsid 放入独立进程组——清理时整组杀，
#      不再依赖"按二进制名 pkill"（对手 cmdline 可能不含路径串，
#      按名杀不净会泄漏累积，正是旧脚本死机根因之一）；
#   2. rcssserver 的 cwd = 比赛目录 → .rcg/.rcl 自动落在该目录，
#      供手动分析（plone.csv/debug_log.txt 由你的脚本另行生成）；
#   3. 只收集教练自动写的 match_log.json，不动其他文件；
#   4. 服务器每场自启自退（打完全场自动退出 = 结束信号）。
# 中文：单场生命周期：清残留→起服务器(日志落比赛目录)→错峰拉双队
#       (独立进程组)→等服务器退出→整组清理→收教练日志。
#=======================================================
set -u
SCRIPT_DIR=$(cd "$(dirname "$0")" && pwd)
source "$SCRIPT_DIR/match_env.sh"

OUT_DIR_ARG="${1:?用法: run_one_match.sh <输出目录>}"
mkdir -p "$OUT_DIR_ARG"
OUT_DIR=$(cd "$OUT_DIR_ARG" && pwd)   # 绝对路径，后续 cd 不受影响

SERVER_PID=""
TEAM_PGID=""
OPP_PGID=""

kill_group() {
    # 整组温和终止 → 强杀（与进程名无关）
    # 中文：按进程组清理，与二进制命名无关
    local pgid="$1"
    [ -z "$pgid" ] && return 0
    kill -TERM -- -"$pgid" 2>/dev/null
    sleep 2
    kill -KILL -- -"$pgid" 2>/dev/null
    return 0
}

cleanup() {
    kill_group "$TEAM_PGID"
    kill_group "$OPP_PGID"
    [ -n "$SERVER_PID" ] && kill -TERM "$SERVER_PID" 2>/dev/null
    sleep 2
    [ -n "$SERVER_PID" ] && kill -KILL "$SERVER_PID" 2>/dev/null
    # 兜底：万一 setsid 不可用退化为普通后台进程，按名清一遍
    # 中文：兜底 pkill（仅在进程组失效时起作用）
    pkill -KILL -x rcssserver 2>/dev/null
    pkill -KILL -x rcssmonitor 2>/dev/null
    return 0
}
trap cleanup EXIT INT TERM

# --- 0) 开打前清残留 + 内存门槛 ---
# 中文：─── 清残留 + 内存门槛 ───
echo "[match] 清理环境残留（rcssserver/monitor）..."
pkill -TERM -x rcssserver 2>/dev/null; sleep 1
pkill -KILL -x rcssserver 2>/dev/null
pkill -KILL -x rcssmonitor 2>/dev/null

MEM_AVAIL=$(awk '/MemAvailable/ {print int($2/1024)}' /proc/meminfo)
echo "[match] 可用内存: ${MEM_AVAIL}MB (门槛 ${MIN_MEM_MB}MB)"
if [ "${MEM_AVAIL:-0}" -lt "$MIN_MEM_MB" ]; then
    echo "[match] ✗ 内存不足，中止本场（避免 VM 死机）"
    exit 2
fi

# --- 1) 启动 rcssserver（无 monitor；cwd=比赛目录 → rcg/rcl 落这里） ---
# 中文：─── 启动服务器（headless，日志写比赛目录）───
echo "[match] 启动 $SERVER_BIN（回放将写入 $OUT_DIR）..."
( cd "$OUT_DIR" && exec "$SERVER_BIN" ) > "$OUT_DIR/server_stdout.log" 2>&1 &
SERVER_PID=$!
if ! timeout 30 bash -c \
    "until (echo > /dev/tcp/127.0.0.1/$SERVER_PORT) 2>/dev/null; do sleep 1; done"; then
    echo "[match] ✗ 服务器 30s 内未就绪（见 $OUT_DIR/server_stdout.log）"
    exit 3
fi
echo "[match] ✓ 服务器就绪 (pid=$SERVER_PID)"

# --- 2) 错峰拉起我方全队（独立进程组：1=门将, 2..11=球员, 12=教练） ---
# 中文：─── 错峰拉起我方全队（setsid 独立进程组）───
if [ ! -x "$TEAM_DATA_DIR/start" ]; then
    echo "[match] ✗ $TEAM_DATA_DIR/start 不存在或不可执行（检查 match_env.sh）"
    exit 4
fi
setsid bash -c "
    cd '$TEAM_DATA_DIR' || exit 1
    for n in 1 2 3 4 5 6 7 8 9 10 11 12; do
        ./start 127.0.0.1 ./ \$n &
        sleep $SPAWN_INTERVAL
    done
    wait
" > "$OUT_DIR/team_spawn.log" 2>&1 &
TEAM_PGID=$!
echo "[match] ✓ 我方全队已拉起 (pgid=$TEAM_PGID)"

# --- 3) 拉起对手（独立进程组；命令与手动比赛一致） ---
# 中文：─── 拉起对手（setsid 独立进程组）───
setsid bash -c "$OPP_CMD" > "$OUT_DIR/opp_spawn.log" 2>&1 &
OPP_PGID=$!
echo "[match] ✓ 对手命令已发出 (pgid=$OPP_PGID)"

# --- 4) 等待比赛结束（服务器自然退出 = 全场结束；半场不退出） ---
# 中文：─── 等待比赛结束 ───
ELAPSED=0
while kill -0 "$SERVER_PID" 2>/dev/null; do
    sleep 5
    ELAPSED=$((ELAPSED + 5))
    if [ "$ELAPSED" -ge "$MATCH_TIMEOUT" ]; then
        echo "[match] ⚠ 达到单场超时 ${MATCH_TIMEOUT}s，强制结束"
        break
    fi
    # 进程失控自保护：我方进程组进程数异常时终止
    # 中文：进程数自保护
    NPROC=$(ps -o pid= -g "$TEAM_PGID" 2>/dev/null | wc -l)
    if [ "${NPROC:-0}" -gt "$MAX_TEAM_PROCS" ]; then
        echo "[match] ⚠ 我方进程组异常 ($NPROC 进程)，强制结束"
        break
    fi
done
echo "[match] 比赛结束 (用时 ${ELAPSED}s)"

# --- 5) 清理 + 收集教练日志（rcg/rcl 已在比赛目录） ---
# 中文：─── 清理 + 收集教练日志 ───
sleep 3   # 等教练日志落盘
cleanup
sleep 1
if [ -s "$TEAM_DATA_DIR/$COACH_LOG" ]; then
    mv "$TEAM_DATA_DIR/$COACH_LOG" "$OUT_DIR/" && echo "[match] ✓ 收集 $COACH_LOG"
fi

echo "[match] ✓ 本场完成: $OUT_DIR"
echo "[match]   回放(.rcg/.rcl)与服务器输出已在该目录，可手动分析"
exit 0
