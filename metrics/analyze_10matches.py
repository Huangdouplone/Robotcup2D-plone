#!/usr/bin/env python3
"""
v12 Phase 0: 10 场指标看板 — 聚合 match_log.json + plone.csv 输出 §21 指标
用法: python3 metrics/analyze_10matches.py <日志目录> [--baseline <基线目录>]
输出: 终端指标看板 + 与基线对比（若提供）
中文：封装「跑完 10 场 → 聚合 → 输出指标看板」
"""

import json
import re
import sys
import os
import csv
from pathlib import Path
from collections import defaultdict


def load_snapshots(path):
    """加载 match_log.json，处理截断"""
    with open(path, 'r', encoding='utf-8') as f:
        content = f.read()
    try:
        data = json.loads(content)
        return data.get('snapshots', [])
    except json.JSONDecodeError:
        pass
    pattern = re.compile(r'\}\s*,\s*\{\s*"cycle"')
    matches = list(pattern.finditer(content))
    if not matches:
        return []
    last = matches[-1]
    truncated = content[:last.start() + 1] + ']}'
    try:
        data = json.loads(truncated)
        return data.get('snapshots', [])
    except json.JSONDecodeError:
        if len(matches) > 1:
            truncated2 = content[:matches[-2].start() + 1] + ']}'
            data = json.loads(truncated2)
            return data.get('snapshots', [])
    return []


def load_csv(path):
    """加载 plone.csv"""
    if not os.path.exists(path) or os.path.getsize(path) == 0:
        return None
    with open(path, 'r', encoding='utf-8') as f:
        reader = csv.DictReader(f)
        rows = list(reader)
    return rows[0] if rows else None


def analyze_json(snapshots):
    """从 JSON 快照提取深度指标"""
    import math
    if not snapshots:
        return {}

    # GK 位置
    gk_xs = []
    gk_ys = []
    # 防守最近距球
    def_dists = []
    # 持球区域
    our_poss_att = 0
    our_poss_mid = 0
    our_poss_def = 0
    our_poss_total = 0

    for s in snapshots:
        our_players = s.get('ourPlayers', [])
        ball = s.get('ball', {})
        bx, by = ball.get('x', 0), ball.get('y', 0)
        poss = s.get('possession', '')

        # GK
        gk = next((p for p in our_players if p.get('u') == 1), None)
        if gk:
            gk_xs.append(gk.get('x', 0))
            gk_ys.append(gk.get('y', 0))

        # 防守距离（对手持球在我方半场）
        if poss == 'opp' and bx < 0:
            dists = [math.dist((p.get('x', 0), p.get('y', 0)), (bx, by))
                     for p in our_players if p.get('u') != 1]
            if dists:
                def_dists.append(min(dists))

        # 持球区域
        if poss == 'our':
            our_poss_total += 1
            if bx > 17.5:
                our_poss_att += 1
            elif bx > -17.5:
                our_poss_mid += 1
            else:
                our_poss_def += 1

    result = {}
    if gk_xs:
        result['gk_x_mean'] = sum(gk_xs) / len(gk_xs)
        result['gk_x_max'] = max(gk_xs)
        result['gk_dist_goal_mean'] = sum(abs(x - (-52.5)) for x in gk_xs) / len(gk_xs)
    if def_dists:
        result['def_nearest_mean'] = sum(def_dists) / len(def_dists)
        result['def_nearest_gt8_pct'] = sum(1 for d in def_dists if d > 8) / len(def_dists) * 100
    if our_poss_total > 0:
        result['our_poss_att_pct'] = our_poss_att / our_poss_total * 100
        result['our_poss_mid_pct'] = our_poss_mid / our_poss_total * 100

    return result


