#!/usr/bin/env python3
# 0.15 stage 5b: the Atom Lab's element chip and its dropdown (New UI On) in the real app.
#   check_atom_chip.py <PhysicsLab binary> <work folder> [card | classic | classicside | classicsideglow | classicslice | classicsliceglow]   (tests/TESTS.md)
#   rabi (0.114.0): the Laser pulse (Rabi) cloud at its steady state from the card's groups (kGroupsCS uMode 2) against the processor's (1 % over 8 levels).
#   carddirac (0.91.0): the Slice of a Dirac state from the card's Dirac program against the processor: the paths and the two pictures (1 % over 8 levels).
#   card (0.57.0): the Atom Lab's two card programs (render/atom_card.h) on this PC's renderer (Mesa llvmpipe here, NOT the owner's card): their start-up
#   checks against the processor at the same seeds within the derived single-precision limits (atom/atom_card.h), the benchmark's paths, and their guards:
#   the process ended inside the first step (PL_GPU_DIE; 0.76.0: one step, git keeps the run of all five), the next start runs nothing of that program and Settings, Performance names the step; a changed
#   shader tries again; Try again works in the same run.
# References (nothing here is an earlier output of ours): the standard periodic table's places (H in column 1, He in 18, Fe in row 4 column 8, B in row 2 column 13; the lanthanides and
# actinides in two rows below), the spec's words ("1 proton", "0 neutrons"), the element names written in the famous list's own labels, and the app's own old setParam rule that a new element
# gets its usual isotope (the unit test in atom_tests holds the textbook mass numbers). Twelve elements across the table are clicked in the real app (0.76.0; git keeps the run of all 118).
import threading
import os, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from shell_lib import run_app, inside, overlap, prefetch, Bmp, preset_env, preset_paths, preset_bmp

KEYS = ["view", "layer", "zoom", "zoomTo", "focus", "drag", "paused", "yaw", "pitch", "oyaw", "opitch", "ctilt", "czoom", "Z", "N", "usualN", "seed"]

def states(r):
    out = []
    for ln in r.states:
        pos = sorted((ln.find(k + "="), k) for k in KEYS)
        d = {}
        for n, (i, k) in enumerate(pos):
            j = pos[n + 1][0] if n + 1 < len(pos) else len(ln)
            d[k] = ln[i + len(k) + 1:j].strip()
        out.append(d)
    return out

CARD_STEPS = {"slice": ["compile the Slice's dots shader", "link the Slice's dots shader", "the Slice's first small run", "the Slice's check", "the Slice's first full use"],
              "jump": ["compile the jump's groups shader", "link the jump's groups shader", "the jump's first small run", "the jump's check", "the jump's first full use"]}
# 0.124.0: the presets (PL_TEST_PRESET, independent of the benchmark's scene ids), 8 s each, held while a card program's check is undecided (the app ends after the last), in place of the benchmark's atom.slice_drag, atom.jump_all and
# atom.slice_super_drag (0.69.0 gave the benchmark's warm-up 6 s: on Vulkan the steps take their turns, one at a time)
CARD_PRESETS = ["atom:u238_slice_drag", "atom:ra_jump_all", "atom:md_slice_super"]
CARD_BENCH = dict(preset_env(",".join(CARD_PRESETS), dt="0"), PL_TEST_PRESET_EACH="8")   # (the app ends after the last one)

# 0.76.0: one part per scene (a run of all five took 12 min, over the 5-minute part limit). Each part runs the scene on the card and on the processor.
# 0.124.0: the presets (PL_TEST_PRESET) in place of the benchmark's atom.all_classic, atom.side_all_classic, atom.side_all_glow, atom.slice_all_drag and atom.slice_glow_ultra
CLASSIC_SCENES = {"classic": "atom:og_all_classic", "classicside": "atom:og_side_classic", "classicsideglow": "atom:og_side_glow",
                  "classicslice": "atom:og_slice_all", "classicsliceglow": "atom:u238_slice_glow_ultra"}

