#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""compare_batches.py — 两个日志批次的 KPI 对比（Windows/Linux 通用）。

用法:
    python tools/compare_batches.py <批次A目录> <批次B目录>
    例: python tools/compare_batches.py "D:/下载/FM/日志" "D:/下载/FM/regression_20260817"

每个批次目录下应包含若干子目录，各含 match_log.json（教练 MatchLogger 输出）。
输出核心 KPI 的并排对比与增减，用于验证每批改动的行为效果。

KPI 清单（对应 2026-08-16 诊断的验收标准）:
  - 场均失球 / 场均进球
  - 控球率 (our/opp)
  - 持球时长中位数（赢回球权后能保持多少周期；诊断值 5）
  - 我方持球时 CF(u11) 均值 x（诊断值 +3.2，目标 ≥+15）
  - 我方持球时球均值 x（诊断值 -0.9）
  - 对手持球时最近防守者距离均值（诊断值 9.8m，目标 <6m）
  - 对手射门事件时最近防守者距离（诊断值 13.4m，目标 <8m）
  - 丢球后 30 周期内被进（快速转换失球占比）
"""
import json, os, math, glob, sys
from statistics import median

def robust_load(path):
    raw = open(path, encoding="utf-8", errors="replace").read()
    marker = "\n  },\n  {"
    idx = raw.rfind(marker)
    if idx != -1:
        cut = idx + len("\n  },")
        for cand in (raw[:cut] + "\n  ]\n}", raw):
            try:
                return json.loads(cand)
            except Exception:
                continue
    for cand in (raw, raw + "]"):
        try:
            return json.loads(cand)
        except Exception:
            continue
    return None

def analyze_batch(base):
    files = sorted(glob.glob(os.path.join(base, "*", "match_log.json")))
    if not files:
        files = sorted(glob.glob(os.path.join(base, "match_log.json")))
    agg = dict(matches=0, our_goals=0, opp_goals=0,
               poss_our=0, poss_opp=0, poss_total=0,
               spells=[], cf_x=[], ball_x=[], nearest_def=[],
               nearest_def_shot=[], quick_transition_goals=0, gk_x=[],
               opp_shots=0, gk_poss=0)
    for path in files:
        data = robust_load(path)
        if not data:
            continue
        snaps = data.get("snapshots", [])
        if not snaps:
            continue
        agg["matches"] += 1
        prev = None
        win_idx = None
        for i, s in enumerate(snaps):
            poss = s.get("possession")
            b = s.get("ball", {})
            bh = s.get("ballHolder", {})
            agg["poss_total"] += 1
            if poss == "our":
                agg["poss_our"] += 1
                if bh.get("team") == "our" and bh.get("unum") == 1:
                    agg["gk_poss"] += 1
            elif poss == "opp":
                agg["poss_opp"] += 1
            if s.get("event") in ("shoot", "shot"):
                # 注: shot 事件发生时球已被踢出, ballHolder 为空; 归属靠
                # eventDetail("opp_shot"/"our_shot") 判断, 不能查 ballHolder.team。
                if s.get("eventDetail") == "opp_shot":
                    agg["opp_shots"] += 1
            if s.get("event") == "goal":
                if s.get("eventDetail") == "opp_goal":
                    agg["opp_goals"] += 1
                    window = [snaps[j].get("possession") for j in range(max(0, i-30), i)]
                    if "our" in window:
                        agg["quick_transition_goals"] += 1
                    nd = nearest_defender_dist(s)
                    if nd is not None:
                        agg["nearest_def_shot"].append(nd)
                elif s.get("eventDetail") == "our_goal":
                    agg["our_goals"] += 1
            if poss == "our":
                cf = find_player(s, 11)
                if cf and cf.get("x") is not None:
                    agg["cf_x"].append(cf["x"])
                if b.get("x") is not None:
                    agg["ball_x"].append(b["x"])
            elif poss == "opp":
                nd = nearest_defender_dist(s)
                if nd is not None:
                    agg["nearest_def"].append(nd)
            if poss == "our" and prev != "our":
                win_idx = i
            if poss != "our" and prev == "our" and win_idx is not None:
                agg["spells"].append(i - win_idx)
                win_idx = None
            gk = find_player(s, 1)
            if gk and gk.get("x") is not None:
                agg["gk_x"].append(gk["x"])
            prev = poss
    return agg

def find_player(snap, unum):
    for p in snap.get("ourPlayers", []):
        if p.get("u") == unum:
            return p
    return None

def nearest_defender_dist(snap):
    b = snap.get("ball", {})
    if b.get("x") is None:
        return None
    best = None
    for p in snap.get("ourPlayers", []):
        if p.get("u") == 1 or p.get("x") is None:
            continue
        d = math.hypot(p["x"] - b["x"], p["y"] - b["y"])
        if best is None or d < best:
            best = d
    return best

def safe_div(a, b):
    return a / b if b else 0.0

def summary(a):
    n = max(1, a["matches"])
    return {
        "场次": a["matches"],
        "场均进球": round(a["our_goals"] / n, 2),
        "场均失球": round(a["opp_goals"] / n, 1),
        "控球率%": round(100.0 * a["poss_our"] / max(1, a["poss_total"]), 1),
        "持球中位周期": int(median(a["spells"])) if a["spells"] else -1,
        "CF均x(持球时)": round(sum(a["cf_x"]) / len(a["cf_x"]), 1) if a["cf_x"] else None,
        "球均x(持球时)": round(sum(a["ball_x"]) / len(a["ball_x"]), 1) if a["ball_x"] else None,
        "最近防距(对手持球)": round(sum(a["nearest_def"]) / len(a["nearest_def"]), 1) if a["nearest_def"] else None,
        "最近防距(失球时)": round(sum(a["nearest_def_shot"]) / len(a["nearest_def_shot"]), 1) if a["nearest_def_shot"] else None,
        "快转失球数": a["quick_transition_goals"],
        "GK均x": round(sum(a["gk_x"]) / len(a["gk_x"]), 1) if a["gk_x"] else None,
        "对手射门事件": a["opp_shots"],
        "射门转化率%": round(100.0 * a["opp_goals"] / max(1, a["opp_shots"]), 1),
        "GK持球周期": a["gk_poss"],
    }

def main():
    # Recorded baseline (2026-08-16, 10 matches vs YuShan2023, build=62fd35e+batch1).
    # The raw logs were later cleared from disk; these numbers are the recorded
    # summary from the 2026-08-16 analysis and remain the fixed comparison
    # target until a new batch supersedes them.
    # 中文：记录基线（2026-08-16 十场 vs YuShan2023）。原始日志后被清空，
    # 此处数值为当日分析的存档摘要，作为固定对比目标直至被新批次取代。
    RECORDED = {
        "场次": 10, "场均进球": 0.1, "场均失球": 30.2, "控球率%": 27.0,
        "持球中位周期": 5, "CF均x(持球时)": 3.2, "球均x(持球时)": -0.9,
        "最近防距(对手持球)": 9.9, "最近防距(失球时)": 13.4,
        "快转失球数": 133, "GK均x": -47.5,
        "对手射门事件": None, "射门转化率%": None, "GK持球周期": None,
    }
    args = sys.argv[1:]
    if len(args) == 2 and args[0] == "--baseline-0816":
        B = analyze_batch(args[1])
        if not B["matches"]:
            print("未找到可解析的 match_log.json")
            sys.exit(2)
        sa, sb = RECORDED, summary(B)
        keys = [k for k in sa.keys()]
        W = max(len(k) for k in keys) + 2
        print(f"{'KPI'.ljust(W)}{'基线0816'.rjust(12)}{'新批次'.rjust(12)}{'变化'.rjust(12)}")
        print("-" * (W + 36))
        for k in keys:
            va, vb = sa[k], sb.get(k)
            if isinstance(va, (int, float)) and isinstance(vb, (int, float)):
                d = vb - va
                print(f"{k.ljust(W)}{str(va).rjust(12)}{str(vb).rjust(12)}{(f'{d:+.1f}' if d else '0').rjust(12)}")
            else:
                print(f"{k.ljust(W)}{'(未记录)'.rjust(12)}{str(vb).rjust(12)}{''.rjust(12)}")
        print("\n注: 基线原始日志已清空，射门转化率/GK持球无基线值，从本批次起记录。")
        print("验收参考: 持球中位 5→≥15 | CF均x +3.2→≥+15 | 最近防距 9.9→<6 |")
        print("失球时防距 13.4→<8 | 快转失球 133→减半 | 场均失球 30.2→闸门线 10")
        sys.exit(0)
    if len(sys.argv) != 3:
        print(__doc__)
        print("对比记录基线（原始日志已清空时）: python compare_batches.py --baseline-0816 <新批次目录>")
        sys.exit(1)
    A, B = analyze_batch(sys.argv[1]), analyze_batch(sys.argv[2])
    if not A["matches"] or not B["matches"]:
        print("未找到可解析的 match_log.json（检查目录结构：批次/子目录/match_log.json）")
        sys.exit(2)
    sa, sb = summary(A), summary(B)
    keys = list(sa.keys())
    W = max(len(k) for k in keys) + 2
    print(f"{'KPI'.ljust(W)}{'批次A'.rjust(12)}{'批次B'.rjust(12)}{'变化'.rjust(12)}")
    print("-" * (W + 36))
    for k in keys:
        va, vb = sa[k], sb[k]
        if isinstance(va, (int, float)) and isinstance(vb, (int, float)):
            d = vb - va
            print(f"{k.ljust(W)}{str(va).rjust(12)}{str(vb).rjust(12)}{(f'{d:+.1f}' if d else '0').rjust(12)}")
        else:
            print(f"{k.ljust(W)}{str(va).rjust(12)}{str(vb).rjust(12)}{''.rjust(12)}")
    print("\n验收参考（2026-08-16 诊断）: 持球中位周期 5→≥15 | CF均x +3.2→≥+15 |")
    print("最近防距(对手持球) 9.8→<6 | 最近防距(失球时) 13.4→<8 | 快转失球 127/10场→减半")

if __name__ == "__main__":
    main()
