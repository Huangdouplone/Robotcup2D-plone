#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
RoboCup 2D 比赛日志对比分析脚本

用于比较多个 match_log.json 文件，提取关键指标并生成统计报告。
支持基线保存和对比功能，用于跟踪策略改进效果。

用法:
    python compare_matches.py match1.json match2.json ...
    python compare_matches.py --baseline match1.json match2.json ...
    python compare_matches.py --compare match1.json match2.json ...
"""

import json
import sys
import argparse
import statistics
from pathlib import Path
from typing import List, Dict, Any
import math


# ============ 工具函数 ============

def robust_json_load(filepath: str) -> List[Dict]:
    """
    健壮的 JSON 加载器，支持被截断的日志文件。
    match_log.json 是 JSON 数组，但可能因为比赛中断而缺少结尾的 ]}
    """
    with open(filepath, 'r', encoding='utf-8') as f:
        content = f.read()
    
    # 尝试直接解析
    try:
        return json.loads(content)
    except json.JSONDecodeError:
        pass
    
    # 处理截断的 JSON：逐步移除尾部直到可以解析
    # 先尝试补全可能的结尾
    for suffix in [']', '}]', ']}']:
        try:
            return json.loads(content + suffix)
        except json.JSONDecodeError:
            continue

    # 激进策略：找到最后一个完整的 '}'（即最后一个 cycle 对象的结尾），
    # 截断到该位置后补上 ']' 闭合数组。适用于比赛被中断导致日志不完整的情况。
    last_brace = content.rfind('}')
    while last_brace > 0:
        candidate = content[:last_brace + 1] + ']'
        try:
            result = json.loads(candidate)
            if isinstance(result, list) and len(result) > 0:
                return result
        except json.JSONDecodeError:
            pass
        # 向前查找更早的 '}'
        last_brace = content.rfind('}', 0, last_brace)

    # 最后兜底：按行逐步回退
    lines = content.split('\n')
    while len(lines) > 1:
        lines = lines[:-1]
        test_content = '\n'.join(lines)
        for suffix in [']', ']}']:
            try:
                return json.loads(test_content + suffix)
            except json.JSONDecodeError:
                continue
    
    raise ValueError(f"无法解析 JSON 文件: {filepath}")


def distance(p1: Dict[str, float], p2: Dict[str, float]) -> float:
    """计算两点间的欧氏距离"""
    return math.sqrt((p1['x'] - p2['x'])**2 + (p1['y'] - p2['y'])**2)


# ============ 指标提取 ============

def extract_metrics(log_data: List[Dict]) -> Dict[str, Any]:
    """
    从比赛日志中提取关键指标
    
    返回:
        {
            'goals_for': int,
            'goals_against': int,
            'shots_for': int,
            'shots_against': int,
            'possession_pct': float,
            'penalty_entries_for': int,
            'penalty_entries_against': int,
            'avg_gk_distance': float,
            'avg_cb_gk_gap': float,
            'avg_defensive_line': float,
            'defensive_actions': int
        }
    """
    metrics = {
        'goals_for': 0,
        'goals_against': 0,
        'shots_for': 0,
        'shots_against': 0,
        'possession_pct': 50.0,
        'penalty_entries_for': 0,
        'penalty_entries_against': 0,
        'avg_gk_distance': 0.0,
        'avg_cb_gk_gap': 0.0,
        'avg_defensive_line': 0.0,
        'defensive_actions': 0
    }
    
    # 追踪上一周期的比分，用于检测进球
    prev_score_left = 0
    prev_score_right = 0
    
    # 用于统计平均值
    gk_distances = []
    cb_gk_gaps = []
    defensive_lines = []
    possession_count_left = 0
    possession_count_total = 0
    
    for cycle in log_data:
        players = cycle.get('players', [])
        ball = cycle.get('ball', {})
        mode = cycle.get('mode', '')
        
        # --- 控球率统计 ---
        possession = cycle.get('possession')
        if possession:
            possession_count_total += 1
            if possession == 'left':
                possession_count_left += 1
        
        # --- 进球检测 ---
        # 从 mode 字段或 score 字段检测（不同日志格式可能不同）
        if 'score' in cycle:
            score_left = cycle['score'].get('left', 0)
            score_right = cycle['score'].get('right', 0)
            if score_left > prev_score_left:
                metrics['goals_for'] += 1
            if score_right > prev_score_right:
                metrics['goals_against'] += 1
            prev_score_left = score_left
            prev_score_right = score_right
        
        # 从 mode 检测进球事件
        if 'goal' in mode.lower():
            # 简化处理：假设 'goal_left' 表示左队进球
            if 'left' in mode:
                metrics['goals_for'] += 1
            elif 'right' in mode:
                metrics['goals_against'] += 1
        
        # --- 射门检测 ---
        # 通过球的速度突变或特定 action 字段判断
        ball_speed = math.sqrt(ball.get('vx', 0)**2 + ball.get('vy', 0)**2)
        for player in players:
            actions = player.get('actions', [])
            for action in actions:
                if action.get('type') == 'kick':
                    # 射门判定：球速高且靠近对方球门
                    if ball_speed > 2.0:
                        if player['team'] == 'left' and ball.get('x', 0) > 30:
                            metrics['shots_for'] += 1
                        elif player['team'] == 'right' and ball.get('x', 0) < -30:
                            metrics['shots_against'] += 1
                
                # --- 防守动作 ---
                if action.get('type') in ['tackle', 'intercept']:
                    metrics['defensive_actions'] += 1
        
        # --- 禁区进入统计 ---
        # 左队禁区: x > 36.5, |y| < 20.1 (对方禁区)
        # 右队禁区: x < -36.5, |y| < 20.1
        for player in players:
            px, py = player.get('x', 0), player.get('y', 0)
            if player['team'] == 'left' and px > 36.5 and abs(py) < 20.1:
                metrics['penalty_entries_for'] += 1
            elif player['team'] == 'right' and px < -36.5 and abs(py) < 20.1:
                metrics['penalty_entries_against'] += 1
        
        # --- 门将相关指标 ---
        # 找出门将（通常是 1 号球员）
        gk_left = None
        cbs_left = []
        all_left_x = []
        
        for player in players:
            if player['team'] == 'left':
                px, py = player.get('x', 0), player.get('y', 0)
                all_left_x.append(px)
                
                # 门将识别（unum=1 或位置最靠后）
                if player.get('unum') == 1:
                    gk_left = player
                # 中后卫识别（2-5号且位置靠后）
                elif player.get('unum') in [2, 3, 4, 5] and px < -20:
                    cbs_left.append(player)
        
        # 门将到球门距离 (左队球门在 x=-52.5)
        if gk_left:
            gk_pos = {'x': gk_left.get('x', 0), 'y': gk_left.get('y', 0)}
            goal_pos = {'x': -52.5, 'y': 0}
            gk_distances.append(distance(gk_pos, goal_pos))
            
            # CB-GK 间距
            for cb in cbs_left:
                cb_pos = {'x': cb.get('x', 0), 'y': cb.get('y', 0)}
                cb_gk_gaps.append(distance(cb_pos, gk_pos))
        
        # 防守线深度（左队最靠前的后卫）
        if cbs_left:
            avg_x = statistics.mean([p.get('x', 0) for p in cbs_left])
            defensive_lines.append(avg_x)
    
    # --- 计算平均值 ---
    if possession_count_total > 0:
        metrics['possession_pct'] = 100.0 * possession_count_left / possession_count_total
    
    if gk_distances:
        metrics['avg_gk_distance'] = statistics.mean(gk_distances)
    
    if cb_gk_gaps:
        metrics['avg_cb_gk_gap'] = statistics.mean(cb_gk_gaps)
    
    if defensive_lines:
        metrics['avg_defensive_line'] = statistics.mean(defensive_lines)
    
    return metrics


# ============ 报告生成 ============

def print_summary_table(all_metrics: List[Dict[str, Any]], filenames: List[str]):
    """输出汇总表格"""
    print("\n" + "="*80)
    print("RoboCup 2D 比赛指标对比报告")
    print("="*80)
    
    # 指标名称映射
    labels = {
        'goals_for': '进球 (我方)',
        'goals_against': '失球 (对方)',
        'shots_for': '射门 (我方)',
        'shots_against': '射门 (对方)',
        'possession_pct': '控球率 (%)',
        'penalty_entries_for': '禁区进入 (我方)',
        'penalty_entries_against': '禁区进入 (对方)',
        'avg_gk_distance': '门将离门距离',
        'avg_cb_gk_gap': 'CB-GK间距',
        'avg_defensive_line': '防守线深度',
        'defensive_actions': '防守动作数'
    }
    
    # 表头
    header = f"{'指标':<25}"
    for fname in filenames:
        header += f"{fname[:15]:>15}"
    header += f"{'平均':>15}"
    print(header)
    print("-"*80)
    
    # 每一行
    for key in labels.keys():
        row = f"{labels[key]:<25}"
        values = []
        for m in all_metrics:
            val = m.get(key, 0)
            values.append(val)
            if isinstance(val, float):
                row += f"{val:>15.2f}"
            else:
                row += f"{val:>15}"
        
        # 平均值
        avg = statistics.mean(values) if values else 0
        if isinstance(avg, float):
            row += f"{avg:>15.2f}"
        else:
            row += f"{avg:>15}"
        print(row)
    
    print("="*80)


def compare_with_baseline(all_metrics: List[Dict[str, Any]], baseline_path: str):
    """与基线数据对比"""
    if not Path(baseline_path).exists():
        print(f"⚠️  基线文件不存在: {baseline_path}")
        return
    
    with open(baseline_path, 'r', encoding='utf-8') as f:
        baseline = json.load(f)
    
    print("\n" + "="*80)
    print("与基线对比结果")
    print("="*80)
    
    # 计算当前平均指标
    current_avg = {}
    for key in baseline['metrics'].keys():
        values = [m[key] for m in all_metrics if key in m]
        current_avg[key] = statistics.mean(values) if values else 0
    
    # 输出对比
    labels = {
        'goals_for': '进球',
        'goals_against': '失球',
        'shots_for': '射门',
        'possession_pct': '控球率',
        'avg_gk_distance': '门将距离',
        'avg_cb_gk_gap': 'CB-GK间距',
        'defensive_actions': '防守动作'
    }
    
    print(f"{'指标':<20} {'基线':>12} {'当前':>12} {'变化':>12} {'趋势':>10}")
    print("-"*80)
    
    for key, label in labels.items():
        base_val = baseline['metrics'].get(key, 0)
        curr_val = current_avg.get(key, 0)
        diff = curr_val - base_val
        trend = '↑' if diff > 0 else ('↓' if diff < 0 else '→')
        
        print(f"{label:<20} {base_val:>12.2f} {curr_val:>12.2f} {diff:>12.2f} {trend:>10}")
    
    print("="*80)


def save_baseline(all_metrics: List[Dict[str, Any]], baseline_path: str):
    """保存当前指标为基线"""
    baseline = {
        'metrics': {},
        'num_matches': len(all_metrics)
    }
    
    # 计算平均值作为基线
    for key in all_metrics[0].keys():
        values = [m[key] for m in all_metrics]
        baseline['metrics'][key] = statistics.mean(values)
    
    with open(baseline_path, 'w', encoding='utf-8') as f:
        json.dump(baseline, f, indent=2, ensure_ascii=False)
    
    print(f"\n✓ 基线已保存到: {baseline_path}")


# ============ 主函数 ============

def main():
    parser = argparse.ArgumentParser(
        description='RoboCup 2D 比赛日志对比分析工具',
        formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog="""