def classic_part(binary, work, scene):
    # 0.64.0: the Classic Cloud 3D dots from the card (Vulkan): the start-up check passes here (every dot's group, band and place, the squares in the
    # processor's order), the benchmark's Path names the card; made to fail on purpose (PL_CLASSIC_CARDFAIL), the processor's squares are kept and the
    # Path says why. The two pictures (card, processor) of the same moment differ in under 1 % of the pixels by more than 8 levels.
    # 0.65.0: the side view with every electron (Classic and Glow) and the Slice's dots (every electron, Classic; one state, Glow) from the same program:
    # their Paths name the card, the same picture rule.
    os.makedirs(work, exist_ok=True)
    fails = checks = 0
    def check(ok, what):
        nonlocal fails, checks
        checks += 1
        if not ok:
            fails += 1
            print("FAIL", what)
    B = preset_env(scene, shot_frame=30, PL_EXIT_AFTER_FRAMES="40")   # (0.80.1: by frame, not by the clock: ROADMAP fix. 0.124.0: the preset, 10 frames past the picture)
    # 0.96.0: measured 0.5 s, not 2.0 s. The check reads only the picture of frame 30 and the Paths, and the 2.0 s window drew about 125 frames after it
    # (classicsideglow reached the 300 s part limit on GitHub in 0.95.0; 41-46 s a run here, 14-15 s now). The checks are the same.
    runs = {}
    def one(tag, extra):
        d = os.path.join(work, "classic_" + tag); os.makedirs(d, exist_ok=True)
        for f in os.listdir(d):
            if f.endswith(".bmp"): os.remove(os.path.join(d, f))
        runs[tag] = run_app(binary, d, "classic_" + tag, dict(B, **extra), frames=100000, size="1280x800", timeout=900)
    # 0.80.1: the two runs side by side (the picture is taken at a frame, so the load of one does not move the other's; classicsideglow took 300 s on
    # GitHub one after the other, the part limit)
    ts = [threading.Thread(target=one, args=a) for a in (("card", {}), ("cpu", {"PL_CLASSIC_CARDFAIL": "1"}))]
    for t in ts: t.start()
    for t in ts: t.join()
    def paths(out):
        return preset_paths(out)[-1:]   # (0.124.0: the preset's last path, was the benchmark's report)
    out = runs["card"].out
    case = [ln for ln in out.splitlines() if ln.startswith("PLCLASSICCARDCASE ")]
    check("PLCLASSICCARD state=1" in out and len(case) == 1 and re.search(r"0 in another group, \d+ in another band \((\d+) at", case[0]) and " 0 places beyond" in case[0] and "0 keys out of order, 0 squares wrong" in case[0],
          f"classic: the start-up check passes ({case})")
    check(not case or ("| the side view, Glow " in case[0] and "0 beyond their limit" in case[0] and "| the Slice, Glow " in case[0]), f"classic: the side view's and the Slice's checks passed ({case})")
    if scene == "atom:og_all_classic":
        check(any("the Classic dots: the graphics card (Vulkan; its start-up check passed" in p for p in paths(out)), f"classic: the benchmark's Path names the card ({paths(out)})")
        out2 = runs["cpu"].out
        check("PLCLASSICCARD state=-1" in out2 and any("the Classic dots: the processor, because the check was made to fail" in p for p in paths(out2)), f"classic: a failed check keeps the processor's squares and says why ({paths(out2)})")
    elif scene.startswith("atom:og_side"):
        check(sum("the side view's dots: the graphics card (Vulkan; its start-up check passed" in p for p in paths(out)) == 1, f"classic: the side view's Path names the card ({paths(out)})")
    else:
        check(sum("drawn: the graphics card (Vulkan; its start-up check passed" in p for p in paths(out)) == 1, f"classic: the Slice's Path names the card ({paths(out)})")
    for scene in (scene,):
        try:
            a, b = Bmp(os.path.join(work, "classic_card", preset_bmp(scene))), Bmp(os.path.join(work, "classic_cpu", preset_bmp(scene)))
            n = over = 0
            for y in range(0, a.h, 2):
                for x in range(0, a.w, 2):
                    n += 1
                    over += max(abs(p - q) for p, q in zip(a.px(x, y)[:3], b.px(x, y)[:3])) > 8
            print(f"classic: {scene}: {over} of {n} pixels over 8 levels")
            check(n > 0 and over <= 0.01 * n, f"classic: {scene}: the card's picture and the processor's of the same moment: {over} of {n} pixels over 8 levels")
        except Exception as e:
            check(False, f"classic: {scene}: both pictures saved ({e})")
    print(f"{checks} checks, {fails} failed")
    return 1 if fails else 0

def dirac_part(binary, work):
    # 0.91.0: the Slice of a Dirac state (the benchmark's atom.slice_dirac_drag set-up: uranium 4f, j = 7/2, dragged, then still from frame 150 so the ring
    # fills on one plane) from the card's Dirac program against the processor's (the Slice's programs made to fail on purpose, PL_ATOM_CARDFAIL): the card's
    # check passes with its 6 Dirac planes, and the two pictures differ in at most 1 % of the pixels by more than 8 levels (the CLASSIC rule). (While the cut
    # moves, the card's dots arrive a frame after the plane moved, as the one-state Slice's do: the picture is taken still.)
    os.makedirs(work, exist_ok=True)
    fails = checks = 0
    def check(ok, what):
        nonlocal fails, checks
        checks += 1
        if not ok:
            fails += 1
            print("FAIL", what)
    env = {"PL_NEWUI": "on", "PL_ATOM": "1", "PL_NO_MSAA": "1", "PL_TEST_PRESET": "atom:u238_slice_dirac", "PL_TEST_PRESET_STOP": "150"}   # (0.124.0: the preset, was PL_ATOM_BENCHSCENE 41)
    card = run_app(binary, work, "dirac_card", env, frames=320, size="1280x800")
    cpu = run_app(binary, work, "dirac_cpu", dict(env, PL_ATOM_CARDFAIL="1"), frames=320, size="1280x800")
    dr = [ln for ln in card.out.splitlines() if ln.startswith("PLATOMCARDCASE dirac")]
    check("PLATOMCARD slice state=1" in card.out and len(dr) == 6, f"dirac: the Slice's programs pass their check with the 6 Dirac planes ({dr})")
    check("PLATOMCARD slice state=1" not in cpu.out, "dirac: the processor's run keeps the processor's dots (its check made to fail)")
    a, b = Bmp(card.bmp), Bmp(cpu.bmp)
    n = over = 0
    for y in range(0, a.h, 2):
        for x in range(0, a.w, 2):
            n += 1
            over += max(abs(p - q) for p, q in zip(a.px(x, y)[:3], b.px(x, y)[:3])) > 8
    print(f"dirac: the still Slice: {over} of {n} pixels over 8 levels")
    check((a.w, a.h) == (b.w, b.h) and n > 0 and over <= 0.01 * n, f"dirac: the card's picture and the processor's of the still Slice: {over} of {n} pixels over 8 levels")
    print(f"{checks} checks, {fails} failed")
    return 1 if fails else 0

