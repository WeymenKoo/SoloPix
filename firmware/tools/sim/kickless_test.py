#!/usr/bin/env python3
"""Does the light keep the beat when the kick goes away? (vocal sections, breakdowns, build-ups)

Each clip: 32 beats of full groove, 32 beats of a kickless SECTION, 24 beats of full groove (the
drop). The beat grid never stops, as in real music: a listener still feels it in the section.

Sections:
  pads       sustained chords only, one change per bar
  vocals     chords + a voice (real LibriSpeech speech if SPEECH_DIR is given, else synthetic
             syllables) 6 dB over the chords: a "mostly lyrics" verse
  hats       chords + hi-hats and claps, no kick, no bass
  buildup    snare roll speeding up (quarters, 8ths, 16ths, 32nds over 8 beats each) + a noise riser

Per section it prints, for the detector (beatlib) and the light (showlib):
  det on%    true beats with a detector beat within 70 ms (the flywheel holds the right phase)
  det off%   true off-beats (half a beat late) with a detector beat within 70 ms (wrong phase)
  conf       mean detector confidence at its beats in the section
  pulse%     true beats where the light visibly jumps (react_report rule)
  punch      light on the beat vs. half-way between beats (median ratio)
  follow     correlation of the light's rises with the music's own loudness rises in the section
             (react_report rule): does the light move with whatever is leading
and the same for the first 8 beats after the drop.

    python3 kickless_test.py beatlib.so showlib.so [SPEECH_DIR]
    FLY=dropDb,hold python3 kickless_test.py ...     # try other flywheel settings (dropDb 0 = off)
"""
import builtins, ctypes, os, sys
import numpy as np
from scipy import signal
import synth as S
from synth import SR
import react_report as rr
from beat_report import DEFAULT

FPS = 125.0
GROOVE1, SECTION, GROOVE2 = 32, 32, 24
GROOVES = [("house 124", "house", 124), ("pop 100", "pop", 100), ("techno 135", "techno", 135), ("hiphop 90", "hiphop", 90)]
SECTIONS = ["pads", "vocals", "hats", "buildup"]


def voice(n, rng, speech_dir):
    if speech_dir:
        sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tuning"))
        import prep
        y = prep.real_talk(n, rng, speech_dir)
    else:
        y = rr.talk(n, rng)
    return y / (np.sqrt((y ** 2).mean()) + 1e-12)


