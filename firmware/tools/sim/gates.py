#!/usr/bin/env python3
"""Every simulator check as pass / fail, in one run. `make test` runs this; CI runs `make check`.

    python3 gates.py BUILD_DIR            (BUILD_DIR holds beatlib, showlib, moments, shake_test)

Each gate has a fixed threshold. Most start a little under what the firmware measured on 2026-12-10,
so today's code passes and a real regression fails. Three kinds:
  gate        must pass; a failure fails the run
  known-fail  a problem we know about and are fixing; it is shown, but does not fail the run.
              When it starts passing the run says XPASS: move it to "gate" in the same PR
  info        a number to watch, no threshold yet

Changing a threshold needs a one-line reason in the PR. Never loosen a "safety" gate to get green.
"""
import ctypes, os, subprocess, sys, time
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

BUILD = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "build"))
EXT = "dll" if os.name == "nt" else "so"
EXE = ".exe" if os.name == "nt" else ""
CAPTURES = os.path.join(HERE, "..", "captures", "realmic-2026-12-09-laptop-speaker")

results = []   # (group, name, value, op, limit, kind, ok)


def check(group, name, value, op, limit, kind="gate", fmt="{:.2f}"):
    ok = (value >= limit) if op == ">=" else (value <= limit) if op == "<=" else (value == limit)
    results.append((group, name, fmt.format(value), op, fmt.format(limit), kind, bool(ok)))


def info(group, name, value, fmt="{:.2f}"):
    results.append((group, name, fmt.format(value), "", "", "info", True))


def program(name):
    """Runs a test program from BUILD; returns its exit code (0 = pass)."""
    p = subprocess.run([os.path.join(BUILD, name + EXE)], cwd=HERE, capture_output=True, text=True)
    return p.returncode


PARAMS = ["alpha", "eta", "tempoCenter", "tempoWidth", "tempoDrift", "wLow", "wMid", "wHigh", "gateDb", "pickK",
          "leadFrames", "confTau", "confScale"]


def header_params():
    """beat::Params defaults as written in BeatDetector.h, the one source of truth for the device."""
    import re
    txt = open(os.path.join(HERE, "..", "..", "lib", "beat", "BeatDetector.h")).read()
    body = txt[txt.index("struct Params"):txt.index("};", txt.index("struct Params"))]
    vals = dict(re.findall(r"\b(\w+)\s*=\s*(-?[\d.]+)f?", body))
    return [float(vals[k]) for k in PARAMS]


