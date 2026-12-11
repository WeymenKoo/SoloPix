#!/usr/bin/env python3
"""Does every kick look like a hit? Kick-by-kick light contrast on the real show code.

react_report.py measures the light at the BEAT. This measures it at each KICK, because a kick that
falls between beats (hip-hop on beat 1.75, pop and DnB on 2.5, trap on 2.75) is exactly what people
feel and what the beat grid does not predict. Found 2026-12-10: those kicks got about half the
light of kicks on the grid, and 1.6-4x the light just before them instead of 10-80x.

Runs the show as the V4 band would: 8x8 matrix, 8 % brightness, 350 mA limiter, dither. For each
true kick (synth.kick_times) after the first 8 s:
  peak      highest matrix-average PWM from 24 ms before to 88 ms after the kick (8-bit units)
  contrast  (peak + 0.05) / (average from 80 to 32 ms before the kick + 0.05)
Above about 3x a flash reads as a hit; under about 1.5x it reads as a flicker.

    python3 punch_report.py showlib.so
"""
import ctypes, sys
import numpy as np
from synth import CASES, make_clip, kick_times
import show_report as sr

FPS = 125.0
CLIPS = ["house 124", "techno 135", "dnb 172", "hiphop 90", "trap 140 (half-time feel)", "pop 100"]


def matrix_light(lib, x, W=8, H=8, bright=0.08, budget=350.0, seed=3):
    lib.set_show_options(1, seed)
    _, _, fr = sr.run(lib, x, W, H, 0, bright, budget, frames=True, energy=0.3)
    return fr.reshape(len(fr), -1).astype(float).mean(1)


def per_kick(L, times, skip=8.0):
    rows = []
    for t in times:
        i = int(round(t * FPS))
        if t < skip or i + 11 > len(L):
            continue
        base = L[i - 10:i - 4].mean()
        peak = L[i - 3:i + 11].max()
        rows.append((peak, (peak + 0.05) / (base + 0.05)))
    return np.array(rows).reshape(-1, 2)


def report(lib, quiet=False):
    """Returns medians of kick contrast: 'on' (kicks on the beat grid), 'off' (kicks between beats),
    'worst_off' (the worst clip's off-grid median), 'weak_off' (% of off-grid kicks under 3x), 'clips'."""
    lib.run_show.restype = ctypes.c_int
    lib.set_show_options.argtypes = [ctypes.c_int, ctypes.c_uint32]
    on_all, off_all, clips = [], [], {}
    if not quiet:
        print(f"{'clip':28s} {'on-grid kicks':>22s} {'off-grid kicks':>22s}")
        print(f"{'':28s} {'n  peak  contrast':>22s} {'n  peak  contrast':>22s}")
    for c in CASES:
        if c["name"] not in CLIPS:
            continue
        x, beats, _ = make_clip(c)
        L = matrix_light(lib, x)
        K = kick_times(c, beats)
        on = per_kick(L, [t for t, o in K if not o])
        off = per_kick(L, [t for t, o in K if o])
        on_all += list(on[:, 1]); off_all += list(off[:, 1])
        clips[c["name"]] = (float(np.median(on[:, 1])) if len(on) else None, float(np.median(off[:, 1])) if len(off) else None)
        if not quiet:
            f = lambda a: f"{len(a):3d} {np.median(a[:, 0]):5.1f} {np.median(a[:, 1]):8.1f}x" if len(a) else f"{'-':>18s}"
            print(f"{c['name']:28s} {f(on):>22s} {f(off):>22s}")
    offs = [v[1] for v in clips.values() if v[1] is not None]
    out = dict(on=float(np.median(on_all)), off=float(np.median(off_all)), worst_off=float(min(offs)),
               weak_off=100.0 * float(np.mean(np.array(off_all) < 3.0)), clips=clips)
    if not quiet:
        print(f"{'ALL (median)':28s} {out['on']:21.1f}x {out['off']:21.1f}x")
        print(f"worst clip, off-grid kicks: {out['worst_off']:.1f}x   off-grid kicks under 3x: {out['weak_off']:.0f} %")
    return out


if __name__ == "__main__":
    report(ctypes.CDLL(sys.argv[1]))
