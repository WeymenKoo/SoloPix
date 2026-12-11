"""Convert dataset audio to 16 kHz int32 (24-bit) as the glowstick mic would hear it.

Writes <out>/<id>.clean.npy and <out>/<id>.dev.npy (device simulation: speaker/venue EQ,
room reverb, crowd noise, level, mic noise floor)."""
import sys, os, zlib, json
import numpy as np, soundfile as sf
from scipy import signal
from concurrent.futures import ProcessPoolExecutor

SR = 16000

def to24(x):
    return np.clip(np.round(x * 8388608), -8388608, 8388607).astype(np.int32)

def pink(n, rng):
    w = rng.standard_normal(n)
    b, a = [0.049922035, -0.095993537, 0.050612699, -0.004408786], [1, -2.494956002, 2.017265875, -0.522189400]
    p = signal.lfilter(b, a, w)
    return p / (p.std() + 1e-12)

def crowd(n, rng):
    # babble-ish: band-passed noise (300-3k) with syllable-rate amplitude modulation + pink
    bp = signal.butter(2, [300, 3000], 'bandpass', fs=SR, output='sos')
    v = signal.sosfilt(bp, rng.standard_normal(n))
    env = signal.sosfilt(signal.butter(1, 4, fs=SR, output='sos'), np.abs(rng.standard_normal(n))) 
    v = v * (0.3 + env / (env.std() + 1e-9))
    v = v / (v.std() + 1e-12) + 0.5 * pink(n, rng)
    return v / (v.std() + 1e-12)

def synth_talk(n, rng):
    # same model as tools/sim/react_report.py: speech-band noise in syllable-rate bursts
    y = signal.sosfilt(signal.butter(2, [300, 3000], 'bandpass', fs=SR, output='sos'), rng.standard_normal(n))
    syl = np.maximum(signal.sosfilt(signal.butter(1, 4, fs=SR, output='sos'), rng.standard_normal(n)), 0)
    return y * syl

