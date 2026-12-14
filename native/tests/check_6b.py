# check_6b.py: the benchmark's UI checks (0.124.0: the v2 suite, every id new)
#   bench:         the Ask window at two sizes: its profile choices and Start in view (PL_BENCH_PROFILE=full chosen)
#   benchrest:     a lab made busy on purpose (PL_BENCH_BUSY) is said to be busy at rest, in the text and in the .json
#   benchporkchop: 0.94.1, the owner's 0.93.0 run: the two Orbit Lab waits after the porkchop scene finish (they waited for a grid the closed Data panel never took)
#   benchrestore:  after the run every lab, page and panel is as it was (0.124.0: the Collider Lab too), and the window the resize scene resized
#   check_6b.py <PhysicsLab binary> <work folder> bench|benchrest|benchporkchop|benchrestore
import json, os, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from shell_lib import run_app, Bmp

fails = checks = 0
def check(ok, what):
    global fails, checks
    checks += 1
    if not ok:
        fails += 1
        print("FAIL", what)

def part_bench(binary, work):
    for sz in ("880x560", "1280x700"):
        r = run_app(binary, work, f"b_bn_{sz}", {"PL_NEWUI": "on", "PL_OPEN": "settings", "PL_BENCH": "ask", "PL_BENCH_PROFILE": "full"}, frames=40, size=sz)
        h = r.window[1]
        bw, st = r.rects.get("win.benchmark"), r.rects.get("bench.start")
        check(bw is not None and st is not None, f"{sz}: window and Start are drawn")
        if bw and st:
            check(bw[3] <= 0.92 * h + 1 and bw[1] + bw[3] <= h, f"{sz}: window {bw} is at most 92 % of the height {h} and inside")
            check(st[1] >= bw[1] and st[1] + st[3] <= bw[1] + bw[3] and st[1] + st[3] <= h, f"{sz}: Start {st} is in view")
        prof = [r.rects.get("bench.profile." + p) for p in ("quick", "standard", "full")]
        check(all(p is not None for p in prof), f"{sz}: the three profiles Quick, Standard and Full are offered ({prof})")

BENCH = {"PL_BENCH": "start", "PL_BENCH_QUIT": "1", "PL_FIXED_DT": "0", "PL_BENCH_FINISH": "1"}   # (FINISH: the software renderer here would queue frames for seconds)

def report(r):
    out = r.out
    a, b = out.find("PLBENCH-RESULT-BEGIN"), out.find("PLBENCH-RESULT-END")
    return out[a:b] if a >= 0 and b > a else ""

def result_json(r):
    m = re.search(r"^Benchmark json: (.+)$", r.out, re.M)
    if not m or not os.path.exists(m.group(1).strip()):
        return None
    with open(m.group(1).strip(), encoding="utf-8") as f:
        return json.load(f)

def part_benchrest(binary, work):
    shots = os.path.join(os.path.abspath(work), "b_rest_files")   # (a fresh HOME on Linux has no Pictures folder: the files go here)
    os.makedirs(shots, exist_ok=True)
    r = run_app(binary, work, "b_rest", dict(BENCH, PL_BENCH_ONLY="idle.molecule_still", PL_BENCH_BUSY="1", PL_SHOT_DIR=shots), frames=100000, size="880x560", timeout=600)
    ln = [l for l in r.out.splitlines() if l.startswith("PLBENCH-REST ")]
    check(len(ln) == 1 and ln[0].split()[1] == "idle.molecule_still" and ln[0].split()[2] == "busy", f"a lab made busy on purpose is said to be busy ({ln})")
    t = report(r)
    check("AT REST" in t and "idle.molecule_still  busy" in t, "the report's rest table says busy")
    j = result_json(r)
    txt = re.search(r"^Benchmark result: (.+\.txt)$", r.out, re.M)
    check(txt is not None and j is not None and j.get("schema") == 2 and os.path.dirname(txt.group(1)) == shots, "the .json result is written next to the .txt, schema 2")
    check(not any(f.endswith(".tmp") for f in os.listdir(shots)), "no temporary file is left (the .json is renamed into place)")
    if j:
        idle = [i for i in j.get("idle", []) if i.get("id") == "idle.molecule_still"]
        check(len(idle) == 1 and idle[0].get("verdict") == "busy", f"the .json says busy too ({idle})")

