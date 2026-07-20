#!/usr/bin/env python3
"""
v12 Phase 0: 从 match_log.json 推导 plone 等效 CSV 指标
用法: python3 metrics/make_plone_csv.py <日志目录>
输出: 每场生成 plone.csv（与 LogAnalyzer3 格式兼容）
中文：降低对外部 LogAnalyzer3 的依赖，纯靠本队日志闭环
"""

import json
import re
import sys
import os
from pathlib import Path
from collections import defaultdict


def load_snapshots(path):
    """加载 match_log.json，处理截断"""
    with open(path, 'r', encoding='utf-8') as f:
        content = f.read()

    # 尝试正常解析
    try:
        data = json.loads(content)
        return data.get('snapshots', [])
    except json.JSONDecodeError:
        pass

    # 截断修复：找最后一个完整快照边界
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


def analyze_match(snapshots):
    """从快照序列推导 plone 等效指标"""
    if not snapshots:
        return None

    # 基本统计
    total_cycles = len(snapshots)
    our_poss = sum(1 for s in snapshots if s.get('possession') == 'our')
    opp_poss = sum(1 for s in snapshots if s.get('possession') == 'opp')
    total_poss = our_poss + opp_poss

    # 最终比分
    last_score = snapshots[-1].get('score', {})
    our_score = last_score.get('our', 0)
    opp_score = last_score.get('opp', 0)

    # 控球时间
    our_dom = our_poss
    opp_dom = opp_poss

    # 传球/盘带/射门（从 ballHolder 变化推断）
    our_pass = 0
    opp_pass = 0
    our_dribble = 0
    opp_dribble = 0
    our_shoot = 0
    opp_shoot = 0
    our_through = 0
    opp_through = 0

    prev_holder = None
    holder_streak = 0

    for i, s in enumerate(snapshots):
        holder = s.get('ballHolder', {})
        team = holder.get('team', '')
        unum = holder.get('unum', 0)

        if team == 'our':
            if prev_holder and prev_holder[0] == 'our' and prev_holder[1] == unum:
                holder_streak += 1
                if holder_streak > 3:
                    our_dribble += 1
            else:
                if prev_holder and prev_holder[0] == 'our' and prev_holder[1] != unum:
                    our_pass += 1
                holder_streak = 1
        elif team == 'opp':
            if prev_holder and prev_holder[0] == 'opp' and prev_holder[1] == unum:
                holder_streak += 1
                if holder_streak > 3:
                    opp_dribble += 1
            else:
                if prev_holder and prev_holder[0] == 'opp' and prev_holder[1] != unum:
                    opp_pass += 1
                holder_streak = 1
        else:
            holder_streak = 0

        prev_holder = (team, unum) if team else None

        # 射门检测（球速 > 1.5 且靠近对方球门）
        ball = s.get('ball', {})
        bx, by = ball.get('x', 0), ball.get('y', 0)
        vx, vy = ball.get('vx', 0), ball.get('vy', 0)
        speed = (vx * vx + vy * vy) ** 0.5

        if speed > 1.5:
            import math
            dist_opp_goal = math.dist((bx, by), (52.5, 0))
            dist_our_goal = math.dist((bx, by), (-52.5, 0))
            if dist_opp_goal < 25:
                our_shoot += 1
            elif dist_our_goal < 25:
                opp_shoot += 1

    # 禁区进入
    our_pen = sum(1 for s in snapshots
                  if s.get('ball', {}).get('x', 0) > 36
                  and abs(s.get('ball', {}).get('y', 0)) < 20
                  and s.get('possession') == 'our')
    opp_pen = sum(1 for s in snapshots
                  if s.get('ball', {}).get('x', 0) < -36
                  and abs(s.get('ball', {}).get('y', 0)) < 20
                  and s.get('possession') == 'opp')

    possession_rate = our_poss / max(total_poss, 1)

    return {
        'our_final_team_point': our_score,
        'opp_final_team_point': opp_score,
        'our_domination_time': our_dom,
        'opp_domination_time': opp_dom,
        'our_possession': f'{possession_rate:.6f}',
        'opp_possession': f'{1 - possession_rate:.6f}',
        'our_pass_all': our_pass,
        'opp_pass_all': opp_pass,
        'our_through_pass': our_through,
        'opp_through_pass': opp_through,
        'our_shoot': our_shoot,
        'opp_shoot': opp_shoot,
        'our_dribble': our_dribble,
        'opp_dribble': opp_dribble,
        'our_penalty_area': our_pen,
        'opp_penalty_area': opp_pen,
    }


def write_csv(metrics, output_path):
    """写入 plone.csv"""
    header = ('date,our_team,opp_team,our_final_team_point,opp_final_team_point,'
              'our_domination_time,opp_domination_time,our_possession,opp_possession,'
              'our_pass_all,opp_pass_all,our_through_pass,opp_through_pass,'
              'our_shoot,opp_shoot,our_dribble,opp_dribble,'
              'our_penalty_area,opp_penalty_area')

    row = (f'20260720,plone,YuShan2023,'
           f'{metrics["our_final_team_point"]},{metrics["opp_final_team_point"]},'
           f'{metrics["our_domination_time"]},{metrics["opp_domination_time"]},'
           f'{metrics["our_possession"]},{metrics["opp_possession"]},'
           f'{metrics["our_pass_all"]},{metrics["opp_pass_all"]},'
           f'{metrics["our_through_pass"]},{metrics["opp_through_pass"]},'
           f'{metrics["our_shoot"]},{metrics["opp_shoot"]},'
           f'{metrics["our_dribble"]},{metrics["opp_dribble"]},'
           f'{metrics["our_penalty_area"]},{metrics["opp_penalty_area"]}')

    with open(output_path, 'w', encoding='utf-8') as f:
        f.write(header + '\n')
        f.write(row + '\n')


def main():
    if len(sys.argv) < 2:
        print("用法: python3 metrics/make_plone_csv.py <日志目录>")
        print("示例: python3 metrics/make_plone_csv.py 日志")
        sys.exit(1)

    log_dir = Path(sys.argv[1])
    if not log_dir.exists():
        print(f"ERROR: 目录不存在: {log_dir}")
        sys.exit(1)

    processed = 0
    for match_dir in sorted(log_dir.iterdir()):
        if not match_dir.is_dir():
            continue
        json_path = match_dir / 'match_log.json'
        if not json_path.exists() or json_path.stat().st_size == 0:
            print(f"  跳过 {match_dir.name}: match_log.json 为空")
            continue

        snapshots = load_snapshots(str(json_path))
        if not snapshots:
            print(f"  跳过 {match_dir.name}: 无法解析")
            continue

        metrics = analyze_match(snapshots)
        if metrics:
            csv_path = match_dir / 'plone.csv'
            write_csv(metrics, str(csv_path))
            print(f"  ✓ {match_dir.name}: {metrics['our_final_team_point']}-{metrics['opp_final_team_point']} "
                  f"控球{float(metrics['our_possession'])*100:.0f}% "
                  f"射门{metrics['our_shoot']} 盘带{metrics['our_dribble']}")
            processed += 1

    print(f"\n完成: {processed} 场已生成 plone.csv")


if __name__ == '__main__':
    main()
