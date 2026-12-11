#!/usr/bin/env python3
"""Hardware-safety checks on every frame the show draws (not on averages).

Runs every look at every brightness step on music, silence, a clipping mic and hostile noise,
on the 5x5 breadboard and the 8x8 V4 matrix, through the firmware's own limiter and dither, and checks:

  current   the LED current estimated from the 8-bit frames actually sent never exceeds the
            board's budget (Board.h kLedBudgetMa) by more than the dither's rounding (1 %). Also run
            at 100 % brightness, which is not a product step, so the limiter is made to work
  pixel     no colour channel goes above its brightness step's ceiling (+1 for dither)
  flashes   the most whole-matrix flashes in any 1 s window, WCAG 2.3.1 style: a flash is a rise
            and a fall in average luminance of at least 10 % of that brightness step's full white.
            Reported, not a hard limit yet (see gates.py)

    python3 safety_report.py showlib.so
"""
import ctypes, sys
import numpy as np
from synth import CASES, make_clip
import show_report as sr

FPS = 125
BUDGET = {25: 300.0, 64: 350.0}   # Board.h kLedBudgetMa: breadboard 5x5, PCB V4 8x8
CLIPS = ["house 128 loud club", "house 126 mic clipping", "dnb 172", "techno 135", "trap 140 (half-time feel)", "fast hyperpop 180"]


def hostile():
    rng = np.random.default_rng(11)
    n = 16000 * 30
    q = lambda v: np.clip(np.round(v * 8388608), -8388608, 8388607).astype(np.int32)
    t = np.arange(n) / 16000
    return [("silence", q(rng.standard_normal(n) * 10 ** (-91 / 20))),
            ("full-scale square 60 Hz", q(np.sign(np.sin(2 * np.pi * 60 * t)))),
            ("full-scale noise bursts", q(rng.standard_normal(n) * (np.sin(2 * np.pi * 3 * t) > 0)))]


def transitions(Y, thr=0.10):
    """Frame indices where Y reverses by at least thr from its last extreme."""
    hi = lo = Y[0]; d = 0; out = []
    for i, v in enumerate(Y):
        hi = max(hi, v); lo = min(lo, v)
        if d >= 0 and hi - v >= thr:
            out.append(i); d = -1; lo = v
        elif d <= 0 and v - lo >= thr:
            out.append(i); d = 1; hi = v
    return np.array(out, int)


def max_flashes_per_s(Y):
    tr = transitions(Y)
    if len(tr) < 2:
        return 0.0
    # most transitions inside any 1 s window, starting at each transition; 2 transitions = 1 flash
    j = np.searchsorted(tr, tr + FPS)
    return float((j - np.arange(len(tr))).max()) / 2.0


def report(lib, quiet=False):
    """Returns {'current_over': worst ratio of current to budget, 'pixel_over': worst PWM above the ceiling,
    'flashes': {look: max flashes in 1 s}, 'cases': n}."""
    lib.run_show.restype = ctypes.c_int
    lib.set_show_options.argtypes = [ctypes.c_int, ctypes.c_uint32]
    lib.set_show_options(1, 7)
    audio = [(c["name"], make_clip(c)[0]) for c in CASES if c["name"] in CLIPS] + hostile()
    worst_i, worst_px, flashes, n = 0.0, -99, {}, 0
    for (W, H) in ((5, 5), (8, 8)):
        budget = BUDGET[W * H]
        for mi, look in enumerate(sr.MODES):
            for b in sr.BRIGHT + [1.0]:  # 1.0 is not a product step: it forces the limiter to work
                for name, x in audio:
                    _, _, fr = sr.run(lib, x, W, H, mi, b, budget, frames=True, energy=0.6)
                    f = fr.reshape(len(fr), -1, 3).astype(float)
                    ma = f.sum((1, 2)) * sr.HW["ma_per_ch"] / 255.0 + W * H * sr.HW["idle_ma"]
                    worst_i = max(worst_i, ma.max() / budget)
                    ceiling = int(np.ceil(b * 255)) + 1
                    worst_px = max(worst_px, int(fr.max()) - ceiling)
                    if W * H == 64 and b == sr.BRIGHT[1]:
                        Y = (f * [0.2126, 0.7152, 0.0722]).sum(2).mean(1) / (b * 255)
                        flashes[look] = max(flashes.get(look, 0.0), max_flashes_per_s(Y[FPS * 3:]))
                    n += 1
    out = dict(current_over=worst_i, pixel_over=worst_px, flashes=flashes, cases=n)
    if not quiet:
        print(f"{n} runs (2 layouts x {len(sr.MODES)} looks x {len(sr.BRIGHT) + 1} brightness x {len(audio)} clips)")
        print(f"LED current, worst frame: {100 * worst_i:.1f} % of budget (limit 101 %)")
        print(f"pixel ceiling, worst frame: {worst_px:+d} PWM over its brightness step (limit +0)")
        for look, v in flashes.items():
            print(f"flashes, 8x8 at 8 %, {look:9s}: up to {v:.1f} per second (WCAG 2.3.1 general limit: 3)")
    return out


if __name__ == "__main__":
    report(ctypes.CDLL(sys.argv[1]))
