#!/usr/bin/env python3
"""Run the firmware beat detector (exact same C++ as on the device) on the synthetic set.

    c++ -O2 -std=c++17 -shared -fPIC -I../../lib/beat ../beatlib.cpp ../../lib/beat/BeatDetector.cpp -o /tmp/beatlib.so
    python3 beat_report.py /tmp/beatlib.so
"""
import ctypes, sys
import numpy as np
from synth import CASES, make_clip

DEFAULT = [0.808, 4.55, 123.6, 1.054, 0.016, 0.343, 1.0, 0.772, 60.0, 1.5, 2, 6.79, 2.0]


def run(lib, x, prm=DEFAULT):
    bt = np.zeros(4096, np.float32); bc = np.zeros(4096, np.float32); bpm = ctypes.c_float()
    n = lib.run_detector(x.ctypes.data_as(ctypes.c_void_p), len(x), (ctypes.c_float * 13)(*prm),
                         bt.ctypes.data_as(ctypes.c_void_p), bc.ctypes.data_as(ctypes.c_void_p), 4096, ctypes.byref(bpm))
    return bt[:n].astype(float), bc[:n].astype(float), bpm.value


def fmeasure(est, ref, tol=0.07):
    if len(est) == 0 or len(ref) == 0:
        return 0.0
    used, hit = np.zeros(len(ref), bool), 0
    for e in est:
        d = np.abs(ref - e); d[used] = 9
        j = d.argmin()
        if d[j] <= tol:
            used[j] = True; hit += 1
    p, r = hit / len(est), hit / len(ref)
    return 2 * p * r / (p + r) if p + r else 0.0


def variants(ref):
    half = np.diff(ref) / 2
    off = ref[:-1] + half
    return {"on": ref, "off-beat": off, "double": np.sort(np.concatenate([ref, off])), "half": ref[::2], "half+1": ref[1::2]}


def main():
    lib = ctypes.CDLL(sys.argv[1])
    lib.run_detector.restype = ctypes.c_int
    rows = []
    print(f"{'case':34s} {'F':>5s} {'best':>5s} {'as':>9s} {'confF':>6s} {'cover':>6s} {'lock s':>6s} {'ms':>5s}")
    for c in CASES:
        x, beats, _ = make_clip(c)
        est, conf, bpm = run(lib, x)
        skip = 5.0  # let it lock
        ref = beats[beats >= skip]; e = est[est >= skip]; cf = conf[est >= skip]
        f = fmeasure(e, ref)
        best, kind = max((fmeasure(e, v), k) for k, v in variants(ref).items())
        ce = e[cf >= 0.6]
        cfF = fmeasure(ce, ref) if len(ce) else 0.0
        cover = (sum(np.abs(ce - r).min() <= 0.07 for r in ref) / len(ref)) if len(ce) else 0.0
        lock = next((t for t, q in zip(est, conf) if q >= 0.6), float("nan"))
        errs = [e[np.abs(e - r).argmin()] - r for r in ref if len(e) and np.abs(e - r).min() <= 0.07]
        med = 1000 * np.median(errs) if errs else float("nan")
        rows.append((f, best, cfF, cover))
        print(f"{c['name']:34s} {f:5.2f} {best:5.2f} {kind:>9s} {cfF:6.2f} {cover:6.2f} {lock:6.1f} {med:5.0f}")
    a = np.array(rows).mean(0)
    print(f"{'MEAN':34s} {a[0]:5.2f} {a[1]:5.2f} {'':>9s} {a[2]:6.2f} {a[3]:6.2f}")


if __name__ == "__main__":
    main()
