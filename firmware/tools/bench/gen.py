import sys, wave, numpy as np
sys.path.insert(0, sys.argv[1])
from synth import make_clip, CASES, SR
for i in [0, 3, 5, 7, 10, 15, 16, 8]:
    c = dict(CASES[i]); c.update(snr_db=40, wet=0.0, bass_db=0)   # dry: the room and speaker do the rest
    x, beats, _ = make_clip(c)
    x = x.astype(np.float64); x = x / np.abs(x).max() * 0.8
    w = wave.open(f"clip{i}.wav", "wb"); w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR)
    w.writeframes((x * 32767).astype('<i2').tobytes()); w.close()
    np.save(f"beats{i}.npy", beats)
    print(i, c["name"], c["bpm"], f"{len(x)/SR:.0f}s", len(beats))
