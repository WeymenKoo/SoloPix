#!/usr/bin/env python3
"""Phantom "music came back" moments in a quiet room: regression test for Show's hush / return / drop.

Found 2026-12-09 on the breadboard: in a room with only a laptop fan (about -55 dBFS at the mic),
the noise gate opens for a moment now and then, and each opening during a hush counted as the
music returning (white blink) followed by a drop (flash + colour scramble), about every 15 s.

This stitches synthetic music together with a real fan recording from the device mic
(../captures/quietroom-2026-12-09-laptop-fan) and runs the show through moments_test, which
prints the events. Each scenario has an allowed number of returns and drops.

    c++ -O2 -std=c++17 -I../../lib/beat -I../../src moments_test.cpp ../../src/Show.cpp ../../lib/beat/BeatDetector.cpp -o /tmp/moments
    python3 quiet_room_test.py /tmp/moments
"""
import glob, os, subprocess, sys, tempfile
import numpy as np
from synth import CASES, make_clip


SR = 16000
HERE = os.path.dirname(os.path.abspath(__file__))


def db(x):
    return 20 * np.log10(np.sqrt(np.mean(x.astype(np.float64) ** 2)) / 8388608 + 1e-12)


def at(x, level_db):
    """Scale to an rms level in dBFS."""
    return x.astype(np.float64) * 10 ** ((level_db - db(x)) / 20)


def fan(secs, rng, noise):
    """`secs` of the real fan recording, looped from random points with 50 ms crossfades."""
    out, n, fade = [], int(secs * SR), int(0.05 * SR)
    w = np.linspace(0, 1, fade)
    while sum(len(o) for o in out) < n:
        i = rng.integers(0, len(noise) - 5 * SR); seg = noise[i:i + rng.integers(5 * SR, len(noise) - i)].astype(np.float64)
        if out:
            out[-1][-fade:] = out[-1][-fade:] * (1 - w) + seg[:fade] * w; seg = seg[fade:]
        out.append(seg.copy())
    return np.concatenate(out)[:n]


def music(case, secs, level_db, noise_bed=None):
    x, _, _ = make_clip(CASES[case])
    x = np.tile(x, int(np.ceil(secs * SR / len(x))))[:int(secs * SR)]
    x = at(x, level_db)
    return x + noise_bed if noise_bed is not None else x


def run(moments, x):
    x = np.clip(np.round(x), -8388608, 8388607).astype(np.int32)
    with tempfile.NamedTemporaryFile(suffix='.i32', delete=False) as f:
        f.write(x.tobytes()); path = f.name
    try:
        out = subprocess.run([moments, path], capture_output=True, text=True).stdout
    finally:
        os.unlink(path)
    events = [l for l in out.splitlines() if 'RETURN' in l or 'DROP' in l]
    tot = out.strip().splitlines()[-1].split()
    return int(tot[1]), int(tot[3]), events


def main():
    moments = sys.argv[1]
    fan_dir = os.path.join(HERE, '..', 'captures', 'quietroom-2026-12-09-laptop-fan')
    import wave
    noise = []
    for p in sorted(glob.glob(os.path.join(fan_dir, '*.wav'))):
        w = wave.open(p); b = np.frombuffer(w.readframes(w.getnframes()), np.uint8).reshape(-1, 3).astype(np.int32)
        v = b[:, 0] | (b[:, 1] << 8) | (b[:, 2] << 16); noise.append(np.where(v & 0x800000, v - 0x1000000, v))
    noise = np.concatenate(noise)
    fan_db = db(noise)
    rng = np.random.default_rng(1)
    F = lambda s: fan(s, rng, noise)
    def M(case, s, lvl):
        return music(case, s, lvl, F(s))   # music always plays over the fan, as in the room
    sil = lambda s: rng.standard_normal(int(s * SR)) * 10 ** (-91 / 20) * 8388608
    def clicks(x, every=2.0, db_over=30):
        """Sharp 5 ms clicks (a glass, a door) every ~`every` s, db_over above the fan."""
        x = x.copy(); a = 10 ** ((fan_db + db_over) / 20) * 8388608
        for t in np.arange(1.0, len(x) / SR - 0.1, every):
            i = int((t + rng.uniform(-0.3, 0.3)) * SR); n = int(0.005 * SR)
            x[i:i + n] += a * rng.standard_normal(n) * np.exp(-np.arange(n) / (0.0015 * SR))
        return x
    # (name, signal, (min returns, max returns), (min drops, max drops))
    S = [
        ("fan only, 5 min", F(300), (0, 0), (0, 0)),
        # hush waits up to 60 s for the music, so the gap is 30 s; after the music returns, the
        # fan alone must not set anything off again
        ("loud music 30 s, fan 30 s, music 20 s, fan 120 s", np.concatenate([M(0, 30, -30), F(30), M(0, 20, -30), F(120)]), (1, 1), (1, 1)),
        ("music 10 dB over the fan, same pattern", np.concatenate([M(0, 30, fan_db + 10), F(30), M(0, 20, fan_db + 10), F(120)]), (0, 1), (0, 1)),
        ("music at the fan's level, same pattern", np.concatenate([M(0, 30, fan_db), F(30), M(0, 20, fan_db), F(120)]), (0, 1), (0, 1)),
        ("loud music, fan 90 s (hush gives up), music", np.concatenate([M(0, 30, -30), F(90), M(0, 20, -30)]), (0, 0), (0, 0)),
        ("music 10 dB over the fan, fan with clicks 30 s, music, fan with clicks 120 s",
         np.concatenate([M(0, 30, fan_db + 10), clicks(F(30)), M(0, 20, fan_db + 10), clicks(F(120))]), (0, 1), (0, 1)),
        ("loud music, DJ cuts 25 dB for 10 s, music", np.concatenate([M(0, 30, -30), M(0, 10, -55), M(0, 20, -30)]), (1, 1), (1, 1)),
        ("loud music, 3 s silence, music", np.concatenate([M(3, 30, -30), sil(3) + F(3), M(3, 20, -30)]), (1, 1), (1, 1)),
        ("silence, then music starts", np.concatenate([sil(10), M(0, 30, -30)]), (0, 0), (0, 0)),
        ("loud music then fan for 5 min", np.concatenate([M(0, 30, -30), F(300)]), (0, 0), (0, 0)),
        ("steady house 60 s", M(0, 60, -30), (0, 0), (0, 0)),
    ]
    print(f"fan recording: {len(noise)/SR:.0f} s at {fan_db:.1f} dBFS rms\n")
    bad = 0
    for name, x, (r0, r1), (d0, d1) in S:
        r, d, ev = run(moments, x)
        ok = r0 <= r <= r1 and d0 <= d <= d1
        bad += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name:52s} returns {r} (allowed {r0}-{r1})  drops {d} (allowed {d0}-{d1})")
        if not ok or '-v' in sys.argv:
            for e in ev[:12]: print('        ' + e.strip())
    print("\nALL PASSED" if not bad else f"\n{bad} FAILED")
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
