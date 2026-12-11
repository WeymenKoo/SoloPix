#!/usr/bin/env python3
"""Beat tracking with someone talking near the mic, from several start moments per clip.

The same score as robust_report.py (F allowing double/half tempo and off-beat, mean over N
starts), on four sets built from the synthetic tracks plus the real-mic recordings:

  clean     all 17 synthetic clips
  talk-10   9 music clips (react_report.MUSIC) + talking 10 dB under the music
  talk0     same, talking as loud as the music
  talk+6    same, talking 6 dB louder than the music
  real      the real-mic recordings in ../captures/realmic-2026-12-09-laptop-speaker

and prints, for each parameter set given, "mean / worst clip" per set and the plain F (no
double/half allowance) on clean and real.

    python3 talk_report.py beatlib.so [params.json ...] [-n 8]

With no params file it scores the defaults in beat_report.DEFAULT. A params file is a JSON dict
of beat::Params names (as tools/tuning/tune.py writes); missing names keep their defaults.
"""
import ctypes, json, os, sys
import numpy as np
from concurrent.futures import ProcessPoolExecutor
from synth import CASES, make_clip
import robust_report as R, react_report as rr
from beat_report import DEFAULT

NAMES = ['alpha', 'eta', 'tempoCenter', 'tempoWidth', 'tempoDrift', 'wLow', 'wMid', 'wHigh',
         'gateDb', 'pickK', 'leadFrames', 'confTau', 'confScale']
HERE = os.path.dirname(os.path.abspath(__file__))
lib = None


def init(path):
    global lib
    lib = ctypes.CDLL(path); lib.run_detector.restype = ctypes.c_int


def job(a):
    x, beats, cut, prm = a
    f, best, kind = R.score(lib, x, beats, cut, prm)
    return f, best


def build():
    rng = np.random.default_rng(7)   # same draws as tools/bench/wexp.py
    sets = {"clean": [], "talk-10": [], "talk0": [], "talk+6": [], "real": []}
    for c in CASES:
        x, b, _ = make_clip(c); sets["clean"].append((x, b))
    for ci in rr.MUSIC:
        x, b, _ = make_clip(CASES[ci])
        sets["talk-10"].append((rr.with_noise(x, 10, rng), b)); sets["talk0"].append((rr.with_noise(x, 0, rng), b))
    for ci in rr.MUSIC:
        x, b, _ = make_clip(CASES[ci]); sets["talk+6"].append((rr.with_noise(x, -6, rng), b))
    cap = os.path.join(HERE, "..", "captures", "realmic-2026-12-09-laptop-speaker")
    for name, x, b in R.load_captures(cap): sets["real"].append((x, b))
    return sets


def params(path):
    if path is None or path == "defaults": return "defaults", list(DEFAULT)
    d = json.load(open(path)); p = list(DEFAULT)
    for i, k in enumerate(NAMES):
        if k in d: p[i] = float(d[k])
    return os.path.basename(path), p


def main():
    args = sys.argv[1:]
    n = 8
    if "-n" in args:
        i = args.index("-n"); n = int(args[i + 1]); del args[i:i + 2]
    libpath, files = args[0], (args[1:] or [None])
    sets = build()
    with ProcessPoolExecutor(os.cpu_count(), initializer=init, initargs=(libpath,)) as ex:
        print(f"{'params':24s} " + " ".join(f"{k:>11s}" for k in sets) + "   plain F clean/real")
        print(f"{'':24s} " + " ".join(f"{'mean/worst':>11s}" for _ in sets) + f"   (best-F over {n} starts)")
        for path in files:
            name, prm = params(path)
            line, plain = f"{name:24s} ", []
            for k, clips in sets.items():
                jobs = [(x, b, int(j * 0.0373 * 16000), prm) for x, b in clips for j in range(n)]
                r = np.array(list(ex.map(job, jobs, chunksize=4))).reshape(len(clips), n, 2)
                line += f" {r[:, :, 1].mean():.3f}/{r[:, :, 1].mean(1).min():.2f}"
                if k in ("clean", "real"): plain.append(r[:, :, 0].mean())
            print(line + f"   {plain[0]:.3f}/{plain[1]:.3f}", flush=True)


if __name__ == "__main__":
    main()
