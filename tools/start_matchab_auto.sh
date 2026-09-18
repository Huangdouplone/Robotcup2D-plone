#!/bin/bash

# 一键启动 RoboCup 2D 比赛（自动收尾版）——自我对拍 A/B 专用（不退化门槛）
# 用途：新版构建（主队） vs golden 快照（对手）——同一球队的两个版本互打，
#       用于检测"越改越差"：新版若打不过 golden，即为退化，该批默认回退。
#
# 使用前置：
#   1) 归档 golden：把某个稳定构建的球队目录整体复制到 GOLDEN_TEAM_DIR
#      （例：cp -r ~/桌面/2D/Agent-EXE ~/桌面/2D/golden/S10_20260830）
#      注意：golden 目录里必须有与新版同结构的启动脚本 ./s 与二进制。
#   2) 主队 OUR_TEAM_DIR 用当前 Agent-EXE（即刚 make 出的新版）。
#   3) 打完在 Windows 侧用 LogAnalyzer3 生成两侧 csv，比较净胜球：
#      净胜球 ≥ 0（5 场均值）→ 不退化通过；≤ -2 球/场 → 退化，回退该批。
#
# 中文：自我对拍脚本；新版 vs golden 快照；结束自动清理。

set -e

# ---------- 配置区（按需修改） ----------
LOG_DIR="/home/huangdou/桌面/赛程/日志"
OUR_TEAM_DIR="/home/huangdou/桌面/2D/Agent-EXE"
GOLDEN_TEAM_DIR="/home/huangdou/桌面/2D/golden/CURRENT"   # ← 每采纳一批后更新此目录

# 进程清理模式（两端都是自己的构建，二进制同名，清理时一并回收）
OUR_KILL_PATTERN="agent_Player|agent_Coach"
OPP_KILL_PATTERN="agent_Player|agent_Coach"

POLL=5             # 比赛状态检测间隔（秒）
# ----------------------------------------

echo "=== 自我对拍：新版(主队) vs golden(对手) ==="
echo "主队: $OUR_TEAM_DIR"
echo "对手: $GOLDEN_TEAM_DIR"
echo "比赛结束后自动关闭所有程序；Ctrl+C 可随时安全停止"
echo ""

check_path() {
    if [ ! -d "$1" ]; then
        echo "❌ 错误：路径不存在 - $1"
        exit 1
    fi
    echo "✅ 路径检查通过: $1"
}

check_cmd() {
    if ! command -v "$1" >/dev/null 2>&1; then
        echo "❌ 错误：未找到命令 - $1，请先安装"
        exit 1
    fi
    echo "✅ 命令检查通过: $1"
}

echo "1/4 检查路径..."
check_path "$LOG_DIR"
check_path "$OUR_TEAM_DIR"
if [ ! -d "$GOLDEN_TEAM_DIR" ]; then
    echo "❌ 错误：golden 快照目录不存在 - $GOLDEN_TEAM_DIR"
    echo "   请先归档一个稳定构建，例如："
    echo "   mkdir -p ~/桌面/2D/golden && cp -r ~/桌面/2D/Agent-EXE ~/桌面/2D/golden/<tag>"
    echo "   然后把本脚本的 GOLDEN_TEAM_DIR 指向该目录（或建立 CURRENT 符号链接）"
    exit 1
fi
echo "✅ golden 快照存在"

echo ""
echo "2/4 检查命令..."
check_cmd "rcssserver"
check_cmd "rcssmonitor"
check_cmd "xterm"

if [ ! -x "$OUR_TEAM_DIR/s" ]; then
    echo "❌ 错误：主队启动脚本不存在或没有执行权限 - $OUR_TEAM_DIR/s"
    exit 1
fi
echo "✅ 主队启动脚本检查通过"

if [ ! -x "$GOLDEN_TEAM_DIR/s" ]; then
    echo "❌ 错误：golden 启动脚本不存在或没有执行权限 - $GOLDEN_TEAM_DIR/s"
    exit 1
