#!/usr/bin/env python3
"""Synthetic test music with exact beat times, as the mic would hear it in a venue.

No recordings and no datasets needed: every clip is generated from drum/bass/synth
models, then passed through the same kind of venue chain as tools/tuning/prep.py
(PA bass boost, room reverb, crowd noise, level, mic noise floor, optional clipping).

    from synth import make_clip, CASES
    x, beats, meta = make_clip(CASES[0])     # x: int32 @ 16 kHz (24-bit values)
"""
import numpy as np
from scipy import signal

SR = 16000


def _env(n, tau):
    return np.exp(-np.arange(n) / (tau * SR))


def kick(rng, f0=55.0, punch=1.0):
    n = int(0.28 * SR)
    t = np.arange(n) / SR
    f = f0 + 110 * np.exp(-t / 0.018)
    y = np.sin(2 * np.pi * np.cumsum(f) / SR) * _env(n, 0.09)
    click = rng.standard_normal(n) * _env(n, 0.002) * 0.4 * punch
    return y + click


def snare(rng):
    n = int(0.2 * SR)
    t = np.arange(n) / SR
    noise = rng.standard_normal(n)
    b, a = signal.butter(2, [900, 6500], "bandpass", fs=SR)
    return signal.lfilter(b, a, noise) * _env(n, 0.05) * 1.6 + np.sin(2 * np.pi * 190 * t) * _env(n, 0.03) * 0.6


def clap(rng):
    n = int(0.18 * SR)
    b, a = signal.butter(2, [1000, 4000], "bandpass", fs=SR)
    y = np.zeros(n)
    for d in (0, 0.009, 0.019, 0.03):  # the three flams, then the tail
        k = int(d * SR)
        y[k:] += signal.lfilter(b, a, rng.standard_normal(n - k)) * _env(n - k, 0.012 if d < 0.03 else 0.06)
    return y * 1.3


def hat(rng, open_=False):
    n = int((0.22 if open_ else 0.05) * SR)
    b, a = signal.butter(2, 5000, "highpass", fs=SR)
    return signal.lfilter(b, a, rng.standard_normal(n)) * _env(n, 0.07 if open_ else 0.012) * 0.5


def bass_note(f, dur, slide=0.0):
    n = int(dur * SR)
    t = np.arange(n) / SR
    fr = f * (1 + slide * np.exp(-t / 0.08))
    ph = 2 * np.pi * np.cumsum(fr) / SR
    y = np.sin(ph) + 0.35 * np.sin(2 * ph) + 0.15 * np.sin(3 * ph)
    a = np.minimum(1, t / 0.008) * np.minimum(1, (dur - t) / 0.02)
    return y * a * 0.7


def pad(rng, freqs, dur, vibrato=0.0):
    """Sustained saw-ish chord; with vibrato it is a hard case for naive onset detectors."""
    n = int(dur * SR)
    t = np.arange(n) / SR
    y = np.zeros(n)
    for f in freqs:
        for det in (-0.004, 0, 0.004):  # supersaw detune
            fr = f * (1 + det) * (1 + vibrato * 0.01 * np.sin(2 * np.pi * 5.5 * t + rng.uniform(0, 6)))
            ph = np.cumsum(fr) / SR
            y += 2 * (ph - np.floor(ph + 0.5))
    b, a = signal.butter(2, 3000, "lowpass", fs=SR)
    y = signal.lfilter(b, a, y)
    return y * np.minimum(1, t / 0.05) * np.minimum(1, (dur - t) / 0.05) * 0.12


def _add(buf, y, t, gain=1.0):
    i = int(round(t * SR))
    if i >= len(buf) or i < 0:
        return
    m = min(len(y), len(buf) - i)
    buf[i:i + m] += y[:m] * gain


