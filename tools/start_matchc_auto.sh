#!/bin/bash

# 一键启动 RoboCup 2D 比赛（自动收尾版）——矩阵 C 专用
# S11 三方矩阵 C：张冠华(基线) 当主队 vs YuShan2023。
# 与 start_matchy_auto.sh 唯一区别：OUR_TEAM_DIR 换成张冠华基线的 EXE 目录。
#   主队启动方式与其陪练脚本一致（cd 后 ./s）；
#   对手启动方式与 start_matchy_auto.sh 一致（cd 后 ./start.sh）。
# 判读注意：基线侧没有我们的教练（无 match_log.json/s11_diag），
#   本场只留 .rcg/.rcl，判读只取 比分+射门（csv 由 LogAnalyzer3 生成）。
#
# 中文：矩阵 C 专用；主队=张冠华基线，对手=YuShan2023；结束自动清理。

set -e

# ---------- 配置区（按需修改） ----------
LOG_DIR="/home/huangdou/桌面/赛程/日志"
OUR_TEAM_DIR="/home/huangdou/桌面/2D/test/RoboCup仿真2D-张冠华/Agent-EXE"
OPP_TEAM_DIR="/home/huangdou/桌面/2D/autotest2d-master2024/autotest2d-master/teams/YuShan2023_正式"

# 进程清理模式（pkill -f 用，竖线分隔多个）。
# 主队=基线二进制（与陪练版同名）；对手用其路径特征串。
# 中文：双方模式无重叠，清理互不干扰
OUR_KILL_PATTERN="agent_Player|agent_Coach"
OPP_KILL_PATTERN="YuShan2023"

POLL=5             # 比赛状态检测间隔（秒）
# ----------------------------------------

echo "=== 启动矩阵C：张冠华(基线) vs YuShan2023 ==="
echo "比赛结束后自动关闭所有程序；Ctrl+C 可随时安全停止"
echo ""

# 检查路径是否存在
check_path() {
    if [ ! -d "$1" ]; then
        echo "❌ 错误：路径不存在 - $1"
        exit 1
    fi
    echo "✅ 路径检查通过: $1"
}

# 检查命令是否存在
check_cmd() {
    if ! command -v "$1" >/dev/null 2>&1; then
        echo "❌ 错误：未找到命令 - $1，请先安装"
        exit 1
    fi
    echo "✅ 命令检查通过: $1"
}

# 检查所有需要的路径
echo "1/4 检查路径..."
check_path "$LOG_DIR"
check_path "$OUR_TEAM_DIR"
check_path "$OPP_TEAM_DIR"

# 检查所有需要的命令
echo ""
echo "2/4 检查命令..."
check_cmd "rcssserver"
check_cmd "rcssmonitor"
check_cmd "xterm"

# 检查可执行文件
if [ ! -x "$OUR_TEAM_DIR/s" ]; then
    echo "❌ 错误：主队（张冠华基线）启动脚本不存在或没有执行权限 - $OUR_TEAM_DIR/s"
    exit 1
fi
echo "✅ 主队启动脚本检查通过"

if [ ! -x "$OPP_TEAM_DIR/start.sh" ]; then
    echo "❌ 错误：对方球队启动脚本不存在或没有执行权限 - $OPP_TEAM_DIR/start.sh"
    exit 1
fi
echo "✅ 对方球队启动脚本检查通过"

# 记录所有 xterm 窗口 PID，结束时统一关闭
# 中文：记录 xterm PID，结束统一关闭
XTERM_PIDS=()

# 函数：在新xterm窗口运行命令
run_in_xterm() {
    local title="$1"
    local cmd="$2"
    xterm -title "$title" -e "echo '=== $title ==='; echo '命令: $cmd'; echo ''; $cmd; echo ''; echo '程序已退出，按任意键关闭窗口...'; read" &
    XTERM_PIDS+=($!)
    echo "✅ 已启动: $title (PID: $!)"
}

# 清理函数：温和终止 → 等待 → 强杀 → 关窗口
# 中文：TERM→等→KILL→关xterm，模式限定双方球队/monitor，不碰系统进程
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

# 启动rcssserver
run_in_xterm "1. rcssserver" "cd $LOG_DIR && rcssserver"
sleep 2  # 等待服务器启动

# 启动rcssmonitor
run_in_xterm "2. rcssmonitor" "cd $LOG_DIR && rcssmonitor"
sleep 1  # 等待监视器启动

# 启动主队（张冠华基线）
run_in_xterm "3. 主队(张冠华基线)" "cd $OUR_TEAM_DIR && ./s"
sleep 1  # 等待主队连接

# 启动对方球队
run_in_xterm "4. 对方球队(YuShan2023)" "cd $OPP_TEAM_DIR && ./start.sh"

echo ""
echo "4/4 所有程序启动完成！开始监视比赛状态..."
echo ""

# ---------- 比赛状态监视 ----------
# 结束判定：rcssserver 进程退出（打完全场/加时/点球后服务器自动退出）。
# 半场判定：服务器 .rcl 文本日志出现 Half_Time（服务器半场不退出）。
# 中文：结束=服务器进程消失；半场=.rcl 出现 Half_Time 标记。
RCL=""
HALF_SEEN=0

while true; do
    # 找正在写入的 .rcl（最新修改的那个）；若服务器未开文本日志则跳过半场检测
    # 中文：找最新 .rcl；没有则仅检测结束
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

# 等待收尾（给服务器写完 .rcg/.rcl 的时间）
# 中文：等待服务器日志落盘
sleep 3

# 日志留存说明：.rcg/.rcl 由 rcssserver 写在 LOG_DIR 根下（带时间戳不互覆）；
# 矩阵 C 主队为基线，无我们的教练日志——判读只用 .rcg（比分/射门）。
# 中文：矩阵C不产教练日志，一切以回放文件为准
echo "📦 回放(.rcg/.rcl): $LOG_DIR"

# trap EXIT 会执行 cleanup，关闭所有窗口
echo "🏁 全部完成"
