"""Self-synthesized EDM demo track (no samples). Drums/bass/pad come from firmware/tools/sim/synth.py; an arp,
a riser and a sidechain duck are added here. Writes track_44k.wav (soundtrack) and mic_16k.npy (what the
band's mic hears: same mix through synth.venue at 16 kHz), plus the exact kick times."""
import os, sys, wave, json
import numpy as np
from scipy import signal
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import synth

SR = 44100
synth.SR = SR
BPM = 128
CASE = dict(name="demo", pattern="house", bpm=BPM, dur=38.0, offset=0.30, breakdown=(40, 16), seed=7)
rng = np.random.default_rng(CASE["seed"])
dry, beats = synth.music(CASE, rng)
kicks = synth.kick_times(CASE, beats)
n = len(dry); t = np.arange(n) / SR
per = 60 / BPM
bd0, bd1 = beats[40], beats[56]

# sidechain pump on everything that is not drums: duck after each kick
duck = np.ones(n)
for k, _ in kicks:
    i = int(k * SR); m = min(int(per * SR), n - i)
    duck[i:i + m] = np.minimum(duck[i:i + m], 1 - 0.55 * np.exp(-np.arange(m) / (0.09 * SR)))

# arp: 16th-note plucks over a minor progression (Am F C G), saw + lowpass, brighter in the breakdown
def pluck(f, dur, bright):
    m = int(dur * SR); tt = np.arange(m) / SR
    ph = np.cumsum(np.full(m, f)) / SR
    y = sum(2 * ((ph * (1 + d)) - np.floor(ph * (1 + d) + .5)) for d in (-.003, .003))
    b, a = signal.butter(2, bright, "lowpass", fs=SR)
    return signal.lfilter(b, a, y) * np.exp(-tt / 0.11) * np.minimum(1, tt / 0.003)
prog = [[220.0, 261.6, 329.6], [174.6, 220.0, 261.6], [261.6, 329.6, 392.0], [196.0, 246.9, 293.7]]
arp = np.zeros(n)
for bi in range(8, len(beats) - 1):            # arp enters after 2 bars
    chord = prog[(bi // 4) % 4]
    for s in range(4):
        tt = beats[bi] + s * per / 4
        note = chord[[0, 1, 2, 1][s]] * (2 if s == 2 and bi % 2 else 1)
        inbd = bd0 <= tt < bd1
        bright = 1800 + (4500 * (tt - bd0) / (bd1 - bd0) if inbd else 2200)
        synth._add(arp, pluck(note, per / 4 * 1.8, bright), tt, 0.10 if not inbd else 0.14)
# breakdown pad swell on top of the synth.py pad, and a white-noise riser into the drop
pad2 = np.zeros(n)
for bi in range(40, 56, 4):
    synth._add(pad2, synth.pad(rng, [f * 2 for f in prog[(bi // 4) % 4]], per * 4), beats[bi], 1.6)
rise = np.zeros(n); i0, i1 = int(beats[48] * SR), int(bd1 * SR)
nz = rng.standard_normal(i1 - i0); env = np.linspace(0, 1, i1 - i0) ** 2
b, a = signal.butter(2, 2500, "highpass", fs=SR); rise[i0:i1] = signal.lfilter(b, a, nz) * env * 0.22
# crash on the drop
cr = np.zeros(n); m = int(1.8 * SR); b, a = signal.butter(2, 4000, "highpass", fs=SR)
synth._add(cr, signal.lfilter(b, a, rng.standard_normal(m)) * np.exp(-np.arange(m) / (0.5 * SR)) * 0.35, bd1)

mix = dry + (arp + pad2) * duck + rise + cr
# fade in/out, gentle saturation, normalise to -1 dBFS
mix *= np.minimum(1, t / 0.05) * np.minimum(1, (CASE["dur"] - t) / 1.5).clip(0, 1)
mix = np.tanh(1.6 * mix / np.abs(mix).max()) ; mix *= 10 ** (-1 / 20) / np.abs(mix).max()
st = np.stack([mix, mix], 1)
st[:, 1] = np.roll(mix, int(0.012 * SR)) * 0.5 + mix * 0.5           # a little width
pcm = (st * 32767).astype("<i2")
w = wave.open("track_44k.wav", "wb"); w.setnchannels(2); w.setsampwidth(2); w.setframerate(SR); w.writeframes(pcm.tobytes()); w.close()

# the mic's view: resample to 16 kHz, then the repo's venue chain (PA bass boost, reverb, crowd, level, mic noise)
x16 = signal.resample_poly(mix, 160, 441)
synth.SR = 16000
mic = synth.venue(x16, np.random.default_rng(11))
np.save("mic_16k.npy", mic)
json.dump(dict(kicks=[k for k, _ in kicks], beats=list(beats), breakdown=[bd0, bd1], dur=CASE["dur"]), open("track.json", "w"))
print("dur", CASE["dur"], "kicks", len(kicks), "breakdown", round(bd0, 2), round(bd1, 2))