def stark_part(binary, work):
    # 0.93.0: the cloud of a parabolic state in the electric field (the benchmark's atom.stark_drag set-up: hydrogen 5s as (4, 0, 0), Cloud 3D, Glow, Ultra, the
    # field dragged, then still from frame 150) from the card's Stark program against the processor's (the Slice's programs made to fail on purpose,
    # PL_ATOM_CARDFAIL): the card's check passes with its 3 Stark planes, and the two pictures differ in at most 1 % of the pixels by more than 8 levels.
    os.makedirs(work, exist_ok=True)
    fails = checks = 0
    def check(ok, what):
        nonlocal fails, checks
        checks += 1
        if not ok:
            fails += 1
            print("FAIL", what)
    # 0.96.0: the picture is taken once the still cloud has all its dots (PL_ATOM_SETTLE: full for 10 frames from frame 160), at most frame 3000. It was taken at
    # frame 320: the cloud fills by the clock, and on GitHub (0.95.0) the card's picture held about half the cloud then (14,133 lit pixels, 29,278 here).
    # The limit is the same.
    env = {"PL_NEWUI": "on", "PL_ATOM": "1", "PL_NO_MSAA": "1", "PL_TEST_PRESET": "atom:h_stark_drag", "PL_TEST_PRESET_STOP": "150", "PL_ATOM_SETTLE": "160:20"}   # (0.124.0: the preset, was PL_ATOM_BENCHSCENE 48)
    card = run_app(binary, work, "stark_card", env, frames=3000, size="1280x800")
    cpu = run_app(binary, work, "stark_cpu", dict(env, PL_ATOM_CARDFAIL="1"), frames=3000, size="1280x800")
    st = [ln for ln in card.out.splitlines() if ln.startswith("PLATOMCARDCASE stark")]
    # 0.107.3: 4 Stark cases (atom_card.cpp starkCheckCases: (2, 1, 2) of n = 6 added)
    check("PLATOMCARD slice state=1" in card.out and len(st) == 4, f"stark: the Slice's programs pass their check with the 4 Stark planes ({st})")
    check("PLATOMCARD slice state=1" not in cpu.out, "stark: the processor's run keeps the processor's dots (its check made to fail)")
    a, b = Bmp(card.bmp), Bmp(cpu.bmp)
    n = over = lit = 0
    for y in range(0, a.h, 2):
        for x in range(0, a.w, 2):
            n += 1
            pa, pb = a.px(x, y)[:3], b.px(x, y)[:3]
            over += max(abs(p - q) for p, q in zip(pa, pb)) > 8
            lit += max(pa) > 40
    print(f"stark: the still cloud: {over} of {n} pixels over 8 levels ({lit} lit)")
    check(lit > 0.01 * n, f"stark: the cloud is drawn ({lit} of {n} pixels lit)")
    check((a.w, a.h) == (b.w, b.h) and n > 0 and over <= 0.01 * n, f"stark: the card's picture and the processor's of the still cloud: {over} of {n} pixels over 8 levels")
    print(f"{checks} checks, {fails} failed")
    return 1 if fails else 0