def make(pattern, bpm, section, seed, speech_dir):
    rng = np.random.default_rng(seed)
    per = 60.0 / bpm; t0 = 0.35
    nb = GROOVE1 + SECTION + GROOVE2
    beats = t0 + per * np.arange(nb)
    dur = beats[-1] + per
    buf = np.zeros(int(dur * SR)); sec = np.zeros_like(buf)
    pat = S.PATTERNS[pattern]
    K, Sn, C, H, O = S.kick(rng), S.snare(rng), S.clap(rng), S.hat(rng), S.hat(rng, True)
    root = rng.choice([41.2, 43.65, 49.0, 55.0])
    chords = [[root * 4, root * 5, root * 6], [root * 4 * 0.89, root * 5 * 0.89, root * 6 * 0.89]]
    s0, s1 = GROOVE1, GROOVE1 + SECTION
    for bi in range(0, nb, 4):
        at = lambda p: beats[bi] + p * per
        in_sec = s0 <= bi < s1
        if not in_sec:
            for p in pat["k"]: S._add(buf, K, at(p), 1.0)
            for p in pat["b"]: S._add(buf, S.bass_note(root, per * 0.45), at(p), 0.8)
        if not in_sec or section == "hats":
            for p in pat["s"]: S._add(buf, C if pat["clap"] else Sn, at(p), 0.7)
            for p in pat["h"]: S._add(buf, H, at(p) + rng.normal(0, 0.002), 0.25 * rng.uniform(0.6, 1.0))
            for p in pat["o"]: S._add(buf, O, at(p), 0.3)
        if not (in_sec and section == "buildup"):
            S._add(buf, S.pad(rng, chords[(bi // 4) % 2], per * 4), beats[bi], 1.0)
    a, b = int(beats[s0] * SR), int(beats[s1] * SR)
    if section == "vocals":
        pad_rms = np.sqrt((buf[a:b] ** 2).mean())
        sec[a:b] = voice(b - a, rng, speech_dir) * pad_rms * 10 ** (6 / 20)
    if section == "buildup":
        for k in range(SECTION):   # 8 beats each of 1, 2, 4, 8 hits per beat, getting louder
            sub = 2 ** (k // 8)
            for j in range(sub):
                S._add(sec, Sn, beats[s0 + k] + j * per / sub, 0.35 + 0.5 * k / SECTION)
        n = b - a; tt = np.arange(n) / n
        noise = rng.standard_normal(n)
        out = np.zeros(n)
        for i0 in range(0, n, 2048):   # riser: band-pass noise sweeping up
            fc = 400 + 5000 * tt[i0] ** 2
            bb, aa = signal.butter(2, [fc * 0.7, min(fc * 1.4, 7900)], "bandpass", fs=SR)
            out[i0:i0 + 2048] = signal.lfilter(bb, aa, noise[i0:i0 + 2048])
        sec[a:b] += out * tt * np.sqrt((buf ** 2).mean()) * 1.5
    x = S.venue(buf + sec, rng)
    return x, beats, (beats[s0], beats[s1])


def detector(lib, x):
    prm = (ctypes.c_float * 13)(*DEFAULT)
    bt = (ctypes.c_float * 2000)(); bc = (ctypes.c_float * 2000)(); bpm = ctypes.c_float()
    n = lib.run_detector(x.ctypes.data_as(ctypes.c_void_p), len(x), prm, bt, bc, 2000, ctypes.byref(bpm))
    return np.array(bt[:n]), np.array(bc[:n])


def det_stats(bt, bc, beats, lo, hi):
    tb = beats[(beats >= lo) & (beats < hi)]
    per = np.median(np.diff(beats))
    on = np.mean([np.abs(bt - b).min() < 0.07 for b in tb]) * 100
    off = np.mean([np.abs(bt - (b + per / 2)).min() < 0.07 for b in tb]) * 100
    m = (bt >= lo) & (bt < hi)
    return on, off, (bc[m].mean() if m.any() else 0.0)


def follow(L, x, lo, hi):
    a, b = int(lo * FPS), int(hi * FPS)
    dL = np.maximum(np.diff(L, prepend=L[0]), 0)[a:b]; r = rr.loud_rises(x)[a:b]
    m = min(len(dL), len(r))
    return max(np.corrcoef(dL[:m - 6], np.roll(r[:m], k)[:m - 6])[0, 1] for k in range(0, 5))


def light_stats(L, beats, lo, hi, typ):
    per = np.median(np.diff(beats)); hits, ratios = 0, []
    tb = beats[(beats >= lo) & (beats < hi)]
    for b in tb:
        i = int(round(b * FPS))
        before = L[max(i - 8, 0):max(i - 2, 1)].mean(); peak = L[i - 4:i + 10].max()
        if peak > before * 1.4 + 0.02 * typ: hits += 1
        j = int(round((b + per / 2) * FPS))
        ratios.append(peak / (L[j - 3:j + 4].mean() + 0.02 * typ))
    return 100 * hits / max(len(tb), 1), float(np.median(ratios))


def main():
    beat = ctypes.CDLL(sys.argv[1]); beat.run_detector.restype = ctypes.c_int
    show = ctypes.CDLL(sys.argv[2])
    speech = sys.argv[3] if len(sys.argv) > 3 else None
    evaluate(beat, show, speech)


def evaluate(beat, show, speech=None, quiet=False):
    """Runs every section x groove. Returns {section: mean of (on, off, conf, pulse, punch, follow, on2, pulse2)}."""
    print = (lambda *a, **k: None) if quiet else builtins.print
    if os.environ.get("FLY"):
        d, a = (float(v) for v in os.environ["FLY"].split(","))
        for lib in (beat, show): lib.set_flywheel(ctypes.c_float(d), ctypes.c_float(a))
        print("flywheel", d, a)
    print(f"{'section':8s} {'groove':11s} | {'det on%':>7s} {'off%':>5s} {'conf':>5s} {'pulse%':>6s} {'punch':>5s} {'follow':>6s} | after the drop: {'on%':>4s} {'pulse%':>6s}")
    tot = {s: [] for s in SECTIONS}
    for sec in SECTIONS:
        for gi, (name, pattern, bpm) in enumerate(GROOVES):
            x, beats, (lo, hi) = make(pattern, bpm, sec, 10 + gi, speech)
            bt, bc = detector(beat, x)
            L, _ = rr.light(show, x)
            typ = np.percentile(L[int(6 * FPS):], 95) + 1e-9
            on, off, conf = det_stats(bt, bc, beats, lo, hi)
            pul, pun = light_stats(L, beats, lo, hi, typ)
            fol = follow(L, x, lo + 2, hi)
            per = 60.0 / bpm
            on2, _, _ = det_stats(bt, bc, beats, hi, hi + 8 * per)
            pul2, _ = light_stats(L, beats, hi, hi + 8 * per, typ)
            tot[sec].append((on, off, conf, pul, pun, fol, on2, pul2))
            print(f"{sec:8s} {name:11s} | {on:7.0f} {off:5.0f} {conf:5.2f} {pul:6.0f} {pun:5.2f} {fol:6.2f} | {'':15s} {on2:4.0f} {pul2:6.0f}", flush=True)
    print("\nmean per section")
    for sec in SECTIONS:
        m = np.mean(tot[sec], 0)
        print(f"{sec:8s} {'':11s} | {m[0]:7.0f} {m[1]:5.0f} {m[2]:5.2f} {m[3]:6.0f} {m[4]:5.2f} {m[5]:6.2f} | {'':15s} {m[6]:4.0f} {m[7]:6.0f}")
    return {sec: np.mean(tot[sec], 0) for sec in SECTIONS}


if __name__ == "__main__":
    main()
