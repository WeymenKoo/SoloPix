#!/usr/bin/env python3
"""Predict LED current and battery life from the real firmware code, and render previews.

    c++ -O2 -std=c++17 -shared -fPIC -I../../lib/beat -I../../src showlib.cpp ../../src/Show.cpp \
        ../../lib/beat/BeatDetector.cpp -o /tmp/showlib.so
    python3 show_report.py /tmp/showlib.so                 # current / battery table
    python3 show_report.py /tmp/showlib.so gif out_dir     # animated previews of each look

Numbers to edit for your hardware are in HW below (they mirror src/Board.h).
"""
import ctypes, sys
import numpy as np
from synth import CASES, make_clip

HW = dict(ma_per_ch=5.0, idle_ma=0.35,       # SK6805-EC15 / WS2812B-2020 class
          budget_ma={25: 300.0, 64: 350.0},  # Board.h kLedBudgetMa
          led_v=5.0, boost_eff=0.88,         # LED rail from the boost converter
          mcu_ma=32.0,                       # ESP32-C3 160 MHz + mic + IMU from the LDO, radio off
          cell_mah=400, cell_v=3.7, usable=0.85)
BRIGHT = [0.03, 0.08, 0.20]   # Board.h kBrightness
DITHER_BITS = 2                # Board.h kDitherBits
MODES = ["ripple", "orb", "penlight", "club"]
CLIPS = ["house 128 loud club", "dnb 172", "pop 100", "techno 135"]


def run(lib, x, W, H, mode, bright, budget, frames=False, energy=0.5, listening=None):
    nf = len(x) // 128
    raw = np.zeros(nf, np.float32); lim = np.zeros(nf, np.float32)
    buf = np.zeros(nf * W * H * 3, np.uint8) if frames else None
    p = lambda a: a.ctypes.data_as(ctypes.c_void_p) if a is not None else None
    lib.run_show(p(x), len(x), W, H, mode, ctypes.c_float(bright), ctypes.c_float(budget), ctypes.c_float(HW["ma_per_ch"]),
                 ctypes.c_float(HW["idle_ma"]), ctypes.c_float(energy), ctypes.c_float(7.0), DITHER_BITS, p(buf), p(raw), p(lim), p(listening))
    return raw, lim, (buf.reshape(nf, H, W, 3) if frames else None)


def battery_ma(led_ma):
    return led_ma * HW["led_v"] / (HW["cell_v"] * HW["boost_eff"]) + HW["mcu_ma"]


def table(lib, quiet=False):
    """Prints the current / battery table. Returns {(W*H, look, brightness): battery hours}."""
    hours = {}
    pr = (lambda *a, **k: None) if quiet else print
    clips = [make_clip(c)[0] for c in CASES if c["name"] in CLIPS]
    silence = (np.random.default_rng(0).standard_normal(16000 * 20) * 10 ** (-91 / 20) * 8388608).astype(np.int32)
    for (W, H) in ((5, 5), (8, 8)):
        budget = HW["budget_ma"][W * H]
        full = W * H * (3 * HW["ma_per_ch"] + HW["idle_ma"])
        pr(f"\n{W}x{H} matrix: all-white at 100% would be {full:.0f} mA; firmware budget {budget:.0f} mA")
        pr(f"{'look':9s} {'bright':>6s} {'avg mA':>7s} {'p99 mA':>7s} {'peak':>6s} {'limited':>8s} {'batt mA':>8s} {'hours':>6s}")
        for mi, name in enumerate(MODES):
            for b in BRIGHT:
                raw = np.concatenate([run(lib, x, W, H, mi, b, budget)[0][625:] for x in clips])
                lim = np.minimum(raw, budget)
                bm = battery_ma(lim.mean())
                hrs = HW["cell_mah"] * HW["usable"] / bm
                hours[(W * H, name, b)] = hrs
                pr(f"{name:9s} {b * 100:5.0f}% {lim.mean():7.0f} {np.percentile(raw, 99):7.0f} {raw.max():6.0f} "
                      f"{100 * (raw > budget).mean():7.1f}% {bm:8.0f} {hrs:6.1f}")
        idle = run(lib, silence, W, H, 0, BRIGHT[1], budget)[0][625:].mean()
        pr(f"quiet room (idle glow, {BRIGHT[1] * 100:.0f}%): {idle:.0f} mA LEDs -> {battery_ma(idle):.0f} mA from the cell")
        pr(f"all LEDs black: {W * H * HW['idle_ma']:.0f} mA LEDs -> {battery_ma(W * H * HW['idle_ma']):.0f} mA from the cell")
    return hours