def rabi_part(binary, work):
    # 0.114.0: the Laser pulse (Rabi) mode's cloud (hydrogen 1s <-> 2p0, Cloud 3D, Glow, Ultra), the laser held on with decay at Omega = 2 Gamma,
    # Delta = 1 Gamma, Playback speed 30 (1 / Gamma shown as 1/3 s), Motion off (the cloud turns, the clock runs): by frame 890 (14.2 s, 43 lifetimes) the state is at the optical Bloch steady state
    # (Steck, Rubidium 87 D Line Data rev 2.3.4, eq. 47: rho_22 = (Omega^2 / 4) / (Delta^2 + Gamma^2 / 4 + Omega^2 / 2) = 1 / 3.25), a mixed state:
    # grey dots and coloured dots. The picture of the groups from the card (kGroupsCS uMode 2) and the one from the processor (the card's groups made to
    # fail on purpose, PL_VK_CARDFAIL=groups) differ in at most 1 % of the pixels by more than 8 levels. Both runs end at frame 900 (the same turn; the
    # cloud is full by then).
    os.makedirs(work, exist_ok=True)
    fails = checks = 0
    def check(ok, what):
        nonlocal fails, checks
        checks += 1
        if not ok:
            fails += 1
            print("FAIL", what)
    def astate(r):
        v = [ln[9:] for ln in r.out.splitlines() if ln.startswith("PLASTATE ")]
        return dict(t.split("=", 1) for t in v[-1].split("\t") if "=" in t) if v else {}
    env = {"PL_NEWUI": "on", "PL_ATOM": "1", "PL_NO_MSAA": "1", "PL_MOTION": "off", "PL_FIXED_DT": "0.016", "PL_SCRIPT": "890:astate",
           "PL_ATOM_SET": "view=Cloud 3D;cstyle=Glow;cdens=Ultra;rabi=On;rabiDecay=On;rabiOmega=2;rabiDelta=1;speed=30", "PL_ATOM_DO": "rabifire", "PL_VK_VALIDATION": "1"}
    calls = [((binary, work, "rabi_card", env), dict(frames=900, size="1280x800")), ((binary, work, "rabi_cpu", dict(env, PL_VK_CARDFAIL="groups")), dict(frames=900, size="1280x800"))]
    prefetch(calls)   # (the two runs side by side)
    card, cpu = [run_app(*c, **kw) for c, kw in calls]
    for tag, r in (("card", card), ("processor", cpu)):
        st = astate(r)
        check(st.get("rabiOn") == "1" and st.get("rabiLaser") == "1", f"rabi ({tag}): the mode is on with the laser held on ({st.get('rabiOn')}, {st.get('rabiLaser')})")
        r22, pur = float(st.get("rabi22", "nan")), float(st.get("rabiPurity", "nan"))
        check(abs(r22 - 1 / 3.25) < 1e-4, f"rabi ({tag}): rho_22 at the steady state 1 / 3.25 (Steck eq. 47): {r22}")
        check(0.5 < pur < 0.999, f"rabi ({tag}): a mixed state: purity {pur}")
        grey, shown = int(float(st.get("rabiGrey", "0"))), int(float(st.get("rabiShown", "0")))
        check(0 < grey < shown, f"rabi ({tag}): grey dots (the mixed part) and coloured dots: {grey} grey of {shown} shown")
        check("PLVK validation errors=0 " in r.out, f"rabi ({tag}): no Vulkan validation errors ({[ln for ln in r.out.splitlines() if ln.startswith('PLVK validation')]})")
    a, b = Bmp(card.bmp), Bmp(cpu.bmp)
    n = over = lit = 0
    for y in range(0, a.h, 2):
        for x in range(0, a.w, 2):
            n += 1
            pa, pb = a.px(x, y)[:3], b.px(x, y)[:3]
            over += max(abs(p - q) for p, q in zip(pa, pb)) > 8
            lit += max(pa) > 40
    print(f"rabi: the steady-state cloud: {over} of {n} pixels over 8 levels ({lit} lit)")
    check(lit > 0.01 * n, f"rabi: the cloud is drawn ({lit} of {n} pixels lit)")
    check((a.w, a.h) == (b.w, b.h) and n > 0 and over <= 0.01 * n, f"rabi: the card's picture and the processor's of the steady-state cloud: {over} of {n} pixels over 8 levels")
    print(f"{checks} checks, {fails} failed")
    return 1 if fails else 0

