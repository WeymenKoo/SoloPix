#!/usr/bin/env python3
"""Convert a capture WAV (any rate, 24-bit mono) to raw int32 @ 16 kHz for host_test."""
import sys, wave
import numpy as np
from scipy import signal

w = wave.open(sys.argv[1])
sr = w.getframerate()
b = np.frombuffer(w.readframes(w.getnframes()), np.uint8).reshape(-1, 3)
x = b[:, 0].astype(np.int32) | (b[:, 1].astype(np.int32) << 8) | (b[:, 2].astype(np.int32) << 16)
x = np.where(x & 0x800000, x - 0x1000000, x).astype(np.float64)
if sr != 16000:
    x = signal.resample_poly(x, 16000, sr)
np.clip(np.round(x), -8388608, 8388607).astype("<i4").tofile(sys.argv[2])
