#!/usr/bin/env python3
"""Hardware-safety checks on every frame the show draws (not on averages).

Runs every look at every brightness step on music, silence, a clipping mic and hostile noise,
on the RevA board, the 5x5 breadboard and the 8x8 V4 matrix, through the firmware's own limiter and dither, and checks:

  current   the LED current estimated from the 8-bit frames actually sent never exceeds the
            board's budget (Board.h kLedBudgetMa) by more than the dither's rounding (1 %). Also run
            at 100 % brightness, which is not a product step, so the limiter is made to work
  pixel     no colour channel goes above its brightness step's ceiling (+1 for dither)
  flashes   the most whole-matrix flashes in any 1 s window, WCAG 2.3.1 style: a flash is a rise
            and a fall in average luminance of at least 10 % of that brightness step's full white.
            Hard limit 3 per second, every look, every product brightness step, every layout.
  strobe    a 10 Hz full-white square wave and 200 runs of random light pushed into the flash limiter

    python3 safety_report.py showlib.so
"""
import ctypes, sys
import numpy as np
from synth import CASES, make_clip
import show_report as sr

FPS = 125
BUDGET = {16: 100.0, 25: 300.0, 64: 350.0}   # Board.h kLedBudgetMa: RevA, breadboard 5x5, PCB V4 8x8
REVA_HW = dict(ma_per_ch=12.0, idle_ma=0.6)  # Board.h, RevA block (WS2812B-2020-V6 datasheet)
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


def strobe_flashes(lib, W=4, H=4):
    """Worst-case input: whole frame alternating full white / black at 10 Hz for 10 s, every product step."""
    lib.flash_limit_run.restype = ctypes.c_int
    worst = 0.0
    for b in sr.BRIGHT:
        N, nf = W * H, FPS * 10
        full = int(b * 65535)
        on = ((np.arange(nf) // 6) % 2 == 0)          # 6 frames on, 6 off = 10.4 Hz
        src = np.zeros((nf, N, 3), np.uint16)
        src[on] = full
        out = np.zeros((nf, N, 3), np.uint8)
        lib.flash_limit_run(src.ctypes.data_as(ctypes.c_void_p), nf, N, ctypes.c_float(b), out.ctypes.data_as(ctypes.c_void_p))
        Y = (out.astype(float) * [0.2126, 0.7152, 0.0722]).sum(2).mean(1) / (b * 255)
        worst = max(worst, max_flashes_per_s(Y))
    return worst


def random_flashes(lib, seeds=200, W=4, H=4):
    """Random light into the limiter: per seed a random mix of flicker rates, depths and colours, 4 s each."""
    lib.flash_limit_run.restype = ctypes.c_int
    worst = 0.0
    nf, N = FPS * 4, W * H
    for seed in range(seeds):
        rng = np.random.default_rng(seed)
        b = sr.BRIGHT[seed % len(sr.BRIGHT)]
        hold = rng.integers(1, 30, nf // 2 + 1).repeat(2)[:nf]          # random segment lengths
        level = rng.random(len(hold))
        lv = np.repeat(level, hold)[:nf]
        lv = np.pad(lv, (0, max(0, nf - len(lv))), mode="edge")
        src = (lv[:, None, None] * rng.random((1, N, 3)) * b * 65535).astype(np.uint16)
        out = np.zeros((nf, N, 3), np.uint8)
        lib.flash_limit_run(src.ctypes.data_as(ctypes.c_void_p), nf, N, ctypes.c_float(b), out.ctypes.data_as(ctypes.c_void_p))
        Y = (out.astype(float) * [0.2126, 0.7152, 0.0722]).sum(2).mean(1) / (b * 255)
        worst = max(worst, max_flashes_per_s(Y))
    return worst


def report(lib, quiet=False):
    """Returns {'current_over': worst ratio of current to budget, 'pixel_over': worst PWM above the ceiling,
    'flashes': {look: max flashes in 1 s}, 'cases': n}."""
    lib.run_show.restype = ctypes.c_int
    lib.set_show_options.argtypes = [ctypes.c_int, ctypes.c_uint32]
    lib.set_show_options(1, 7)
    audio = [(c["name"], make_clip(c)[0]) for c in CASES if c["name"] in CLIPS] + hostile()
    worst_i, worst_px, flashes, n = 0.0, -99, {}, 0
    base_hw = dict(sr.HW)
    for (W, H) in ((16, 1), (5, 5), (8, 8)):
        budget = BUDGET[W * H]
        sr.HW.update(REVA_HW if W == 16 else base_hw)
        for mi, look in enumerate(sr.MODES):
            for b in sr.BRIGHT + [1.0]:  # 1.0 is not a product step: it forces the limiter to work
                for name, x in audio:
                    _, _, fr = sr.run(lib, x, W, H, mi, b, budget, frames=True, energy=0.6)
                    f = fr.reshape(len(fr), -1, 3).astype(float)
                    ma = f.sum((1, 2)) * sr.HW["ma_per_ch"] / 255.0 + W * H * sr.HW["idle_ma"]
                    worst_i = max(worst_i, ma.max() / budget)
                    ceiling = int(np.ceil(b * 255)) + 1
                    worst_px = max(worst_px, int(fr.max()) - ceiling)
                    if b in sr.BRIGHT:
                        Y = (f * [0.2126, 0.7152, 0.0722]).sum(2).mean(1) / (b * 255)
                        flashes[look] = max(flashes.get(look, 0.0), max_flashes_per_s(Y))
                    n += 1
    sr.HW.update(base_hw)
    strobe = max(strobe_flashes(lib), random_flashes(lib))
    out = dict(current_over=worst_i, pixel_over=worst_px, flashes=flashes, strobe=strobe, cases=n)
    if not quiet:
        print(f"{n} runs (3 layouts x {len(sr.MODES)} looks x {len(sr.BRIGHT) + 1} brightness x {len(audio)} clips)")
        print(f"LED current, worst frame: {100 * worst_i:.1f} % of budget (limit 101 %)")
        print(f"pixel ceiling, worst frame: {worst_px:+d} PWM over its brightness step (limit +0)")
        for look, v in flashes.items():
            print(f"flashes, any layout and step, {look:9s}: up to {v:.1f} per second (limit 3)")
        print(f"flashes, 10 Hz strobe and 200 random-light runs into the limiter: up to {strobe:.1f} per second (limit 3)")
    return out


if __name__ == "__main__":
    report(ctypes.CDLL(sys.argv[1]))
