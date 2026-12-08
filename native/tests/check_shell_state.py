#!/usr/bin/env python3
# 0.15 stage 3, 0.16 stage 1b: the Orbit Lab's top-10 controls through the New UI give exactly the same lab state as through the OLD side panel (compare state, not pixels). The old panel is gone: its
# states are the saved runs of the last build that had it (tests/reference/old_ui_runs.json; shell_lib.old_run).
#   check_shell_state.py <PhysicsLab binary> <work folder> [a|b]
# 0.106.0: two parts, so each stays well under run_group.py's 5-minute limit (the whole took 287-300 s on GitHub). No check was dropped or changed.
#   a  the top-10 controls (one run of the app) and "slow time to watch it turn" (one run)
#   b  "controls of stage 4" and "journey" (two runs)
#   no part: both, as before
# Both runs press the same things through the real input path (PL_SCRIPT = mouse clicks on the controls, found by their names), starting from the same paused lab:
#   Play and Pause, Today, a jump to the date of Halley's 1986 closest approach, the Time speed slider, Moons / Famous comets / Belts and Oort cloud, Planet physics Real and
#   General relativity, Sizes Easy to see, Trails Full orbit trails, the 3D view, pick Earth (last: Today and a date jump would let it go), and Save picture.
# The state printed (PLSTATE: date, simulated time, pause, Time speed, the switches, the selection, follow) must be identical, except two things that cannot be:
#   zoom   Pick Earth zooms "so the planet fills the picture", and the picture is a different size in the two layouts (the full window against the window minus the side column)
#   tspeed a click lands on a whole pixel of the slider, and the two sliders are not the same width: the two values must agree within one pixel of travel (0.04 of the scale,
#          about 0.03 per pixel; log10 of seconds per second); the mouse is a whole number of pixels, so exact equality is not possible for a slider
# It also checks that Save picture made one PNG in each. No hash is compared; nothing here is an earlier output of ours: both sides are the real app.
import os, sys, glob
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from shell_lib import run_app, old_run

OLD = ("10:click=▶ Play;14:click=❚❚ Pause;18:click=☉ Reset to today;22:click=Halley at its closest, 1986;26:click=##tspeed@0.3;30:click=Moons;34:click=Famous comets;38:click=Belts and Oort cloud;"
       "42:click=Real;46:click=General relativity (1PN);50:click=##sizes;54:click=Easy to see;58:click=##trails;62:click=Full orbit trails;66:click=##view;70:click=3D (rotatable);"
       "74:click=Earth;78:click=shot;100:state")
NEW = ("10:click=top.play;14:click=top.play;18:click=top.today;22:click=top.chip;26:click=jump.1986-02-09;30:key=escape;34:key=escape;38:click=speed.slider@0.3;42:key=escape;"
       "46:key=escape;50:click=show.moons;56:click=show.comets;62:click=show.belts;68:click=show.physics@0.8;74:click=show.gr;80:key=escape;84:key=escape;88:click=scale.sizes@0.8;"
       "94:click=scale.trails@0.8;100:key=escape;104:click=tool.view.3d;108:click=ctl.sec.pick;114:click=pick.Earth;120:click=top.menu;124:click=menu.save;136:state")
# 0.15 stage 4, the controls that moved in this stage (more runs, from Earth selected and followed): Drag moves the view, Spin, Sky, Constellations, Dwarf planets, Far-away things, Real + the
# wobble tick box, Follow, the card's "Slow time to watch moons", Reset view (run 2); Mercury's "Slow time to watch it turn" (run 3); the Journey, started at the same frame 20 frames
# before the state is read (run 4)
OLD2 = ("10:click=##view;14:click=3D (rotatable);18:click=⟲ Drag rotates the view;22:click=⟳ Spin: off;26:click=##sky;30:click=Full;34:click=##cons;38:click=Lines;42:click=Dwarf planets;"
        "46:click=Far-away things (zoom out to find them);50:click=Real;54:click=Exaggerate the Sun's wobble (×50);58:click=◉ Following;62:click=Slow time to watch moons;66:click=↺ Reset view;80:state")