示例:
  python compare_matches.py match1.json match2.json
  python compare_matches.py --baseline match1.json match2.json
  python compare_matches.py --compare match1.json match2.json
        """
    )
    parser.add_argument('files', nargs='+', help='match_log.json 文件路径')
    parser.add_argument('--baseline', action='store_true',
                       help='将当前指标保存为基线')
    parser.add_argument('--compare', action='store_true',
                       help='与已保存的基线进行对比')
    parser.add_argument('--baseline-file', default='baseline.json',
                       help='基线文件路径 (默认: baseline.json)')
    
    args = parser.parse_args()
    
    # 加载所有日志并提取指标
    all_metrics = []
    filenames = []
    
    for filepath in args.files:
        print(f"加载: {filepath}")
        try:
            log_data = robust_json_load(filepath)
            metrics = extract_metrics(log_data)
            all_metrics.append(metrics)
            filenames.append(Path(filepath).name)
        except Exception as e:
            print(f"⚠️  无法处理 {filepath}: {e}")
            continue
    
    if not all_metrics:
        print("❌ 没有成功加载任何比赛日志")
        sys.exit(1)
    
    # 输出汇总表格
    print_summary_table(all_metrics, filenames)
    
    # 基线操作
    baseline_path = args.baseline_file
    
    if args.baseline:
        save_baseline(all_metrics, baseline_path)
    elif args.compare:
        compare_with_baseline(all_metrics, baseline_path)


if __name__ == '__main__':
    main()
