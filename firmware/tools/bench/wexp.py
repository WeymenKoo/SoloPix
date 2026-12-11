import ctypes, sys, numpy as np
from concurrent.futures import ProcessPoolExecutor
from synth import CASES, make_clip
import robust_report as R, react_report as rr
from beat_report import DEFAULT
lib = None
def init():
    global lib; lib = ctypes.CDLL('/tmp/beatlib.so'); lib.run_detector.restype = ctypes.c_int
def job(a):
    x, beats, cut, prm = a
    return R.score(lib, x, beats, cut, prm)[1]
def build():
    rng = np.random.default_rng(7); sets = {"clean": [], "talk-10": [], "talk0": [], "real": []}
    for c in CASES:
        x, b, _ = make_clip(c); sets["clean"].append((x, b))
    for ci in rr.MUSIC:
        x, b, _ = make_clip(CASES[ci])
        sets["talk-10"].append((rr.with_noise(x, 10, rng), b)); sets["talk0"].append((rr.with_noise(x, 0, rng), b))
    for name, x, b in R.load_captures("../captures/realmic-2026-12-09-laptop-speaker"): sets["real"].append((x, b))
    return sets
if __name__ == "__main__":
    sets = build()
    cands = [eval(a) for a in sys.argv[1:]]
    with ProcessPoolExecutor(8, initializer=init) as ex:
        print(f"{'wLow wMid wHigh':>20s} " + " ".join(f"{k:>9s}" for k in sets) + "   (mean best-F over 4 starts; min clip)")
        for w in cands:
            prm = list(DEFAULT); prm[5:8] = w
            line = f"{str(w):>20s} "
            for k, clips in sets.items():
                jobs = [(x, b, int(j * 0.0373 * 16000), prm) for x, b in clips for j in range(4)]
                r = np.array(list(ex.map(job, jobs))).reshape(len(clips), 4)
                line += f" {r.mean():.3f}/{r.mean(1).min():.2f}"
            print(line, flush=True)