# (0.74.0: NEW2's seven Esc presses are gone: these controls are all in the Controls panel, which Esc does not close, so the presses closed nothing (checked on 0.73.1's build: the
# panel stayed open after each); since 0.74.0 an Esc with nothing to close lets go of what the Orbit Lab follows (the owner's rule), which would deselect Earth here)
NEW2 = ("10:click=tool.view.3d;16:click=view.pan;22:click=view.spin;36:click=show.sky@0.5;42:click=show.cons@0.35;48:click=show.dwarfs;"
        "54:click=show.far;60:click=show.physics@0.8;66:click=show.wobble;76:click=view.follow;86:click=card.slowmoons;"
        "96:click=view.reset;120:state")
OLD3 = "10:click=Slow time to watch it turn;30:state"
NEW3 = "10:click=card.slowspin;30:state"
OLD4 = "10:click=Journey: Earth to the galactic centre;30:state"
NEW4 = "4:click=top.chip;10:click=time.journey;30:state"
EXTRA = (("controls of stage 4", OLD2, NEW2, {"PL_SELECT": "Earth"}, ("zoom",)), ("slow time to watch it turn", OLD3, NEW3, {"PL_SELECT": "Mercury"}, ("zoom",)), ("journey", OLD4, NEW4, {}, ("zoom", "t")))

def parse(line):
    d = {}
    for tok in line.replace("|", " ").split():
        if "=" in tok:
            k, v = tok.split("=", 1)
            d[k] = v
    return d

# 0.96.0 (corrected on purpose, REPORT 0.96.0): every lab now opens in its Most realistic settings (the owner, 28 Nov 2026). The old panel's saved runs started from the
# choices a fresh start had up to 0.95.0 (orbit::ViewSettings{}), so the new UI's runs start from them too, through a settings file (a fresh copy for each run: the app
# writes its file back). realest= marks the one-time switch as done, so the file's choices are kept.
BARE = "realest=0.96.0\norbit.view3D=0\norbit.physics=Simple\norbit.gr=1\norbit.gr29=1\norbit.wobble=1\norbit.truelight=0\norbit.sky=soft\n"
def bare(work, name, env):
    path = os.path.join(work, name + "_settings.txt")
    with open(path, "w", encoding="utf-8") as f: f.write(BARE)
    return dict(env, PL_SETTINGS=path)

