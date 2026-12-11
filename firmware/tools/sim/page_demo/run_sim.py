import ctypes, csv, numpy as np, sys
import os
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.normpath(os.path.join(HERE, "../../../.."))
sys.path.insert(0, os.path.join(HERE, ".."))
from safety_report import max_flashes_per_s
lib = ctypes.CDLL("./layout_show.so"); lib.run_layout.restype = ctypes.c_int
leds = sorted(csv.DictReader(open(os.path.join(ROOT, "hardware/RevA/Docs/led_map_RevA.csv"))), key=lambda r: int(r["chain_index"]))
lx = np.array([float(r["x_mm_from_left"]) for r in leds], np.float32); ly = np.array([float(r["y_mm_from_top"]) for r in leds], np.float32)
x = np.load("mic_16k.npy").astype(np.int32); N = len(leds); nf = len(x) // 128
P = lambda a: a.ctypes.data_as(ctypes.c_void_p); B = 0.20
out = {}
for mode, name in enumerate(["ripple", "orb", "penlight"]):
    fr = np.zeros(nf * N * 3, np.uint8)
    got = lib.run_layout(P(x), len(x), P(lx), P(ly), N, mode, ctypes.c_float(B), ctypes.c_float(350.0), ctypes.c_float(5.0), ctypes.c_float(0.35), P(fr))
    fr = fr.reshape(nf, N, 3)[:got]; out[name] = fr
    Y = (fr.astype(float) * [0.2126, 0.7152, 0.0722]).sum(2).mean(1) / (B * 255)
    ma = fr.astype(float).sum((1, 2)) * 5.0 / 255 + N * 0.35
    print(name, got, "frames, flashes/s max", max_flashes_per_s(Y), "LED mA avg %.0f max %.0f" % (ma.mean(), ma.max()))
np.savez("frames.npz", lx=lx, ly=ly, bright=B, **out)