def part_benchporkchop(binary, work):
    ids = "orbit.porkchop_live_drag,wait.switch_collider_to_orbit,wait.orbit_porkchop_solve"
    r = run_app(binary, work, "b_porkchop", dict(BENCH, PL_BENCH_ONLY=ids), frames=100000, size="880x560", timeout=900)
    lines = [l for l in r.out.splitlines() if l.startswith(("PLBENCH-WAIT ", "PLBENCH-PREP "))]
    w = [l.split() for l in lines if l.startswith("PLBENCH-WAIT ")]
    ok = True
    for name in ("wait.switch_collider_to_orbit", "wait.orbit_porkchop_solve"):
        ms = [float(x[2]) for x in w if x[1] == name]
        # the cap is 15,000 ms; 0.93.0 hit it every time, 0.94.1 takes 2-110 ms here. 5,000 ms leaves room for a slow build machine.
        good = len(ms) == 3 and max(ms) < 5000 and not any("capped" in " ".join(x) for x in w if x[1] == name)
        ok = ok and good
        check(good, f"{name} finishes after orbit.porkchop_live_drag ({ms} ms)")
    if not ok:   # 0.98.2: the full lines (a capped one names what the lab waited for), so the GitHub log shows the blocker
        for l in lines: print("    " + l)

def part_benchrestore(binary, work):
    ids = ("ui.settings_over_kerr,ui.data_plot_nuclides,mol.h2o_vib_lagrangian,atom.ra_jump_emit_cycle,orbit.earth_twilight_eclipse,bh.kerr_horizon_360,"
           "collider.z_jets_material,ui.window_resize_kerr,wait.switch_orbit_to_atom,idle.bh_static_spin")
    r = run_app(binary, work, "b_restore", dict(BENCH, PL_BENCH_ONLY=ids, PL_BENCH_WARMUP="0.2", PL_BENCH_MEASURE="0.4", PL_OPEN="settings"), frames=100000, size="880x560", timeout=1200)
    st = {l.split()[1]: l.split(" ", 2)[2] for l in r.out.splitlines() if l.startswith("PLBENCH-STATE ")}
    check("before" in st and "after" in st, "the state was printed before and after")
    if "before" in st and "after" in st:
        check(st["before"] == st["after"], f"every lab, page and panel is as it was:\n    before {st['before']}\n    after  {st['after']}")
        check("settings=1" in st["after"], "the Settings page that was open is open again")
        check(" collider=" in st["after"], "the state line has the Collider Lab's settings and event (0.124.0)")
    rs = [l for l in r.out.splitlines() if l.startswith("PLBENCH-RESIZE ")]   # 0.83.0: the resize scene puts the window back exactly
    check(len(rs) == 1 and "exactly as at the start: 880 x 560" in rs[0], f"the window resized by ui.window_resize_kerr is put back exactly ({rs})")
    t = report(r)
    check("collider.z_jets_material" in t and "ui.window_resize_kerr" in t, "the report has the Collider and resize scenes")

if __name__ == "__main__":
    binary, work, part = sys.argv[1], sys.argv[2], sys.argv[3]
    os.makedirs(work, exist_ok=True)
    {"bench": part_bench, "benchrest": part_benchrest, "benchporkchop": part_benchporkchop, "benchrestore": part_benchrestore}[part](binary, work)
    print(f"check_6b {part}: {checks} checks, {fails} failed")
    sys.exit(1 if fails else 0)