def main():
    binary, work = sys.argv[1], sys.argv[2]
    part = sys.argv[3] if len(sys.argv) > 3 else ""
    if part not in ("", "a", "b"):
        print("unknown part", part); return 2
    runA, runB = part in ("", "a"), part in ("", "b")
    os.makedirs(work, exist_ok=True)
    fails = checks = 0
    def check(ok, what):
        nonlocal fails, checks
        checks += 1
        if not ok:
            fails += 1
            print("FAIL", what)
    # 0.29: General relativity is on by default (it was off when the old panel's runs were saved), so every saved run's gr is the other way round
    def old_gr_029(k, v):
        return {"0": "1", "1": "0"}[v] if k == "gr" else v
    shots = {}
    runs = {}
    for name, newui, script in ((("old", "off", OLD), ("new", "on", NEW)) if runA else ()):
        shots[name] = os.path.abspath(os.path.join(work, "shots_" + name))
        os.makedirs(shots[name], exist_ok=True)
        for f in glob.glob(os.path.join(shots[name], "*")):
            os.remove(f)
        if newui == "off":      # the old side panel: its saved run (tests/reference/old_ui_runs.json, 0.16 stage 1b)
            runs[name] = old_run("shell_state", "state_old", {"PL_SCRIPT": script, "PL_SHOT_DIR": shots[name]}, frames=112, size="1000x2800")
        else:
            runs[name] = run_app(binary, work, "state_" + name, bare(work, "state_" + name, {"PL_SCRIPT": script, "PL_SHOT_DIR": shots[name]}), frames=150, size="1000x2800")   # (the Controls panel scrolls a control in before a click: a longer script)
        check(not runs[name].scripted_missing(), f"{name}: every scripted click found its control: {runs[name].scripted_missing()}")
        check(len(runs[name].states) == 1, f"{name}: one state line was printed")
        if newui == "on":
            check(len(glob.glob(os.path.join(shots[name], "*.png"))) == 1, f"{name}: Save picture made one PNG ({glob.glob(os.path.join(shots[name], '*'))})")
    if runs and all(runs[n].states for n in runs):
        o, n = parse(runs["old"].states[0]), parse(runs["new"].states[0])
        print("old:", runs["old"].states[0]); print("new:", runs["new"].states[0])
        n.pop("acen", None)   # (0.73.0, on purpose: the state line names the System switch, which the old panel's saved run never had; the Solar System here)
        n.pop("moonoff", None); n.pop("planetoff", None)   # (0.73.1, on purpose: the state line says where the selected moon and its planet were drawn; the old panel's saved run never had them)
        for k in ("cam", "selxy", "key"):   # (0.74.0, on purpose: the camera checks read the turn and tilt, where the selected thing was drawn and the view's picture key; the old panel's saved run never had them)
            n.pop(k, None)
        # (0.85.2, on purpose: "light" is the True sunlight setting of 0.85.0, s.trueLight. The old panel's saved run never had it. gr is not dropped: old gr=1 against new gr=0 is the 0.29
        # default change, and old_gr_029 below compares it)
        n.pop("light", None)
        check(set(o) == set(n), "the same fields")
        for k in sorted(o):
            if k == "zoom":
                continue
            if k == "tspeed":
                check(abs(float(o[k]) - float(n[k])) <= 0.04, f"tspeed within one pixel of slider travel (0.03): old {o[k]} new {n[k]}")
                continue
            check(old_gr_029(k, o[k]) == n[k], f"{k}: old {o[k]} new {n[k]}")
        # the state really changed from the start, so the comparison is not of two untouched labs
        start = old_run("shell_state", "state_start", {"PL_SCRIPT": "20:state"}, frames=24)
        s = parse(start.states[0])
        for k in ("moons", "comets", "belts", "real", "3D", "trueScale", "fullTrails"):
            check(s[k] != o[k], f"{k} was changed by the script (start {s[k]}, end {o[k]})")
        check(s["epochMs"] != o["epochMs"], "the date was changed by the script")
        check(o["sel"] != s["sel"], "a body was picked")
    # ---- the controls that moved in stage 4: old panel and new UI give the same state ----
    for what, old_script, new_script, env, skip in EXTRA:
        if (what == "slow time to watch it turn" and not runA) or (what != "slow time to watch it turn" and not runB):
            continue
        runs2 = {}
        for name, newui, script in (("old", "off", old_script), ("new", "on", new_script)):
            if newui == "off":
                runs2[name] = old_run("shell_state", f"state2_old_{what}", dict(env, PL_SCRIPT=script), frames=120, size="1000x2800")
            else:
                runs2[name] = run_app(binary, work, "state2_" + name, bare(work, "state2_" + name + "_" + what.replace(" ", "_"), dict(env, PL_SCRIPT=script)), frames=135, size="1000x2800")
            check(not runs2[name].scripted_missing(), f"{what}, {name}: every scripted click found its control: {runs2[name].scripted_missing()}")
            check(len(runs2[name].states) == 1, f"{what}, {name}: one state line was printed")
        if all(runs2[n].states for n in runs2):
            o2, n2 = parse(runs2["old"].states[0]), parse(runs2["new"].states[0])
            start = old_run("shell_state", f"state2_start_{what}", dict(env, PL_SCRIPT="20:state"), frames=30)
            s2 = parse(start.states[0])
            for k2 in sorted(o2):
                if k2 in skip:
                    continue
                check(old_gr_029(k2, o2[k2]) == n2[k2], f"{what}: {k2}: old {o2[k2]} new {n2[k2]}")
            changed = [k2 for k2 in o2 if k2 not in skip and o2[k2] != s2[k2]]
            check(len(changed) >= (1 if what != "controls of stage 4" else 8), f"{what}: the script really changed the state ({changed})")
    print(f"{checks} checks, {fails} failed")
    return 1 if fails else 0

if __name__ == "__main__":
    sys.exit(main())