# Patterns: positions in beats within a 4-beat bar.
PATTERNS = {
    # kick, snare/clap, closed hat, open hat, bass
    "house": dict(k=[0, 1, 2, 3], s=[1, 3], h=[0.25, 0.75, 1.25, 1.75, 2.25, 2.75, 3.25, 3.75], o=[0.5, 1.5, 2.5, 3.5],
                  b=[0.5, 1.5, 2.5, 3.5], clap=True),
    "techno": dict(k=[0, 1, 2, 3], s=[], h=[i / 4 for i in range(16)], o=[0.5, 1.5, 2.5, 3.5], b=[0.75, 1.75, 2.75, 3.75],
                   clap=False),
    "dnb": dict(k=[0, 2.5], s=[1, 3], h=[i / 2 for i in range(8)], o=[], b=[0, 0.75, 2.5], clap=False),
    "hiphop": dict(k=[0, 1.75, 2], s=[1, 3], h=[i / 2 for i in range(8)], o=[], b=[0, 1.75, 2, 3.5], clap=True),
    "pop": dict(k=[0, 2, 2.5], s=[1, 3], h=[i / 2 for i in range(8)], o=[], b=[0, 1, 2, 3], clap=False),
    "dubstep": dict(k=[0], s=[2], h=[i / 2 for i in range(8)], o=[], b=[0, 0.5, 1.5, 2, 3], clap=False),  # half-time
    # Asian club styles (2026-12-29, from published descriptions, not transcribed from tracks): four-on-the-floor,
    # clap on 2 and 4, open hat and bass on the off-beat.
    "vinahouse": dict(k=[0, 1, 2, 3], s=[1, 3], h=[0.25, 0.75, 1.25, 1.75, 2.25, 2.75, 3.25, 3.75], o=[0.5, 1.5, 2.5, 3.5],
                      b=[0.5, 0.75, 1.5, 1.75, 2.5, 2.75, 3.5, 3.75], clap=True),
    "manyao": dict(k=[0, 1, 2, 3], s=[1, 3], h=[], o=[0.5, 1.5, 2.5, 3.5], b=[0.5, 1.5, 2.5, 3.5], clap=True),
    "hardtechno": dict(k=[0, 1, 2, 3], s=[], h=[], o=[0.5, 1.5, 2.5, 3.5], b=[0.25, 0.5, 0.75, 1.25, 1.5, 1.75, 2.25, 2.5, 2.75, 3.25, 3.5, 3.75],
                       clap=False),
    "trap": dict(k=[0, 2.75], s=[2], h=[i / 4 for i in range(16)], o=[], b=[0, 2.75], clap=True),
}