_SPEECH = None
def real_talk(n, rng, speech_dir):
    """One talker near the wrist: LibriSpeech utterances of one speaker with conversational pauses."""
    global _SPEECH
    if _SPEECH is None:
        _SPEECH = {}
        for root, _, fs in os.walk(speech_dir):
            for f in fs:
                if f.endswith('.flac'):
                    _SPEECH.setdefault(f.split('-')[0], []).append(os.path.join(root, f))
        _SPEECH = [sorted(v) for k, v in sorted(_SPEECH.items())]
    files = _SPEECH[rng.integers(len(_SPEECH))]
    out = np.zeros(n); i = int(rng.uniform(0, 1.0) * SR)
    while i < n:
        y, sr = sf.read(files[rng.integers(len(files))], dtype='float64')
        if sr != SR:
            g = np.gcd(SR, sr); y = signal.resample_poly(y, SR // g, sr // g)
        y = y[:n - i]; out[i:i + len(y)] += y
        i += len(y) + int(rng.uniform(0.15, 1.2) * SR)   # pause before the next sentence
    return out

# Share of talkers that are real speech; the rest use the synthetic model. 1.0 since 2026-12-09:
# the synthetic model hurts the detector about twice as much as real speech at the same level
# (README.md section 10.2), so tuning against it chases a problem that real voices mostly don't cause.
REAL_FRACTION = float(os.environ.get('TALK_REAL', '1.0'))

def add_talk(x, rng, speech_dir):
    """Someone talking close to the mic, from 4 dB louder than the music to 14 dB quieter.
    Real speech (LibriSpeech) unless TALK_REAL < 1."""
    use_real = speech_dir and rng.random() < REAL_FRACTION
    t = real_talk(len(x), rng, speech_dir) if use_real else synth_talk(len(x), rng)
    # light room on the talker (they are close, so mostly direct sound)
    L = int(0.25 * SR); ir = rng.standard_normal(L) * np.exp(-6.9 * np.arange(L) / L); ir /= np.sqrt((ir ** 2).sum())
    wet = signal.fftconvolve(t, ir)[:len(t)]
    t = 0.8 * t + 0.2 * wet * (t.std() / (wet.std() + 1e-12))
    snr = rng.uniform(-4, 14)                   # music level over talk level, dB
    t = t / (t.std() + 1e-12) * x.std() * 10 ** (-snr / 20)
    return x + t, dict(talk='real' if use_real else 'synth', talk_snr=snr)

def device_sim(x, rng, speech_dir=None, cid=''):
    """Returns the device signal, its settings, and (if speech_dir is given) the same signal
    with a talker added. The talk branch uses its own random generator, so the plain device
    signal is identical to what this script produced before talking was added."""
    kind = rng.choice(['laptop', 'club', 'flat'], p=[0.3, 0.45, 0.25])
    if kind == 'laptop':
        x = signal.sosfilt(signal.butter(2, rng.uniform(150, 300), 'highpass', fs=SR, output='sos'), x)
    elif kind == 'club':
        # low shelf boost under ~120 Hz
        lo = signal.sosfilt(signal.butter(2, rng.uniform(90, 140), 'lowpass', fs=SR, output='sos'), x)
        x = x + lo * (10 ** (rng.uniform(6, 12) / 20) - 1)
    # room reverb
    rt60 = rng.uniform(0.2, 1.2)
    L = int(rt60 * SR)
    ir = rng.standard_normal(L) * np.exp(-6.9 * np.arange(L) / L)
    ir /= np.sqrt((ir ** 2).sum()) + 1e-12
    wet = signal.fftconvolve(x, ir)[:len(x)]
    mix = rng.uniform(0.15, 0.5)
    x = (1 - mix) * x + mix * wet * (x.std() / (wet.std() + 1e-12))
    # crowd noise
    snr = rng.uniform(6, 25)
    x = x + crowd(len(x), rng) * x.std() * 10 ** (-snr / 20)
    meta = dict(kind=kind, rt60=rt60, snr=snr)
    xt = None
    if speech_dir is not None:
        trng = np.random.default_rng(zlib.crc32((cid + '/talk').encode()))
        xt, tm = add_talk(x, trng, speech_dir); meta.update(tm)
    # level: quiet room .. concert
    lvl = rng.uniform(-55, -12)
    floor = rng.standard_normal(len(x)) * 10 ** (-91 / 20)  # ICS-43434 noise floor
    s0 = x.std() + 1e-12
    x = x / s0 * 10 ** (lvl / 20) + floor
    if xt is not None:
        # same gain as the music, so the talker adds loudness the way it would in a room
        xt = xt / s0 * 10 ** (lvl / 20) + floor
        xt = np.clip(xt, -1, 1)
    meta['lvl'] = lvl
    return np.clip(x, -1, 1), meta, xt

def job(a):
    path, cid, out, speech_dir = a
    need = [f'{out}/{cid}.dev.npy'] + ([f'{out}/{cid}.talk.npy'] if speech_dir else [])
    if all(os.path.exists(p) for p in need):
        return cid
    try:
        x, sr = sf.read(path, dtype='float64', always_2d=True)
    except Exception as e:
        return None
    x = x.mean(1)
    if sr != SR:
        g = np.gcd(SR, sr); x = signal.resample_poly(x, SR // g, sr // g)
    x = x / (np.abs(x).max() + 1e-9) * 0.5
    rng = np.random.default_rng(zlib.crc32(cid.encode()))
    np.save(f'{out}/{cid}.clean.npy', to24(x * 0.1))  # ~ -30 dBFS-ish clean reference
    d, meta, dt = device_sim(x, rng, speech_dir, cid)
    np.save(f'{out}/{cid}.dev.npy', to24(d))
    if dt is not None:
        np.save(f'{out}/{cid}.talk.npy', to24(dt))
    json.dump({k: (float(v) if not isinstance(v, str) else v) for k, v in meta.items()}, open(f'{out}/{cid}.meta.json', 'w'))
    return cid

if __name__ == '__main__':
    # prep.py list.tsv out_dir [speech_dir]   speech_dir = LibriSpeech folder: also writes <id>.talk.npy
    lst, out = sys.argv[1], sys.argv[2]
    speech_dir = sys.argv[3] if len(sys.argv) > 3 else None
    os.makedirs(out, exist_ok=True)
    jobs = [tuple(l.rstrip('\n').split('\t')) + (out, speech_dir) for l in open(lst) if l.strip()]
    with ProcessPoolExecutor() as ex:
        done = [r for r in ex.map(job, jobs, chunksize=4) if r]
    print(f'prepared {len(done)} / {len(jobs)}')