def gifs(lib, out):
    from PIL import Image
    x = make_clip(next(c for c in CASES if c["name"] == "house 124"))[0][: 16000 * 14]
    for (W, H) in ((5, 5), (8, 8)):
        for mi, name in enumerate(MODES):
            b = BRIGHT[-1]
            _, _, fr = run(lib, x, W, H, mi, b, HW["budget_ma"][W * H], frames=True)
            fr = fr[750::5]  # skip the lock-in, 25 fps
            cell, imgs = 28, []
            for f in fr:
                g = np.clip((f.astype(float) / (b * 255)) ** (1 / 2.2), 0, 1)  # undo LED gamma for the screen
                im = np.zeros((H * cell, W * cell, 3), np.uint8) + 12
                yy, xx = np.mgrid[0:cell, 0:cell]
                dot = np.clip(1.25 - np.hypot(yy - cell / 2 + .5, xx - cell / 2 + .5) / (cell * 0.36), 0, 1)[..., None]
                for r in range(H):
                    for c in range(W):
                        im[r * cell:(r + 1) * cell, c * cell:(c + 1) * cell] = np.maximum(12, 255 * g[r, c] * dot)
                imgs.append(Image.fromarray(im))
            path = f"{out}/preview_{W}x{H}_{name}.gif"
            imgs[0].save(path, save_all=True, append_images=imgs[1:], duration=40, loop=0)
            print("wrote", path)


def gate(lib, quiet=False):
    """How often the show's 'is there anything to react to' gate is open: should be ~100 % on music, ~0 % on steady noise."""
    from scipy import signal
    rng = np.random.default_rng(5)
    n = 16000 * 120
    q = lambda v: np.clip(np.round(v * 8388608), -8388608, 8388607).astype(np.int32)
    w = rng.standard_normal(n)
    b, a = signal.butter(1, 300, "lowpass", fs=16000)
    room = signal.lfilter(b, a, rng.standard_normal(n)); room /= room.std()
    b, a = signal.butter(2, [300, 3000], "bandpass", fs=16000)
    bab = signal.lfilter(b, a, rng.standard_normal(n)) * (1 + 0.8 * np.sin(2 * np.pi * 0.7 * np.arange(n) / 16000)); bab /= bab.std()
    clips = [("silent room (mic hiss, -91 dBFS)", q(w * 10 ** (-91 / 20))),
             ("quiet room rumble, -65 dBFS", q(room * 10 ** (-65 / 20) + w * 10 ** (-91 / 20))),
             ("fan, -55 dBFS", q((0.5 * room + 0.5 * w) * 10 ** (-55 / 20))),
             ("people talking, no music, -50 dBFS", q(bab * 10 ** (-50 / 20) + w * 10 ** (-91 / 20)))]
    clips += [(c["name"], make_clip(c)[0]) for c in CASES]
    out = {}
    for name, x in clips:
        L = np.zeros(len(x) // 128, np.uint8)
        run(lib, x, 5, 5, 0, BRIGHT[1], 300, listening=L)
        out[name] = 100 * float(L[375:].mean())
        if not quiet:
            print(f"{name:36s} reacting {out[name]:5.1f} % of the time")
    return out  # {clip name: % of the time the gate is open}


if __name__ == "__main__":
    lib = ctypes.CDLL(sys.argv[1])
    lib.run_show.restype = ctypes.c_int
    if len(sys.argv) > 2 and sys.argv[2] == "gate":
        gate(lib)
    elif len(sys.argv) > 3 and sys.argv[2] == "gif":
        gifs(lib, sys.argv[3])
    else:
        table(lib)
