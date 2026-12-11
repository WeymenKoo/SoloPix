#!/usr/bin/env python3
"""Like beat_report.py, but starts every clip at several different moments.

A real device starts listening at a random instant, and the detector's result can depend on
it (where the 128 ms tempo updates fall relative to the music). One run per clip hides that:
a clip can score 0.97 from one start and 0.64 from another. This reports the mean and the
worst over N starts, which is the number to trust and to tune against.

    c++ -O2 -std=c++17 -shared -fPIC -I../../lib/beat ../beatlib.cpp ../../lib/beat/BeatDetector.cpp -o /tmp/beatlib.so
    python3 robust_report.py /tmp/beatlib.so [N=8] [-v]
    python3 robust_report.py /tmp/beatlib.so 8 -v ../captures/<folder>    # real-mic recordings instead

A captures folder holds NAME.wav (24-bit mono 16 kHz, from the device's 'r' command) with
NAME.beats.txt (true beat times in seconds) next to each.
"""
import glob, os, wave
import ctypes, sys
import numpy as np
from synth import CASES, make_clip
from beat_report import run, fmeasure, variants


def score(lib, x, beats, cut, prm=None):
    xs = np.ascontiguousarray(x[cut:]); ref = beats - cut / 16000.0
    est, conf, _ = run(lib, xs) if prm is None else run(lib, xs, prm)
    ref = ref[ref >= 5.0]; e = est[est >= 5.0]
    f = fmeasure(e, ref)
    best, kind = max((fmeasure(e, v), k) for k, v in variants(ref).items())
    return f, best, kind


def evaluate(lib, clips, n=8, prm=None):
    """clips: list of (name, x, beats). Returns rows of (name, [(F, best, kind) per start])."""
    out = []
    for name, x, beats in clips:
        out.append((name, [score(lib, x, beats, int(j * 0.0373 * 16000), prm) for j in range(n)]))
    return out


def load_captures(folder):
    clips = []
    for p in sorted(glob.glob(os.path.join(folder, "*.wav"))):
        w = wave.open(p); b = np.frombuffer(w.readframes(w.getnframes()), np.uint8).reshape(-1, 3).astype(np.int32)
        x = b[:, 0] | (b[:, 1] << 8) | (b[:, 2] << 16)
        x = np.where(x & 0x800000, x - 0x1000000, x).astype(np.int32)
        clips.append((os.path.basename(p)[:-4], x, np.loadtxt(p[:-4] + ".beats.txt")))
    return clips


def main():
    lib = ctypes.CDLL(sys.argv[1]); lib.run_detector.restype = ctypes.c_int
    n = int(sys.argv[2]) if len(sys.argv) > 2 and sys.argv[2].isdigit() else 8
    folder = next((a for a in sys.argv[3:] if os.path.isdir(a)), None)
    clips = load_captures(folder) if folder else [(c["name"], *make_clip(c)[:2]) for c in CASES]
    rows = evaluate(lib, clips, n)
    print(f"{'case':34s} {'F mean':>6s} {'best mean':>9s} {'best min':>8s}  locks")
    tot = []
    for name, r in rows:
        b = [q[1] for q in r]; tot.append((np.mean([q[0] for q in r]), np.mean(b), min(b)))
        kinds = " ".join(f"{q[2][:3]}{q[1]:.2f}" for q in r) if "-v" in sys.argv else ",".join(sorted({q[2] for q in r}))
        print(f"{name:34s} {tot[-1][0]:6.2f} {tot[-1][1]:9.2f} {tot[-1][2]:8.2f}  {kinds}")
    a = np.array(tot)
    print(f"{'MEAN':34s} {a[:,0].mean():6.2f} {a[:,1].mean():9.2f} {a[:,2].mean():8.2f}   clips with a bad start (best < 0.9): {(a[:,2] < 0.9).sum()}/{len(a)}")


if __name__ == "__main__":
    main()
