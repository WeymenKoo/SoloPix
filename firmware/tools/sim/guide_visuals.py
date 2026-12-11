#!/usr/bin/env python3
"""Animated pictures for the user guide at the top of README.md, drawn by the firmware's own show code.

    python3 guide_visuals.py /tmp/showlib.so ../../../docs/guide

Writes (8x8 matrix, synthetic audio from synth.py, motion synthetic as in showlib.cpp):
  idle.gif      quiet room: the slow breathing glow instead of flicker
  variety.gif   ripple, four moments of one track: the look changes every phrase
  drop.gif      music, the DJ pulls it down 25 dB, music back: white blink, then the drop
  flick.gif     quiet room, a deliberate shake every 1.5 s: one white blink each time
  kickless.gif  a verse with no kick (chords + a voice): the beat keeps pulsing, the voice adds accents
"""
import os, sys, ctypes
import numpy as np
from PIL import Image
from synth import CASES, make_clip
import show_report as sr

FS, FPS = 16000, 125
W = H = 8
BRIGHT = 0.20


def frames(lib, x, mode, flick=0.0, energy=0.5):
    nf = len(x) // 128
    buf = np.zeros(nf * W * H * 3, np.uint8)
    p = lambda a: a.ctypes.data_as(ctypes.c_void_p)
    lib.run_show(p(x), len(x), W, H, mode, ctypes.c_float(BRIGHT), ctypes.c_float(350.0), ctypes.c_float(sr.HW["ma_per_ch"]),
                 ctypes.c_float(sr.HW["idle_ma"]), ctypes.c_float(energy), ctypes.c_float(flick), sr.DITHER_BITS, p(buf), None, None, None)
    return buf.reshape(nf, H, W, 3)


def tile(f, cell=20):
    g = np.clip((f.astype(float) / (BRIGHT * 255)) ** (1 / 2.2), 0, 1)  # undo the LED gamma for a screen
    yy, xx = np.mgrid[0:cell, 0:cell]
    dot = np.clip(1.25 - np.hypot(yy - cell / 2 + .5, xx - cell / 2 + .5) / (cell * 0.36), 0, 1)[..., None]
    im = np.zeros((H * cell, W * cell, 3), np.uint8) + 12
    for r in range(H):
        for c in range(W):
            im[r * cell:(r + 1) * cell, c * cell:(c + 1) * cell] = np.maximum(12, 255 * g[r, c] * dot)
    return Image.fromarray(im)


def save(path, fr):
    imgs = [tile(f) for f in fr[::5]]  # 25 fps, real time
    imgs[0].save(path, save_all=True, append_images=imgs[1:], duration=40, loop=0, optimize=True)
    print("wrote", path, len(imgs), "frames", os.path.getsize(path) // 1024, "KB")


def clip(name, secs=None):
    c = dict(next(c for c in CASES if c["name"] == name))
    if secs: c["dur"] = secs
    return make_clip(c)[0]


def main():
    lib = ctypes.CDLL(sys.argv[1]); out = sys.argv[2]; os.makedirs(out, exist_ok=True)
    rng = np.random.default_rng(1)
    room = (rng.standard_normal(FS * 8) * 10 ** (-78 / 20) * 8388608).astype(np.int32)
    save(f"{out}/idle.gif", frames(lib, room, 0)[FPS * 3:FPS * 7])

    x = clip("house 124", 125)
    fr = frames(lib, x, 0)
    save(f"{out}/variety.gif", np.concatenate([fr[FPS * t:FPS * t + int(FPS * 2.5)] for t in (15, 45, 75, 105)]))

    x = clip("house 124", 30).astype(np.float64)
    a, b = 14 * FS, 19 * FS
    x[a:b] *= 10 ** (-25 / 20)  # the DJ pulls the music down 25 dB for 5 s
    save(f"{out}/drop.gif", frames(lib, x.astype(np.int32), 0)[FPS * 12:FPS * 23])

    save(f"{out}/flick.gif", frames(lib, room, 0, flick=1.5)[FPS * 3:FPS * 7])

    import kickless_test
    x, _, (lo, _) = kickless_test.make("house", 124, "vocals", 10, None)
    save(f"{out}/kickless.gif", frames(lib, x, 0)[int(FPS * (lo + 4)):int(FPS * (lo + 10))])


if __name__ == "__main__":
    main()