fi
echo "✅ golden 启动脚本检查通过"

# 记录二进制指纹（写进台账用；两边应不同，相同说明忘了重新编译）
echo ""
echo "📌 二进制指纹（写入批次台账）："
for d in "$OUR_TEAM_DIR" "$GOLDEN_TEAM_DIR"; do
    for b in agent_Player agent_Coach; do
        if [ -f "$d/$b" ]; then
            echo "   $(md5sum "$d/$b" | cut -c1-8)  $d/$b"
        fi
    done
done

XTERM_PIDS=()

run_in_xterm() {
    local title="$1"
    local cmd="$2"
    xterm -title "$title" -e "echo '=== $title ==='; echo '命令: $cmd'; echo ''; $cmd; echo ''; echo '程序已退出，按任意键关闭窗口...'; read" &
    XTERM_PIDS+=($!)
    echo "✅ 已启动: $title (PID: $!)"
}

cleanup() {
    echo ""
    echo "=== 清理所有程序 ==="
    pkill -TERM -f "$OUR_KILL_PATTERN"  2>/dev/null || true
    pkill -TERM -f "$OPP_KILL_PATTERN"  2>/dev/null || true
    pkill -TERM -x  rcssmonitor         2>/dev/null || true
    pkill -TERM -x  rcssserver          2>/dev/null || true
    sleep 3
    pkill -KILL -f "$OUR_KILL_PATTERN"  2>/dev/null || true
    pkill -KILL -f "$OPP_KILL_PATTERN"  2>/dev/null || true
    pkill -KILL -x  rcssmonitor         2>/dev/null || true
    for pid in "${XTERM_PIDS[@]:-}"; do
        [ -n "$pid" ] && kill -TERM "$pid" 2>/dev/null || true
    done
    echo "✅ 清理完成"
}
trap cleanup EXIT INT TERM

echo ""
echo "3/4 启动程序..."

run_in_xterm "1. rcssserver" "cd $LOG_DIR && rcssserver"
sleep 2

run_in_xterm "2. rcssmonitor" "cd $LOG_DIR && rcssmonitor"
sleep 1

run_in_xterm "3. 主队(新版)" "cd $OUR_TEAM_DIR && ./s"
sleep 1

run_in_xterm "4. 对手(golden)" "cd $GOLDEN_TEAM_DIR && ./s"

echo ""
echo "4/4 所有程序启动完成！开始监视比赛状态..."
echo ""

RCL=""
HALF_SEEN=0

while true; do
    if [ -z "$RCL" ] || [ ! -f "$RCL" ]; then
        RCL=$(ls -t "$LOG_DIR"/*.rcl 2>/dev/null | head -1 || true)
    fi

    if [ -n "$RCL" ] && [ "$HALF_SEEN" -eq 0 ]; then
        if tail -n 300 "$RCL" 2>/dev/null | grep -q "Half_Time"; then
            HALF_SEEN=1
            echo "[$(date +%H:%M:%S)] ⏸ 半场结束（服务器保持运行，球队自动换边）"
        fi
    fi

    if ! pgrep -x rcssserver >/dev/null 2>&1; then
        echo "[$(date +%H:%M:%S)] ✅ 比赛结束（rcssserver 已退出），自动关闭中..."
        break
    fi

    sleep "$POLL"
done

sleep 3

# 日志留存说明：.rcg/.rcl 在 LOG_DIR（时间戳命名）；
# 两侧教练各写自己的 match_log.json（分别在 OUR_TEAM_DIR 与 GOLDEN_TEAM_DIR，
# 固定名会被下一场覆盖 → 每场结束必须立刻归档！）
echo "📦 回放(.rcg/.rcl): $LOG_DIR"
echo "⚠️  记得归档：mv $OUR_TEAM_DIR/match_log.json <当场目录>/"
echo "⚠️  记得归档：mv $GOLDEN_TEAM_DIR/match_log.json <当场目录>/golden_side/"

echo "🏁 全部完成"