def card_part(binary, work):
    os.makedirs(work, exist_ok=True)
    fails = checks = 0
    def check(ok, what):
        nonlocal fails, checks
        checks += 1
        if not ok:
            fails += 1
            print("FAIL", what)
    def folder(name):
        d = os.path.join(work, name); os.makedirs(d, exist_ok=True)
        for f in os.listdir(d): os.remove(os.path.join(d, f))
        return d
    def read(path):
        return open(path, encoding="utf-8").read() if os.path.exists(path) else ""
    def lines_of(log, which):
        return "\n".join(ln for ln in log.splitlines() if ln.startswith(f"[vulkan] [{which}] "))   # (Vulkan's guards)
    # one normal run of both scenes, the steps of every die run and the runs after them, in parallel
    BIG = dict(frames=100000, size="880x560", timeout=1500)
    dirs = {"ok": folder("card_ok")}
    calls = [((binary, work, "card_ok", dict(CARD_BENCH, PL_SETTINGS=os.path.join(dirs["ok"], "settings.txt"))), BIG)]
    for which, steps in CARD_STEPS.items():
        for i, st in enumerate(steps[:1]):   # (0.76.0: one step per program: the guard is the same for every step; git keeps the runs of all five)
            d = folder(f"card_die_{which}{i}")
            dirs[(which, i)] = d
            calls.append(((binary, work, f"card_die_{which}{i}", dict(CARD_BENCH, PL_SETTINGS=os.path.join(d, "settings.txt"), PL_GPU_DIE=st)), BIG))
    prefetch(calls)
    results = [run_app(*a, **kw) for a, kw in calls]
    ok = results[0]
    out = ok.out
    # 1. the start-up checks passed, every case within its limits
    check("PLATOMCARD slice state=1" in out and "PLATOMCARD jump state=1" in out, "card: both programs pass their start-up check here")
    cases = [ln for ln in out.splitlines() if ln.startswith("PLATOMCARDCASE ")]
    sl = [ln for ln in cases if ln.startswith("PLATOMCARDCASE slice")]
    jp = [ln for ln in cases if ln.startswith("PLATOMCARDCASE jump")]
    def slice_ok(ln):
        m = re.search(r"(\d+) answered differently \((\d+) within the rounding there\); points (\d+) beyond their limit", ln)
        return m and m.group(1) == m.group(2) and m.group(3) == "0"
    check(len(sl) == 7 and sum("(a superposition's state)" in ln for ln in sl) == 2 and all(slice_ok(ln) for ln in sl), f"card: the Slice's dots at 7 planes (0.64.0: two of a superposition's states), the same seeds: every point within its derived limit, every differing answer within the rounding at its margin {sl}")
    dr = [ln for ln in cases if ln.startswith("PLATOMCARDCASE dirac")]   # 0.91.0: the Slice's Dirac program, in the same check
    check(len(dr) == 6 and all(slice_ok(ln) for ln in dr), f"card: the Slice's Dirac dots at 6 planes (0.91.0), the same numbers as tryDiracOnPlane: every point within its derived limit, every differing answer within the rounding {dr}")
    check(len(jp) == 3 and all(re.search(r": 0 of \d+ groups differ", ln) for ln in jp), f"card: the jump's groups equal the processor's exactly {jp}")
    # 2. the path printed says which path ran and why (0.124.0: each preset's last PLTEST-PATH line, was the benchmark's report)
    paths = [p for n in CARD_PRESETS for p in preset_paths(out, n)[-1:]]
    check(any("the Slice's new dots: the graphics card (its start-up check passed" in p for p in paths) and any("drawn from a buffer on the graphics card; the jump's groups: the graphics card (its start-up check passed" in p for p in paths),
          f"card: the path names the card for both programs, with the check {paths}")
    # 0.64.0: the Slice of a superposition (atom:md_slice_super, was atom.slice_super_drag) from the card too
    check(sum("the Slice's new dots: the graphics card (its start-up check passed" in p for p in paths) >= 2, f"card: atom.slice_super_drag's Path names the graphics card {paths}")
    # 3. the log: every step in order with its time, the whole path succeeded, kept "ok", no marker left
    log = read(os.path.join(dirs["ok"], "gpu-paths-log.txt"))
    st = read(os.path.join(dirs["ok"], "settings.txt"))
    for which, steps in CARD_STEPS.items():
        part = lines_of(log, which)
        at, missing = 0, []
        for w in [x for s_ in steps for x in ("begin " + s_, "end " + s_)] + ["the whole path succeeded"]:
            k = part.find(w, at)
            if k < 0: missing.append(w)
            else: at = k
        timed = all(re.search(r"end " + re.escape(s_) + r"[^\n]* in \d+ ms", part) for s_ in steps[:2])
        check(not missing and timed, f"card: {which}: the log names every step in order, the compile and link with their times (missing: {missing})")
        check(f"gpuvk{which}=ok | vulkan {which} " in st and not os.path.exists(os.path.join(dirs["ok"], f"gpu-vk{which}-step.txt")), f"card: {which}: kept as ok in the settings file, no marker left")
    # 4. the process ended inside each step: the marker names it; the next start runs nothing of that program, the processor is used, Settings names the step
    after = []
    for which, steps in CARD_STEPS.items():
        for i, s_ in enumerate(steps[:1]):
            d = dirs[(which, i)]
            after.append(((binary, work, f"card_after_{which}{i}", {"PL_ATOM": "1", "PL_SETTINGS": os.path.join(d, "settings.txt"), "PL_OPEN": "settings", "PL_ATOM_SET": "Z=92;view=Slice" if which == "slice" else "Z=88"}),
                          dict(frames=40, size="880x560", timeout=900)))
    for which, steps in CARD_STEPS.items():
        for i, s_ in enumerate(steps[:1]):
            mk = os.path.join(dirs[(which, i)], f"gpu-vk{which}-step.txt")
            marker = read(mk)
            check(f"step={s_}\n" in marker and f"version=vulkan {which} " in marker, f"card: {which}: the process ended inside '{s_}': the marker names the step ({marker!r})")
    prefetch(after)
    for k, (which, steps) in enumerate(CARD_STEPS.items()):
        for i, s_ in enumerate(steps[:1]):
            a, kw = after[k]
            r = run_app(*a, **kw)
            d = dirs[(which, i)]
            lg = lines_of(read(os.path.join(d, "gpu-paths-log.txt")), which)
            said = [n for n in r.notes if n.startswith(f"atom{which} ") and "stopped the app last time" in n and f"'{s_}'" in n]
            check(f"PLATOMCARD {which} state=-1" in r.out and not any(("begin " + x) in lg for x in steps) and said,
                  f"card: {which}: after '{s_}' nothing of the program runs, the processor is used, Settings names the step (said {bool(said)})")
            txt = read(os.path.join(d, "settings.txt"))
            check(f"gpuvk{which}=off | vulkan {which} " in txt and (f"| {s_}\n" in txt or f"| {s_} | app " in txt) and not os.path.exists(os.path.join(d, f"gpu-vk{which}-step.txt")), f"card: {which}: the settings file keeps it off with the step '{s_}', the marker gone")
    # 5. a changed shader tries again (and passes here); Try again passes in the same run
    for which in CARD_STEPS:
        sf = os.path.join(dirs[(which, 0)], "settings.txt")
        sf2 = os.path.join(dirs[(which, 0)], "settings_shader.txt")
        with open(sf2, "w", encoding="utf-8") as f: f.write(read(sf))
        r5 = run_app(binary, work, f"card_shader_{which}", dict(CARD_BENCH, PL_SETTINGS=sf2, **{f"PL_GPU_{which.upper()}SHADER": f"{which} 0000000000000000"}), frames=100000, size="880x560", timeout=1500)
        check(f"PLATOMCARD {which} state=1" in r5.out, f"card: {which}: a changed shader tries again (and passes here)")
    sf = os.path.join(dirs[("slice", 0)], "settings.txt")
    r4 = run_app(binary, work, "card_again", {"PL_ATOM": "1", "PL_SETTINGS": sf, "PL_OPEN": "settings:gpuslice", "PL_ATOM_SET": "Z=92;view=Slice", "PL_SCRIPT": "14:click=gpuslice.again"}, frames=90, size="880x560", timeout=900)
    # (the cut does not move here, so no new dots are asked for: its first full use waits; the settings file no longer keeps it off)
    check(not r4.scripted_missing() and "PLATOMCARD slice state=1" in r4.out and "gpuvkslice=off" not in read(sf), f"card: Try again: the Slice's program is made and checked again in the same run ({r4.scripted_missing()})")
    print(f"{checks} checks, {fails} failed")
    return 1 if fails else 0

