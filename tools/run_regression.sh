#!/bin/bash
#=======================================================
# run_regression.sh — 顺序跑 N 场回归（VM 安全版）
# 用法: ./run_regression.sh [场次N=10] [输出根目录=日志_批次名]
#
# VM 安全设计：
#   - 严格串行（一次只有一场在跑）
#   - 每场前后自动清理进程（run_one_match.sh 内含）
#   - 场间冷却 COOLDOWN 秒 + 内存门槛检查
#   - 断点续跑：已有非空 match_log.json 的场次自动跳过
#   - Ctrl-C 安全：中断后清理现场，重跑即续
# 中文：顺序跑 N 场；断点续跑；场间冷却；任何中断都清理进程。
#=======================================================
set -u
SCRIPT_DIR=$(cd "$(dirname "$0")" && pwd)
source "$SCRIPT_DIR/match_env.sh"

NUM="${1:-10}"
ROOT="${2:-regression_$(date +%Y%m%d_%H%M%S)}"
mkdir -p "$ROOT"

echo "=== 回归测试: ${NUM} 场 → $ROOT ==="
echo "    我方: $TEAM_NAME ($TEAM_DATA_DIR)"
echo "    对手: ${OPP_CMD:-未配置!}"
if [ -z "$OPP_CMD" ]; then
    echo "✗ 请先在 tools/match_env.sh 或环境变量中配置 OPP_CMD"
    exit 1
fi

OK=0; SKIP=0; FAIL=0
for i in $(seq 1 "$NUM"); do
    MDIR="$ROOT/$(printf '%02d' "$i")"
    mkdir -p "$MDIR"

    # 断点续跑：已有完整日志则跳过
    # 中文：resume support
    if [ -s "$MDIR/match_log.json" ]; then
        echo "--- 第 $i/$NUM 场: 已有日志，跳过 ---"
        SKIP=$((SKIP + 1))
        continue
    fi

    echo "--- 第 $i/$NUM 场 ---"
    if "$SCRIPT_DIR/run_one_match.sh" "$MDIR"; then
        OK=$((OK + 1))
    else
        RC=$?
        if [ "$RC" = "2" ]; then
            echo "✗✗ 内存不足，停止后续场次（保护 VM）。已完成场次可正常分析。"
            FAIL=$((FAIL + 1))
            break
        fi
        FAIL=$((FAIL + 1))
        echo "⚠ 第 $i 场异常退出 (code=$RC)，继续下一场"
    fi

    # 场间冷却，让 VM 回收内存
    # 中文：cooldown between matches
    echo "    冷却 ${COOLDOWN}s..."
    sleep "$COOLDOWN"
done

echo ""
echo "=== 完成: 成功 $OK / 跳过 $SKIP / 失败 $FAIL ==="
echo "日志: $ROOT"
echo "下一步(Windows侧): python tools/compare_batches.py <旧批次目录> $ROOT"
