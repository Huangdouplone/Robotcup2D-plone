#!/bin/bash
# v12 Phase 0: 自动跑 10 场比赛脚本
# 用法: ./tools/run_10matches.sh [输出目录]
# 前提: rcssserver 已启动, agent2d_改编/data/start 可用
# 中文：自动循环 10 场比赛，每场日志存入 日志/N/

set -e

OUTPUT_DIR="${1:-日志}"
NUM_MATCHES=10
TEAM_NAME="plone"
OPPONENT="YuShan2023"
DATA_DIR="$(dirname "$0")/../data"

echo "=== v12 run_10matches.sh ==="
echo "输出目录: $OUTPUT_DIR"
echo "比赛场次: $NUM_MATCHES"
echo ""

# 检查 rcssserver 是否运行
if ! pgrep -x rcssserver > /dev/null 2>&1; then
    echo "ERROR: rcssserver 未运行。请先启动 rcssserver。"
    exit 1
fi

# 创建输出目录
mkdir -p "$OUTPUT_DIR"

for i in $(seq 1 $NUM_MATCHES); do
    echo "--- 第 $i/$NUM_MATCHES 场 ---"
    MATCH_DIR="$OUTPUT_DIR/$i"
    mkdir -p "$MATCH_DIR"

    # 启动比赛（start 脚本会启动 11 个 player + coach）
    cd "$DATA_DIR"
    timeout 600 ./start 2>&1 | tee "$MATCH_DIR/start_output.txt" || true
    cd - > /dev/null

    # 等待日志写入完成
    sleep 5

    # 检查 match_log.json 是否非空
    if [ -f "$MATCH_DIR/match_log.json" ] && [ -s "$MATCH_DIR/match_log.json" ]; then
        SIZE=$(stat -c%s "$MATCH_DIR/match_log.json" 2>/dev/null || stat -f%z "$MATCH_DIR/match_log.json" 2>/dev/null)
        echo "  ✓ match_log.json ($SIZE bytes)"
    else
        echo "  ✗ match_log.json 为空或不存在！"
    fi

    # 如果有 .rcg 文件，复制到匹配目录
    RCG_FILE=$(ls -t "$DATA_DIR"/*.rcg 2>/dev/null | head -1)
    if [ -n "$RCG_FILE" ]; then
        cp "$RCG_FILE" "$MATCH_DIR/" 2>/dev/null || true
        echo "  ✓ 回放: $(basename "$RCG_FILE")"
    fi

    echo ""
    sleep 3
done

echo "=== 完成 $NUM_MATCHES 场比赛 ==="
echo "日志目录: $OUTPUT_DIR"
echo ""
echo "下一步:"
echo "  1. python3 metrics/make_plone_csv.py $OUTPUT_DIR"
echo "  2. python3 metrics/analyze_10matches.py $OUTPUT_DIR"