# standard periodic table: (Z, row, column) for a few; lanthanide row 9, actinide row 10 in the app's own numbering
PLACES = [(1, 1, 1), (2, 1, 18), (5, 2, 13), (6, 2, 14), (11, 3, 1), (26, 4, 8), (36, 4, 18), (57, 9, 3), (58, 9, 4), (71, 9, 17), (89, 10, 3), (91, 10, 5), (103, 10, 17), (118, 7, 18)]   # (Z, row, column); rows 9 and 10: lanthanides La-Lu and actinides Ac-Lr, 15 each, under group 3 to group 17 (column 2 holds the * and ** marks)

def nucleon_part(binary, work):
    # 0.128.0: hydrogen, Electrons: Hydrogen-like, Superposition: On, Cloud 3D, Glow, Ultra, zoomed to one nucleon (PL_ATOM_DO=nucleon, the Quarks layer).
    # The cloud (a0 = 52,918 fm wide) has no dot on a picture a few fm wide, so its groups and dots are not made (cloudOffView=1). The picture must be the one the
    # cloud's full pass gives (PL_ATOM_OFFVIEW=draw): at most 1 % of the pixels over 8 levels. At Atom zoom the cloud is still made and drawn (cloudOffView=0).
    os.makedirs(work, exist_ok=True)
    fails = checks = 0
    def check(ok, what):
        nonlocal fails, checks
        checks += 1
        if not ok:
            fails += 1
            print("FAIL", what)
    def astate(r):
        v = [ln[9:] for ln in r.out.splitlines() if ln.startswith("PLASTATE ")]
        return dict(t.split("=", 1) for t in v[-1].split("\t") if "=" in t) if v else {}
    env = {"PL_NEWUI": "on", "PL_ATOM": "1", "PL_NO_MSAA": "1", "PL_MOTION": "off", "PL_FIXED_DT": "0.016", "PL_SCRIPT": "150:astate", "PL_VK_VALIDATION": "1",
           "PL_ATOM_SET": "Z=1;N=0;elec=Hydrogen-like;super=On;view=Cloud 3D;cstyle=Glow;cdens=Ultra"}
    calls = [((binary, work, "nucleon_skip", dict(env, PL_ATOM_DO="nucleon")), dict(frames=160, size="1280x800")),
             ((binary, work, "nucleon_full", dict(env, PL_ATOM_DO="nucleon", PL_ATOM_OFFVIEW="draw")), dict(frames=160, size="1280x800")),
             ((binary, work, "nucleon_atom", env), dict(frames=160, size="1280x800"))]
    prefetch(calls)
    skip, full, atomz = [run_app(*c, **kw) for c, kw in calls]
    st = [astate(r) for r in (skip, full, atomz)]
    check(st[0].get("layer") == "Quarks" and st[0].get("super") == "On" and st[0].get("elec") == "Hydrogen-like", f"nucleon: the Quarks layer with a superposition ({st[0].get('layer')}, {st[0].get('super')}, {st[0].get('elec')})")
    check(st[0].get("cloudOffView") == "1", f"nucleon: the off-picture cloud is not made ({st[0].get('cloudOffView')})")
    check(st[1].get("layer") == "Quarks" and st[1].get("cloudOffView") == "0", f"nucleon: PL_ATOM_OFFVIEW=draw makes it as before ({st[1].get('layer')}, {st[1].get('cloudOffView')})")
    check(st[2].get("layer") == "Atom" and st[2].get("cloudOffView") == "0" and st[2].get("cloudGpuDrawn") == "1", f"nucleon: at Atom zoom the cloud is drawn ({st[2].get('layer')}, {st[2].get('cloudOffView')}, {st[2].get('cloudGpuDrawn')})")
    for tag, r in (("skip", skip), ("full", full), ("atom", atomz)):
        check("PLVK validation errors=0 " in r.out, f"nucleon ({tag}): no Vulkan validation errors ({[ln for ln in r.out.splitlines() if ln.startswith('PLVK validation')]})")
    a, b = Bmp(skip.bmp), Bmp(full.bmp)
    n = over = lit = 0
    for y in range(0, a.h, 2):
        for x in range(0, a.w, 2):
            n += 1
            pa, pb = a.px(x, y)[:3], b.px(x, y)[:3]
            over += max(abs(p - q) for p, q in zip(pa, pb)) > 8
            lit += max(pa) > 40
    print(f"nucleon: the nucleon with and without the cloud's pass: {over} of {n} pixels over 8 levels ({lit} lit)")
    check(lit > 0.01 * n, f"nucleon: the nucleon and its quarks are drawn ({lit} of {n} pixels lit)")
    check((a.w, a.h) == (b.w, b.h) and n > 0 and over <= 0.01 * n, f"nucleon: the same picture with and without the cloud's pass: {over} of {n} pixels over 8 levels")
    print(f"{checks} checks, {fails} failed")
    return 1 if fails else 0

