"""Scores the firmware beat detector (via beatlib.so) against beat annotations with mir_eval."""
import sys, os, ctypes, glob, json
import numpy as np, mir_eval
from multiprocessing import Pool

LIB = None
PARAM_NAMES = ['alpha','eta','tempoCenter','tempoWidth','tempoDrift','wLow','wMid','wHigh','gateDb','pickK','leadFrames','confTau','confScale']
# Must match beat::Params defaults in lib/beat/BeatDetector.h
DEFAULT = dict(alpha=0.808, eta=4.55, tempoCenter=123.6, tempoWidth=1.054, tempoDrift=0.016, wLow=0.343, wMid=1,
               wHigh=0.772, gateDb=60, pickK=1.5, leadFrames=2, confTau=6.79, confScale=2.0)
CONF_ON = 0.6

def _lib(path):
    global LIB
    if LIB is None:
        LIB = ctypes.CDLL(path)
        LIB.run_detector.restype = ctypes.c_int
    return LIB

def run_one(args):
    # optional 5th item: start the detector this many seconds into the clip. Where it starts
    # changes the result (tools/sim/robust_report.py), so tuning scores several starts per clip.
    libpath, npy, ref, prm = args[:4]
    cut = args[4] if len(args) > 4 else 0.0
    lib = _lib(libpath)
    x = np.load(npy).astype(np.int32)
    if cut > 0:
        n0 = int(round(cut * 16000)); x = np.ascontiguousarray(x[n0:]); ref = ref - n0 / 16000.0
    p = np.array([prm[k] for k in PARAM_NAMES], np.float32)
    bt = np.zeros(4096, np.float32); bc = np.zeros(4096, np.float32); bpm = ctypes.c_float()
    n = lib.run_detector(x.ctypes.data_as(ctypes.c_void_p), len(x), p.ctypes.data_as(ctypes.c_void_p),
                         bt.ctypes.data_as(ctypes.c_void_p), bc.ctypes.data_as(ctypes.c_void_p), 4096, ctypes.byref(bpm))
    est, conf = bt[:n].astype(float), bc[:n]
    refb = ref
    # standard metrics skip the first 5 s (tracker warm-up), as in MIREX
    r = mir_eval.beat.trim_beats(refb); e = mir_eval.beat.trim_beats(est)
    F = mir_eval.beat.f_measure(r, e) if len(r) else np.nan
    try:
        cmlt, amlt = mir_eval.beat.continuity(r, e)[1], mir_eval.beat.continuity(r, e)[3]
    except Exception:
        cmlt = amlt = 0.0
    # what you see: confident flashes
    m = est >= 5.0
    confident = est[m & (conf >= CONF_ON)]
    if len(confident) and len(r):
        d = np.abs(confident[:, None] - r[None, :]).min(1)
        prec = float((d <= 0.07).mean())
        dr = np.abs(r[:, None] - confident[None, :]).min(1)
        cover = float((dr <= 0.07).mean())
    else:
        prec, cover = np.nan, 0.0
    # timing offset of matched beats (positive = lights late)
    if len(e) and len(r):
        j = np.abs(e[:, None] - r[None, :]).argmin(1); off = e - r[j]; off = off[np.abs(off) < 0.07]
        offset = float(np.median(off)) if len(off) else np.nan
    else:
        offset = np.nan
    return dict(F=F, CMLt=cmlt, AMLt=amlt, prec=prec, cover=cover, offset=offset, bpm=bpm.value)

def load_refs(ids, anndir):
    refs = {}
    for i in ids:
        a = np.loadtxt(f'{anndir}/{i}.beats', ndmin=2)
        refs[i] = a[:, 0]
    return refs

def evaluate(items, prm, libpath, pool=None):
    args = [(libpath, npy, ref, prm) for npy, ref in items]
    res = (pool.map(run_one, args, chunksize=8) if pool else list(map(run_one, args)))
    return res

def summarize(res, label=''):
    k = ['F', 'CMLt', 'AMLt', 'prec', 'cover', 'offset']
    out = {kk: float(np.nanmean([r[kk] for r in res])) for kk in k}
    s = '  '.join(f"{kk} {out[kk]*1000 if kk=='offset' else out[kk]:.3f}{'ms' if kk=='offset' else ''}" for kk in k)
    print(f'{label:<22s} n={len(res):4d}  {s}')
    return out

if __name__ == '__main__':
    S = sys.argv[1]; kind = sys.argv[2] if len(sys.argv) > 2 else 'dev'
    anndir = f'{S}/data/ann/beat_this_annotations-1.1/gtzan/annotations/beats'
    files = sorted(glob.glob(f'{S}/data/prep/gtzan_*.{kind}.npy'))
    ids = [os.path.basename(f).split('.')[0] for f in files]
    refs = load_refs(ids, anndir)
    items = [(f, refs[i]) for f, i in zip(files, ids)]
    prm = dict(DEFAULT)
    if len(sys.argv) > 3: prm.update(json.loads(sys.argv[3]))
    with Pool() as pool:
        res = evaluate(items, prm, f'{S}/beatlib.so', pool)
    summarize(res, f'GTZAN all ({kind})')
    for g in ['disco', 'pop', 'hiphop', 'reggae', 'rock', 'metal', 'country', 'blues', 'jazz', 'classical']:
        summarize([r for r, i in zip(res, ids) if f'_{g}_' in i], f'  {g}')
