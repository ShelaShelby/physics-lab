#!/usr/bin/env python3
# bench_diff.py: compares two benchmark results (schema 2 .json, Physics Lab 0.124.0 and later) scene by scene and GPU pass by pass.
#
#   python3 native/tools/bench_diff.py <before.json> <after.json> [--fail-on-regress]
#
# The rules are the app's own Compare tab (src/app/bench_json.cpp benchCompare):
#   for each scene (by id and repeat): its p50 fps and 1 % low (more is better), and each GPU pass's p50 (less is better);
#   for each wait (by id): its middle (less is better).
#   change % = the change against the earlier value, signed so that + is better.
#   REGRESS: worse by 10 % or more. WARN: worse by 3 % or more. PASS: better, or within 3 %.
# A scene or wait in only one of the two runs is listed apart and not compared. The rests (at rest: quiet or busy) are listed when their verdict changed.
# With --fail-on-regress the exit code is 2 when any line is REGRESS.
import json
import sys

WARN_PCT, REGRESS_PCT = 3.0, 10.0
PASSES = ("compute", "picture", "copy_ui", "total", "bh_sky", "bh_glare")


def load(path):
    with open(path, encoding="utf-8") as f:
        j = json.load(f)
    if j.get("schema") != 2:
        sys.exit(f"{path}: not a benchmark result of schema 2 (schema {j.get('schema')})")
    return j


def verdict(better_pct):
    if better_pct <= -REGRESS_PCT:
        return "REGRESS"
    if better_pct <= -WARN_PCT:
        return "WARN"
    return "PASS"


def change(before, after, higher_better):
    if before is None or after is None or before <= 0 or after < 0:
        return None
    return 100.0 * (after - before) / before if higher_better else 100.0 * (before - after) / before


def scene_key(s):
    return (s.get("id", ""), int(s.get("repeat", 0)))


def scene_label(key):
    sid, rep = key
    return sid if rep == 0 else f"{sid} (repeat {rep + 1})"


def p50_fps(s):
    p50 = s.get("frames", {}).get("p50_ms", 0) or 0
    return 1000.0 / p50 if p50 > 0 else None


def compare(a, b):
    rows, only = [], []
    sa = {scene_key(s): s for s in a.get("scenes", [])}
    sb = {scene_key(s): s for s in b.get("scenes", [])}
    for key, s in sb.items():
        p = sa.get(key)
        if p is None:
            only.append(("scene", scene_label(key), "only in the later run"))
            continue
        label = scene_label(key)
        rows.append(("scene", label, "p50_fps", p50_fps(p), p50_fps(s), True))
        rows.append(("scene", label, "low1_fps", p.get("frames", {}).get("low1_fps"), s.get("frames", {}).get("low1_fps"), True))
        for name in PASSES:
            gp, gs = p.get("gpu_passes", {}).get(name, {}), s.get("gpu_passes", {}).get(name, {})
            if gp.get("samples", 0) > 0 and gs.get("samples", 0) > 0:
                rows.append(("pass", label, name, gp.get("p50_ms"), gs.get("p50_ms"), False))
    for key in sa:
        if key not in sb:
            only.append(("scene", scene_label(key), "only in the earlier run"))
    wa = {w.get("id"): w for w in a.get("waits", [])}
    for w in b.get("waits", []):
        p = wa.get(w.get("id"))
        if p is None:
            only.append(("wait", w.get("id"), "only in the later run"))
            continue
        rows.append(("wait", w.get("id"), "middle_ms", p.get("middle_ms"), w.get("middle_ms"), False))
    ia = {i.get("id"): i for i in a.get("idle", [])}
    rest = []
    for i in b.get("idle", []):
        p = ia.get(i.get("id"))
        if p is not None and p.get("verdict") != i.get("verdict"):
            rest.append((i.get("id"), p.get("verdict"), i.get("verdict")))
    return rows, only, rest


def main(argv):
    args = [x for x in argv[1:] if not x.startswith("--")]
    if len(args) != 2:
        sys.exit(__doc__ or "usage: bench_diff.py <before.json> <after.json> [--fail-on-regress]")
    a, b = load(args[0]), load(args[1])
    ea, eb = a.get("env", {}), b.get("env", {})
    print(f"before: {args[0]}  ({ea.get('version')}, {ea.get('profile')}, {ea.get('gpu')}, {ea.get('refresh_hz')} Hz)")
    print(f"after:  {args[1]}  ({eb.get('version')}, {eb.get('profile')}, {eb.get('gpu')}, {eb.get('refresh_hz')} Hz)")
    if ea.get("gpu") != eb.get("gpu") or ea.get("refresh_hz") != eb.get("refresh_hz"):
        print("NOTE: the two runs had a different GPU or display rate: their numbers are not like for like.")
    rows, only, rest = compare(a, b)
    counts = {"PASS": 0, "WARN": 0, "REGRESS": 0}
    w = max([len(r[1]) for r in rows] + [10])
    print(f"{'kind':5}  {'id':{w}}  {'metric':10}  {'before':>10}  {'after':>10}  {'change':>8}  verdict")
    for kind, ident, metric, before, after, higher in rows:
        pct = change(before, after, higher)
        if pct is None:
            print(f"{kind:5}  {ident:{w}}  {metric:10}  {'-':>10}  {'-':>10}  {'-':>8}  (no value)")
            continue
        v = verdict(pct)
        counts[v] += 1
        print(f"{kind:5}  {ident:{w}}  {metric:10}  {before:10.2f}  {after:10.2f}  {pct:+7.1f}%  {v}")
    for kind, ident, why in only:
        print(f"{kind:5}  {ident:{w}}  {why}")
    for ident, before, after in rest:
        print(f"rest   {ident:{w}}  {before} -> {after}")
    print(f"PASS {counts['PASS']}, WARN {counts['WARN']}, REGRESS {counts['REGRESS']}")
    if "--fail-on-regress" in argv and counts["REGRESS"]:
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