def main():
    binary, work = sys.argv[1], sys.argv[2]
    if len(sys.argv) > 3 and sys.argv[3] == "card":
        return card_part(binary, work)
    if len(sys.argv) > 3 and sys.argv[3] == "carddirac":
        return dirac_part(binary, work)
    if len(sys.argv) > 3 and sys.argv[3] == "cardstark":
        return stark_part(binary, work)
    if len(sys.argv) > 3 and sys.argv[3] == "rabi":
        return rabi_part(binary, work)
    if len(sys.argv) > 3 and sys.argv[3] == "nucleon":
        return nucleon_part(binary, work)
    if len(sys.argv) > 3 and sys.argv[3] in CLASSIC_SCENES:
        return classic_part(binary, work, CLASSIC_SCENES[sys.argv[3]])
    os.makedirs(work, exist_ok=True)
    fails = checks = 0
    def check(ok, what):
        nonlocal fails, checks
        checks += 1
        if not ok:
            fails += 1
            print("FAIL", what)
    base = {"PL_ATOM": "1", "PL_NEWUI": "on"}
    def go(name, script, extra=None, frames=60, size="1280x800"):
        r = run_app(binary, work, name, dict(base, PL_SCRIPT=script, **(extra or {})), frames=frames, size=size)
        return r

    # ---- A: the dropdown opens under the chip, never over it, 118 cells of at least 28 u in the table's places ----
    r = go("chip_a", "10:click=top.chip", {"PL_ATOM_SET": "Z=92"})
    check(not r.scripted_missing(), f"A: the chip can be clicked {r.scripted_missing()}")
    panel, chip = r.rects.get("panel.chip"), r.rects.get("chip")
    check(panel is not None and chip is not None, "A: the dropdown is open and the chip is on screen")
    dpi = r.window[2] if r.window else 1.0
    if panel and chip:
        check(not overlap(panel, chip), f"A: the dropdown does not cover the chip: panel {panel} chip {chip}")
        check(panel[1] >= chip[1] + chip[3] - 0.5, "A: the dropdown starts below the chip")
        check(inside(panel, r.window[0], r.window[1]), f"A: the dropdown is inside the window {panel}")
        cells = {z: r.rects.get(f"pt.{z}") for z in range(1, 119)}
        check(all(cells.values()), "A: all 118 element cells are drawn")
        if all(cells.values()):
            check(min(c[2] for c in cells.values()) >= 28 * dpi - 0.5, f"A: every cell is at least 28 u wide (smallest {min(c[2] for c in cells.values()):.1f} px, 28 u = {28 * dpi:.1f})")
            check(all(inside(c, r.window[0], r.window[1]) and c[0] >= panel[0] and c[0] + c[2] <= panel[0] + panel[2] + 0.5 for c in cells.values()), "A: every cell is inside the dropdown")
            zs = sorted(cells)
            clash = sum(1 for i in zs for j in zs if i < j and overlap(cells[i], cells[j]))
            check(clash == 0, f"A: no two cells overlap ({clash})")
            x0 = cells[1][0]
            xstep = (cells[2][0] - cells[1][0]) / 17.0           # He sits in column 18, H in column 1
            ystep = cells[3][1] - cells[1][1]                    # Li is one row below H
            for z, row, c in PLACES:
                okx = abs(cells[z][0] - (x0 + (c - 1) * xstep)) < 1.0
                if row <= 7: oky = abs(cells[z][1] - (cells[1][1] + (row - 1) * ystep)) < 1.0
                else: oky = cells[z][1] > cells[118][1] + 0.5 * ystep and abs(cells[z][1] - cells[57 if row == 9 else 89][1]) < 1.0
                check(okx and oky, f"A: element {z} sits in the standard place (row {row}, column {c})")
            check(cells[58][1] < cells[91][1] and abs(cells[58][1] - cells[71][1]) < 1 and abs(cells[91][1] - cells[103][1]) < 1, "A: lanthanides and actinides are two rows below the table")
    chip_texts = [t for _, _, t in r.texts]
    # 0.38 (the owner's new look): the symbol moved into the element's tile at the chip's left, so the words are "Uranium-238" (they were "U · Uranium-238"); reference changed on purpose
    check("Uranium-238" in chip_texts and "U" in chip_texts and "92 protons · 146 neutrons" in chip_texts, f"A: the chip shows the tile U and says Uranium-238 / 92 protons · 146 neutrons")

    # ---- B: elements in every part of the table can be reached by a click (0.76.0: 12 of the 118, the corners, each block and both rows below; git keeps the run of all) ----
    step = 5
    ZS = (1, 2, 3, 10, 21, 26, 36, 57, 71, 89, 103, 118)
    script = ";".join(f"{10 + step * k}:click=pt.{z};{14 + step * k}:state" for k, z in enumerate(ZS))
    script = "6:click=top.chip;" + script
    rb = go("chip_b", script, frames=10 + step * (len(ZS) + 1) + 10)
    sb = states(rb)
    check(not rb.scripted_missing(), f"B: every scripted click found its cell {rb.scripted_missing()[:3]}")
    check(len(sb) == len(ZS), f"B: {len(ZS)} states ({len(sb)})")
    if len(sb) == len(ZS):
        wrong = [z for k, z in enumerate(ZS) if sb[k]["Z"] != str(z)]
        check(not wrong, f"B: clicking element Z gives Z (wrong: {wrong[:5]})")
        wrongN = [z for k, z in enumerate(ZS) if sb[k]["N"] != sb[k]["usualN"]]
        check(not wrongN, f"B: the neutrons are the usual isotope's (wrong: {wrongN[:5]})")

    # ---- C: the steppers, the sliders, usual and the famous isotopes ----
    sc = ("6:click=top.chip;10:click=chip.z.inc;14:state;16:click=chip.z.dec;18:click=chip.z.dec;22:state;"
          "24:click=chip.n.inc;28:state;30:click=chip.n.dec;32:click=chip.n.dec;36:state;38:click=chip.usual;42:state;"
          "44:click=fam.2;48:state;50:click=chip.z.slider@0.5;54:state;56:click=chip.n.slider@0;60:state")
    rc = go("chip_c", sc, {"PL_ATOM_SET": "Z=6;N=6"}, frames=70)
    s = states(rc)
    check(not rc.scripted_missing(), f"C: every control was found {rc.scripted_missing()}")
    if len(s) == 8:
        check((s[0]["Z"], s[0]["N"]) == ("7", "7"), f"C: Protons + from carbon-12 gives nitrogen-14 (Z 7, N 7): {s[0]['Z']} {s[0]['N']}")
        check((s[1]["Z"], s[1]["N"]) == ("5", "6"), f"C: Protons - twice gives boron-11 (Z 5, N 6): {s[1]['Z']} {s[1]['N']}")
        check((s[2]["Z"], s[2]["N"]) == ("5", "7"), f"C: Neutrons + gives boron-12: {s[2]['N']}")
        check((s[3]["Z"], s[3]["N"]) == ("5", "5"), f"C: Neutrons - twice gives boron-10: {s[3]['N']}")
        check(s[4]["N"] == s[4]["usualN"] == "6", f"C: usual gives boron-11 again: {s[4]['N']}")
        check((s[5]["Z"], s[5]["N"]) == ("2", "1"), f"C: the famous list's Helium-3 sets 2 protons, 1 neutron: {s[5]['Z']} {s[5]['N']}")
        check(55 <= int(s[6]["Z"]) <= 63, f"C: the Protons slider in the middle gives about Z 60: {s[6]['Z']}")
        check(int(s[6]["N"]) == int(s[6]["usualN"]), "C: ... with that element's usual neutrons")
        check(int(s[7]["N"]) < int(s[6]["N"]) and int(s[7]["N"]) >= 0, f"C: the Neutrons slider at its left end gives fewer neutrons: {s[6]['N']} -> {s[7]['N']}")
    else:
        check(False, f"C: eight states ({len(s)})")
    # ---- D: Esc, a click outside and a second click on the chip close it (stage 5f: the dropdown steps aside from the Atom card, so it now covers the left of the picture; the outside click is at 770,600, between it and the Controls panel) ----
    for name, scr in (("esc", "10:click=top.chip;20:key=escape"), ("outside", "10:click=top.chip;20:clickxy=770,600"), ("again", "10:click=top.chip;20:click=top.chip")):
        rd = go("chip_d_" + name, scr, frames=34)
        check("panel.chip" not in rd.rects, f"D: {name} closes the dropdown")
    ro = go("chip_d_open", "10:click=top.chip", frames=34)
    check("panel.chip" in ro.rects, "D: (control) it is open without the closing action")

    # ---- E: the words, singular and plural ----
    for z, n, words in ((1, 0, "1 proton · 0 neutrons"), (1, 1, "1 proton · 1 neutron"), (2, 1, "2 protons · 1 neutron")):
        re_ = go(f"chip_e_{z}_{n}", "", {"PL_ATOM_SET": f"Z={z};N={n}"}, frames=20)
        check(words in [t for _, _, t in re_.texts], f"E: Z={z} N={n} says '{words}'")

    # ---- E2 (0.38.1): the element's tile in the chip writes its atomic number at the Caption size of docs/ui-0.15/DESIGN.md (13 u, floor 12 px), never smaller
    #      (0.38 drew it at 80 % of Caption, about 10 px, and outside the text log). Reference: DESIGN.md section 1, the type scale.
    for tsz in ("small", "normal"):
        rt = go(f"chip_tile_{tsz}", "", {"PL_ATOM_SET": "Z=92", "PL_TEXTSIZE": tsz}, frames=20)
        if rt.window:
            want = max(12, int(13 * rt.window[2] * rt.window[3] + 0.5))
            got = [(k, px) for k, px, t in rt.texts if t == "92"]
            check(("caption", float(want)) in got, f"E2: text size {tsz}: the tile's '92' is a Caption text of {want} px: {got}")
        else:
            check(False, f"E2: text size {tsz}: the app printed its window line")

    # ---- F: Build another and Reshuffle live in the Nucleus panel, in the nucleus view only ----
    rf = go("chip_f", "76:click=nucleus.reshuffle;82:state", {"PL_ATOM_SET": "Z=6;N=6;view=Orbit", "PL_ATOM_DO": "nucleus"}, frames=96)
    sf = states(rf)
    check(not rf.scripted_missing() and len(sf) == 1 and sf[0]["seed"] == "1", f"F: Reshuffle in the Nucleus panel reshuffles once {sf[0]['seed'] if sf else None} {rf.scripted_missing()}")
    rg = go("chip_g", "26:click=nucleus.reshuffle", {"PL_ATOM_SET": "Z=6;N=6;view=Orbit"}, frames=40)
    check(any("nucleus.reshuffle" in l for l in rg.scripted_missing()), "F: in the atom view the Reshuffle button is not offered")
    print(f"{checks} checks, {fails} failed")
    return 1 if fails else 0

if __name__ == "__main__":
    sys.exit(main())