def main():
    if len(sys.argv) < 2:
        print("用法: python3 metrics/analyze_10matches.py <日志目录> [--baseline <基线目录>]")
        sys.exit(1)

    log_dir = Path(sys.argv[1])
    baseline_dir = None
    if '--baseline' in sys.argv:
        idx = sys.argv.index('--baseline')
        if idx + 1 < len(sys.argv):
            baseline_dir = Path(sys.argv[idx + 1])

    # 收集所有场次数据
    matches = []
    for match_dir in sorted(log_dir.iterdir()):
        if not match_dir.is_dir():
            continue
        json_path = match_dir / 'match_log.json'
        csv_path = match_dir / 'plone.csv'

        entry = {'name': match_dir.name}

        # CSV 数据
        csv_data = load_csv(str(csv_path))
        if csv_data:
            entry['csv'] = csv_data

        # JSON 深度分析
        if json_path.exists() and json_path.stat().st_size > 0:
            snapshots = load_snapshots(str(json_path))
            if snapshots:
                entry['json'] = analyze_json(snapshots)
                entry['snapshots'] = len(snapshots)

        if 'csv' in entry or 'json' in entry:
            matches.append(entry)

    if not matches:
        print("ERROR: 无有效比赛数据")
        sys.exit(1)

    # === 输出指标看板 ===
    print("=" * 70)
    print(f"  v12 指标看板 — {len(matches)} 场比赛")
    print("=" * 70)

    # 汇总 CSV 指标
    scores_our = []
    scores_opp = []
    possessions = []
    shoots_our = []
    shoots_opp = []
    dribbles_our = []
    passes_our = []
    through_our = []
    through_opp = []
    pen_our = []

    for m in matches:
        if 'csv' not in m:
            continue
        c = m['csv']
        scores_our.append(int(c.get('our_final_team_point', 0)))
        scores_opp.append(int(c.get('opp_final_team_point', 0)))
        possessions.append(float(c.get('our_possession', 0)) * 100)
        shoots_our.append(int(c.get('our_shoot', 0)))
        shoots_opp.append(int(c.get('opp_shoot', 0)))
        dribbles_our.append(int(c.get('our_dribble', 0)))
        passes_our.append(int(c.get('our_pass_all', 0)))
        through_our.append(int(c.get('our_through_pass', 0)))
        through_opp.append(int(c.get('opp_through_pass', 0)))
        pen_our.append(int(c.get('our_penalty_area', 0)))

    def avg(lst):
        return sum(lst) / len(lst) if lst else 0

    print(f"\n{'指标':<20} {'均值':<12} {'范围':<20}")
    print("-" * 52)
    print(f"{'比分(我:对)':<20} {avg(scores_our):.1f}:{avg(scores_opp):.1f}")
    print(f"{'控球率%':<20} {avg(possessions):.1f}%")
    print(f"{'我方射门/场':<20} {avg(shoots_our):.1f}")
    print(f"{'对方射门/场':<20} {avg(shoots_opp):.1f}")
    print(f"{'我方盘带/场':<20} {avg(dribbles_our):.1f}")
    print(f"{'我方传球/场':<20} {avg(passes_our):.1f}")
    if avg(passes_our) > 0:
        print(f"{'盘带:传球':<20} {avg(dribbles_our)/avg(passes_our):.2f}")
    print(f"{'我方直塞/场':<20} {avg(through_our):.1f}")
    print(f"{'对方直塞/场':<20} {avg(through_opp):.1f}")
    print(f"{'进对方禁区/场':<20} {avg(pen_our):.1f}")

    # JSON 深度指标
    gk_dists = [m['json']['gk_dist_goal_mean'] for m in matches if 'json' in m and 'gk_dist_goal_mean' in m.get('json', {})]
    def_dists = [m['json']['def_nearest_mean'] for m in matches if 'json' in m and 'def_nearest_mean' in m.get('json', {})]
    att_pcts = [m['json']['our_poss_att_pct'] for m in matches if 'json' in m and 'our_poss_att_pct' in m.get('json', {})]

    if gk_dists:
        print(f"{'GK距门(m)':<20} {avg(gk_dists):.1f}")
    if def_dists:
        print(f"{'防守最近距球(m)':<20} {avg(def_dists):.1f}")
    if att_pcts:
        print(f"{'持球在进攻三区%':<20} {avg(att_pcts):.1f}%")

    # === 回归红线检查 ===
    print("\n" + "=" * 70)
    print("  回归红线检查")
    print("=" * 70)
    red_flags = []
    if avg(shoots_our) == 0:
        red_flags.append("🔴 射门仍为 0")
    if avg(possessions) > 70 and avg(shoots_our) < 3:
        red_flags.append("🔴 垃圾控球信号（控球>70% 且射门<3）")

    if red_flags:
        for f in red_flags:
            print(f"  {f}")
    else:
        print("  ✅ 无红线触发")

    # === 基线对比 ===
    if baseline_dir and baseline_dir.exists():
        print("\n" + "=" * 70)
        print("  与基线对比")
        print("=" * 70)
        # TODO: 加载基线数据并对比
        print("  (基线对比功能待基线数据产出后启用)")

    print("\n" + "=" * 70)
    print(f"  分析完成: {len(matches)} 场")
    print("=" * 70)


if __name__ == '__main__':
    main()
