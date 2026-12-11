#!/usr/bin/env python3
"""How reactive does the light look? Numbers for something subjective.

Runs the real show code on synthetic music with exact beat times, alone and with other sound
around the mic (people talking, crowd), and measures the light the matrix puts out:

  hit %      share of true beats where the light visibly jumps (at least +40 % within 80 ms)
  punch      how much brighter the beat is than the gap between beats (median peak / trough)
  follow     correlation between the light's rises and the music's own loudness rises (0..1):
             "does it move when the music moves", independent of beat tracking
  late ms    median delay from the true beat to the light's peak rise (negative = early)
  dark %     share of time the matrix is nearly off (under 5 % of its own typical peak)
and on sound with no music:
  flicker    how much the light jumps around, relative to its average (lower = calmer)

    c++ -O2 -std=c++17 -shared -fPIC -I../../lib/beat -I../../src showlib.cpp ../../src/Show.cpp ../../lib/beat/BeatDetector.cpp -o /tmp/showlib.so
    python3 react_report.py /tmp/showlib.so [seeds=3]
"""
import ctypes, sys
import numpy as np
from scipy import signal
from synth import CASES, make_clip, SR
import show_report as sr

FPS = 125.0
MUSIC = [0, 1, 3, 5, 7, 8, 10, 15, 16]     # house, loud club, techno, dnb, hiphop, trap, pop, hyperpop, slow


def light(lib, x, variety=1, seed=1, W=5, H=5):
    lib.set_show_options(variety, seed)
    L = np.zeros(len(x) // 128, np.uint8)
    raw, lim, fr = sr.run(lib, x, W, H, 0, 1.0, 1e6, frames=True, energy=0.3, listening=L)
    return fr.reshape(len(fr), -1).astype(float).sum(1) / (W * H * 3 * 255.0), L


def loud_rises(x):
    """Rises of the audio's own loudness envelope, per frame (what a person hears as 'a hit')."""
    xf = x.astype(np.float64) / 8388608
    e = np.sqrt(signal.lfilter(np.ones(256) / 256, 1, xf ** 2))[127::128]
    d = np.diff(20 * np.log10(e + 1e-7), prepend=0)
    return np.maximum(d, 0)


def measure(L, x, beats, skip=6.0):
    n = len(L); t = np.arange(n) / FPS
    typ = np.percentile(L[int(skip * FPS):], 95) + 1e-9
    per = np.median(np.diff(beats))
    hits, ratios, lates = 0, [], []
    bs = beats[(beats > skip) & (beats < t[-1] - 1)]
    for b in bs:
        i = int(round(b * FPS))
        before = L[max(i - 8, 0):max(i - 2, 1)].mean()
        win = L[i - 4:i + 10]
        peak = win.max()
        if peak > before * 1.4 + 0.02 * typ: hits += 1
        j = int(round((b + per / 2) * FPS))
        trough = L[j - 3:j + 4].mean()
        ratios.append(peak / (trough + 0.02 * typ))
        d = np.diff(L[i - 6:i + 12]); lates.append((d.argmax() - 5) * 8.0)
    dL = np.maximum(np.diff(L, prepend=L[0]), 0)[int(skip * FPS):]; a = loud_rises(x)[:n][int(skip * FPS):]
    m = min(len(dL), len(a))
    follow = max(np.corrcoef(dL[:m - 6], np.roll(a[:m], k)[:m - 6])[0, 1] for k in range(0, 5))
    return dict(hit=100 * hits / max(len(bs), 1), punch=float(np.median(ratios)), follow=float(follow),
                late=float(np.median(lates)), dark=100 * float((L[int(skip * FPS):] < 0.05 * typ).mean()))


def talk(n, rng):
    b, a = signal.butter(2, [300, 3000], "bandpass", fs=SR)
    y = signal.lfilter(b, a, rng.standard_normal(n))
    syl = np.maximum(signal.lfilter(*signal.butter(1, 4, fs=SR), rng.standard_normal(n)), 0)   # syllable-rate bursts
    y = y * syl; return y / (np.sqrt((y ** 2).mean()) + 1e-12)


def with_noise(x, snr_db, rng):
    xf = x.astype(np.float64); rms = np.sqrt((xf ** 2).mean())
    y = xf + talk(len(x), rng) * rms * 10 ** (-snr_db / 20)
    return np.clip(np.round(y), -8388608, 8388607).astype(np.int32)


def report(lib, seeds=3, quiet=False):
    rng = np.random.default_rng(7)
    out = {}
    for label, snr in [("music alone", None), ("+ talking 10 dB under", 10), ("+ talking as loud as the music", 0), ("+ talking 6 dB over", -6)]:
        rows = []
        for ci in MUSIC:
            x, beats, c = make_clip(CASES[ci])
            if snr is not None: x = with_noise(x, snr, rng)
            for s in range(seeds):
                L, _ = light(lib, x, 1, 100 + s)
                rows.append(measure(L, x, beats))
        out[label] = {k: float(np.mean([r[k] for r in rows])) for k in rows[0]}
    # no music: how calm is it?
    n = 40 * SR
    for label, db in [("talking only, quiet room (-50 dBFS)", -50), ("talking only, loud bar (-30 dBFS)", -30)]:
        x = np.round(talk(n, rng) * 10 ** (db / 20) * 8388608 + rng.standard_normal(n) * 10 ** (-91 / 20) * 8388608).astype(np.int32)
        L, G = light(lib, x, 1, 100)
        L = L[750:]; out[label] = dict(flicker=float(np.abs(np.diff(L)).mean() / (L.mean() + 1e-9) * FPS), gate=100 * float(G[750:].mean()))
    if not quiet:
        print(f"{'condition':36s} {'hit %':>6s} {'punch':>6s} {'follow':>7s} {'late ms':>8s} {'dark %':>7s}")
        for k, v in out.items():
            if "hit" in v: print(f"{k:36s} {v['hit']:6.0f} {v['punch']:6.1f} {v['follow']:7.2f} {v['late']:8.0f} {v['dark']:7.0f}")
        for k, v in out.items():
            if "flicker" in v: print(f"{k:36s} flicker {v['flicker']:.2f}   reacting {v['gate']:.0f} % of the time")
    return out


if __name__ == "__main__":
    lib = ctypes.CDLL(sys.argv[1])
    lib.set_show_options.argtypes = [ctypes.c_int, ctypes.c_uint32]
    report(lib, int(sys.argv[2]) if len(sys.argv) > 2 else 3)