def music(case, rng):
    """Dry mix plus beat times. case keys: pattern, bpm, dur, and optional
    bpm2 + change_at (DJ transition), breakdown=(start_beat, n_beats), vibrato."""
    dur = case.get("dur", 40.0)
    n = int(dur * SR)
    buf = np.zeros(n)
    pat = PATTERNS[case["pattern"]]
    # beat grid (supports one tempo change)
    beats, t, bpm = [], case.get("offset", 0.35), case["bpm"]
    while t < dur:
        beats.append(t)
        if "bpm2" in case and t >= case["change_at"]:
            bpm = case["bpm2"]
        t += 60.0 / bpm
    beats = np.array(beats)
    bd = case.get("breakdown")
    K, S, C, H, O = kick(rng), snare(rng), clap(rng), hat(rng), hat(rng, True)
    root = rng.choice([41.2, 43.65, 49.0, 55.0])
    chords = [[root * 4, root * 5, root * 6], [root * 4 * 0.89, root * 5 * 0.89, root * 6 * 0.89]]
    for bi in range(0, len(beats) - 4, 4):
        bar = beats[bi:bi + 5]
        per = (bar[4] - bar[0]) / 4

        def at(pos):
            return bar[0] + pos * per

        drums = not (bd and bd[0] <= bi < bd[0] + bd[1])
        if drums:
            for p in pat["k"]:
                _add(buf, K, at(p), 1.0)
            for p in pat["s"]:
                _add(buf, C if pat["clap"] else S, at(p), 0.7)
            for p in pat["h"]:
                _add(buf, H, at(p) + rng.normal(0, 0.002), 0.25 * rng.uniform(0.6, 1.0))
            for p in pat["o"]:
                _add(buf, O, at(p), 0.3)
            for p in pat["b"]:
                _add(buf, bass_note(root, per * 0.45, slide=0.5 if case["pattern"] in ("trap", "dubstep") else 0), at(p), 0.8)
        if case.get("pad", True):
            _add(buf, pad(rng, chords[(bi // 4) % 2], per * 4, vibrato=case.get("vibrato", 0.0)), bar[0], 1.0)
    return buf, beats[beats < dur - 0.2]


def kick_times(case, beats):
    """True kick times (s) of a clip from music(), with a flag for kicks that fall between beats.
    Returns a list of (time, off_grid). Bars inside a breakdown have no kick."""
    pat = PATTERNS[case["pattern"]]
    bd = case.get("breakdown")
    out = []
    for bi in range(0, len(beats) - 4, 4):
        if bd and bd[0] <= bi < bd[0] + bd[1]:
            continue
        bar = beats[bi:bi + 5]
        per = (bar[4] - bar[0]) / 4
        for p in pat["k"]:
            out.append((bar[0] + p * per, p != int(p)))
    return out


def venue(x, rng, bass_db=9.0, rt60=0.7, wet=0.3, snr_db=15.0, level_dbfs=-25.0, clip=False):
    """What the wearable's mic picks up. Mirrors tools/tuning/prep.py."""
    if bass_db:
        b, a = signal.butter(2, 110, "lowpass", fs=SR)
        x = x + (10 ** (bass_db / 20) - 1) * signal.lfilter(b, a, x)
    if wet > 0:
        m = int(rt60 * SR)
        ir = rng.standard_normal(m) * np.exp(-6.9 * np.arange(m) / m)
        ir /= np.sqrt((ir ** 2).sum())
        x = (1 - wet) * x + wet * signal.fftconvolve(x, ir)[:len(x)]
    rms = np.sqrt((x ** 2).mean()) + 1e-12
    b, a = signal.butter(2, [300, 3000], "bandpass", fs=SR)
    crowd = signal.lfilter(b, a, rng.standard_normal(len(x)))
    crowd *= 1 + 0.5 * np.sin(2 * np.pi * rng.uniform(0.1, 0.4) * np.arange(len(x)) / SR)
    crowd *= rms / (np.sqrt((crowd ** 2).mean()) + 1e-12) * 10 ** (-snr_db / 20)
    x = x + crowd
    x = x / (np.sqrt((x ** 2).mean()) + 1e-12) * 10 ** (level_dbfs / 20)
    if clip:  # mic past its acoustic overload point: hard limit at full scale
        x = np.clip(x, -1, 1)
    x = x + rng.standard_normal(len(x)) * 10 ** (-91 / 20)  # ICS-43434 noise floor
    return np.clip(np.round(x * 8388608), -8388608, 8388607).astype(np.int32)


def make_clip(case):
    rng = np.random.default_rng(case.get("seed", 1))
    dry, beats = music(case, rng)
    v = {k: case[k] for k in ("bass_db", "rt60", "wet", "snr_db", "level_dbfs", "clip") if k in case}
    return venue(dry, rng, **v), beats, case


def _c(name, pattern, bpm, **kw):
    d = dict(name=name, pattern=pattern, bpm=bpm)
    d.update(kw)
    return d


CASES = [
    _c("house 124", "house", 124),
    _c("house 128 loud club", "house", 128, bass_db=12, rt60=1.1, wet=0.45, snr_db=8, level_dbfs=-8),
    _c("house 126 mic clipping", "house", 126, bass_db=12, level_dbfs=3, clip=True),
    _c("techno 135", "techno", 135),
    _c("techno 140 boomy room", "techno", 140, bass_db=12, rt60=1.2, wet=0.5),
    _c("dnb 172", "dnb", 172),
    _c("dnb 174 noisy", "dnb", 174, snr_db=6),
    _c("hiphop 90", "hiphop", 90),
    _c("trap 140 (half-time feel)", "trap", 140),
    _c("dubstep 140 (half-time)", "dubstep", 140),
    _c("pop 100", "pop", 100),
    _c("pop 118 vibrato lead", "pop", 118, vibrato=3.0),
    _c("pop 110 quiet room", "pop", 110, level_dbfs=-50, snr_db=20, bass_db=0, wet=0.15),
    _c("house 124->128 DJ transition", "house", 124, bpm2=128, change_at=20.0),
    _c("house 126 with breakdown", "house", 126, breakdown=(32, 16)),
    _c("fast hyperpop 180", "pop", 180),
    _c("slow 72", "hiphop", 72),
]

# Kept apart from CASES so the thresholds in gates.py still compare like with like.
CLUB = [
    _c("vinahouse 130", "vinahouse", 130, bass_db=12, rt60=1.0, wet=0.4, snr_db=10, level_dbfs=-10),
    _c("vinahouse 140, break + drop", "vinahouse", 140, bass_db=12, rt60=1.0, wet=0.4, snr_db=10, level_dbfs=-10, breakdown=(32, 16)),
    _c("manyao 150", "manyao", 150, bass_db=12, rt60=1.0, wet=0.4, snr_db=10, level_dbfs=-10),
    _c("hard techno 155", "hardtechno", 155, bass_db=12, rt60=1.1, wet=0.45, snr_db=10, level_dbfs=-8),
]

if __name__ == "__main__":
    import sys, wave
    # synth.py N out.wav  -> write case N as a 24-bit WAV to listen to
    x, beats, c = make_clip(CASES[int(sys.argv[1])])
    w = wave.open(sys.argv[2], "wb"); w.setnchannels(1); w.setsampwidth(3); w.setframerate(SR)
    w.writeframes(b"".join(int(v).to_bytes(3, "little", signed=True) for v in x)); w.close()
    print(c["name"], len(beats), "beats")