def main():
    t0 = time.time()

    # ---- one source of truth: the detector settings exist in three files ----
    # beatlib takes its settings from Python (beat_report.DEFAULT, tools/tuning/evalset.DEFAULT), the
    # device from BeatDetector.h. If they drift, every detector number below is about other code.
    import beat_report
    hp = header_params()
    same = np.allclose(hp, beat_report.DEFAULT)
    import ast, re
    ev = open(os.path.join(HERE, "..", "tuning", "evalset.py")).read()
    m = re.search(r"^DEFAULT = dict\((.*?)\)\s*$", ev, re.S | re.M)
    evd = {k: ast.literal_eval(v) for k, v in re.findall(r"(\w+)\s*=\s*([-\d.]+)", m.group(1))} if m else {}
    same = same and all(k in evd for k in PARAMS) and np.allclose(hp, [evd[k] for k in PARAMS])
    check("setup", "detector settings: BeatDetector.h == beat_report.py == evalset.py", float(same), ">=", 1, fmt="{:.0f}")
    beat = ctypes.CDLL(os.path.join(BUILD, f"beatlib.{EXT}")); beat.run_detector.restype = ctypes.c_int
    show = ctypes.CDLL(os.path.join(BUILD, f"showlib.{EXT}")); show.run_show.restype = ctypes.c_int
    show.set_show_options.argtypes = [ctypes.c_int, ctypes.c_uint32]

    # ---- the RevA LED table in the firmware is the one the board was laid out with ----
    import csv, re
    root = os.path.join(HERE, "..", "..", "..")
    with open(os.path.join(root, "hardware", "RevA", "Docs", "led_map_RevA.csv")) as fh:
        want = [(float(r["x_mm_from_left"]), float(r["y_mm_from_top"])) for r in sorted(csv.DictReader(fh), key=lambda r: int(r["chain_index"]))]
    txt = open(os.path.join(HERE, "..", "..", "src", "LayoutRevA.h")).read()
    got = [(float(a), float(b)) for a, b in re.findall(r"\{([\d.]+)f, ([\d.]+)f\}", txt)]
    check("layout", "RevA LED positions differing from led_map_RevA.csv", sum(a != b for a, b in zip(want, got)) + abs(len(want) - len(got)), "==", 0, fmt="{:.0f}")

    # ---- safety: every frame, every look, every brightness ----
    import safety_report
    s = safety_report.report(show, quiet=True)
    check("safety", "LED current, worst frame / budget", s["current_over"], "<=", 1.01)
    check("safety", "pixel above its brightness ceiling, PWM", s["pixel_over"], "<=", 0, fmt="{:+.0f}")
    # Whole-matrix flashes per second, WCAG 2.3.1 style (10 % of the step's full white).
    # Product safety line: never more than 3 per second, enforced by power::FlashLimiter.
    for look, v in s["flashes"].items():
        check("safety", f"flashes per second, {look}", v, "<=", 3.0, fmt="{:.1f}")
    check("safety", "flashes per second, strobe and random light into the limiter", s["strobe"], "<=", 3.0, fmt="{:.1f}")

    # ---- beat detector ----
    import robust_report as rr
    from synth import CASES, make_clip
    rows = rr.evaluate(beat, [(c["name"], *make_clip(c)[:2]) for c in CASES], 8)
    F = np.array([[np.mean([q[0] for q in r]), np.mean([q[1] for q in r]), min(q[1] for q in r)] for _, r in rows])
    check("detector", "synthetic, F mean over 8 starts", F[:, 0].mean(), ">=", 0.91)
    check("detector", "synthetic, best-variant F mean", F[:, 1].mean(), ">=", 0.95)
    check("detector", "synthetic, clips with a bad start", float((F[:, 2] < 0.9).sum()), "<=", 5, fmt="{:.0f}")
    if os.path.isdir(CAPTURES):
        rows = rr.evaluate(beat, rr.load_captures(CAPTURES), 8)
        R = {n: (np.mean([q[0] for q in r]), np.mean([q[1] for q in r])) for n, r in rows}
        check("detector", "real mic, best-variant F mean", np.mean([v[1] for v in R.values()]), ">=", 0.93)
        check("detector", "real mic, house and hip-hop F mean", np.mean([v[0] for n, v in R.items() if "house" in n or "hiphop" in n]), ">=", 0.95)
        # Off-beat lock on techno (README section 13, weakness 1): fix it, then raise this to a gate
        check("detector", "real mic, techno F mean (off-beat lock)", np.mean([v[0] for n, v in R.items() if "techno" in n]), ">=", 0.90, kind="known-fail")

    import kickless_test as kt
    K = kt.evaluate(beat, show, None, quiet=True)
    for sec, lim in (("pads", 70), ("vocals", 60), ("hats", 95), ("buildup", 90)):
        check("detector", f"kickless section '{sec}', beats on the beat %", K[sec][0], ">=", lim, fmt="{:.0f}")

    # ---- light show ----
    import react_report
    R = react_report.report(show, seeds=2, quiet=True)
    # Show gates measure what is sent, so they include the 3 flashes/s limiter. Before the cap these
    # were 98 %, 7.0, 74 % and 9.9; the cap costs some beats because onset accents use up the
    # budget. These are the capped baselines; tuning the show to spend its budget on beats is open.
    check("show", "music alone: beats with a visible jump %", R["music alone"]["hit"], ">=", 87, fmt="{:.0f}")
    check("show", "music alone: beat / gap brightness", R["music alone"]["punch"], ">=", 4.8, fmt="{:.1f}")
    check("show", "talking as loud as the music: visible jump %", R["+ talking as loud as the music"]["hit"], ">=", 56, fmt="{:.0f}")
    import punch_report
    P = punch_report.report(show, quiet=True)
    check("show", "kicks on the grid: median contrast", P["on"], ">=", 7.5, fmt="{:.1f}")
    # Kicks between beats look weak (found 2026-12-10). The kick-first show change must make this pass.
    check("show", "kicks between beats: worst clip median contrast", P["worst_off"], ">=", 3.0, kind="known-fail", fmt="{:.1f}")
    info("show", "kicks between beats: share under 3x %", P["weak_off"], fmt="{:.0f}")

    import show_report
    G = show_report.gate(show, quiet=True)
    noise = [v for n, v in G.items() if n.startswith(("silent", "quiet room", "fan"))]
    music = [v for n, v in G.items() if not n.startswith(("silent", "quiet room", "fan", "people"))]
    check("show", "noise gate open on hiss / rumble / fan, worst %", max(noise), "<=", 2.0, fmt="{:.1f}")
    check("show", "noise gate open on music, worst clip %", min(music), ">=", 98.0, fmt="{:.1f}")
    H = show_report.table(show, quiet=True)
    check("show", "battery, 8x8 ripple at 8 %, hours", H[(64, "ripple", 0.08)], ">=", 4.0, fmt="{:.1f}")

    # ---- programs with their own pass / fail ----
    check("programs", "quiet_room_test: no phantom drops", float(subprocess.run(
        [sys.executable, "quiet_room_test.py", os.path.join(BUILD, "moments" + EXE)], cwd=HERE, capture_output=True).returncode), "<=", 0, fmt="{:.0f}")
    check("programs", "shake_test exit code", float(program("shake_test")), "<=", 0, fmt="{:.0f}")

    # ---- report ----
    print(f"{'':2s} {'group':9s} {'check':58s} {'value':>8s}   {'limit':>8s}")
    bad = xpass = 0
    for group, name, value, op, limit, kind, ok in results:
        if kind == "info":
            mark = "  "
        elif kind == "known-fail":
            mark = "XP" if ok else "xf"; xpass += ok
        else:
            mark = "ok" if ok else "XX"; bad += not ok
        print(f"{mark:2s} {group:9s} {name:58s} {value:>8s} {op:2s} {limit:>8s}{'   (known failing)' if kind == 'known-fail' and not ok else ''}")
    print(f"\n{len(results)} checks in {time.time() - t0:.0f} s: "
          f"{'ALL GATES PASSED' if not bad else f'{bad} GATE(S) FAILED'}"
          f"{f', {xpass} known-fail now passing (XPASS): promote it to a gate' if xpass else ''}")
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
