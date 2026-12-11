"""CMA-ES search over beat::Params on the prepared dataset; also `tune.py <work> report [params.json]`.

Since 2026-12-09 every clip is scored in two versions, the plain device simulation (.dev.npy) and
the same with someone talking near the mic (.talk.npy, prep.py with a speech folder), each from
two start moments. The objective is the mean J of the two versions, so a parameter set can't
win on talking by giving up plain music. KINDS=dev reproduces the 2026-12-08 objective (one start).
"""
import sys, os, glob, json, zlib, time
import numpy as np, cma
from multiprocessing import Pool
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from evalset import run_one, DEFAULT, PARAM_NAMES

S = sys.argv[1]; LIB = os.environ.get('BEATLIB', f'{S}/beatlib.so')
GT = f'{S}/data/ann/beat_this_annotations-1.1/gtzan/annotations/beats'
TE = f'{S}/data/teacher_fma'
DANCE_GTZAN = {'disco', 'pop', 'hiphop', 'reggae', 'rock', 'metal', 'country'}

fma_genre = {}
for l in open(f'{S}/data/fma/picked.tsv'):
    tid, top, subs = l.rstrip('\n').split('\t'); fma_genre[f'fma_{tid}'] = (top, subs)

KINDS = os.environ.get('KINDS', 'dev,talk').split(',')
TALK_W = 0.5   # weight of the talking version in the objective
# Training cost controls. Over ~1000 clips the start-moment luck averages out, so training uses
# one start per clip (the test report and tools/sim/robust_report.py use several). The talking
# version is only trained where the talker is under 8 dB below the music: quieter talk barely
# changes the result (F 0.635 vs 0.651 without), so those runs repeat the plain version.
TRAIN_STARTS = int(os.environ.get('TRAIN_STARTS', '1'))
TALK_MAX_SNR = float(os.environ.get('TALK_MAX_SNR', '8'))
PATIENCE_GENS, MIN_EVALS = 8, 120   # stop when the best hasn't improved for this many generations

def starts(cid, kind, n):
    """n start moments for this clip, spread over one 128 ms tempo-update period."""
    u = (zlib.crc32(f'{cid}/{kind}'.encode()) % 1000) / 1000.0
    return [0.128 * ((u + k / n) % 1.0) for k in range(n)]

def load(kinds=None):
    kinds = kinds or KINDS
    items = []
    for f in sorted(glob.glob(f'{S}/data/prep/*.{kinds[0]}.npy')):
        cid = os.path.basename(f).split('.')[0]
        files = {k: f'{S}/data/prep/{cid}.{k}.npy' for k in kinds}
        if not all(os.path.exists(v) for v in files.values()): continue
        if cid.startswith('gtzan_'):
            if not os.path.exists(f'{GT}/{cid}.beats'): continue   # reggae_00086 has no annotation in v1.1
            g = cid.split('_')[1]; ref = np.loadtxt(f'{GT}/{cid}.beats', ndmin=2)[:, 0]
            group = f'gtzan/{g}'; use = g in DANCE_GTZAN
        else:
            p = f'{TE}/{cid[4:]}.beats'
            if not os.path.exists(p): continue
            ref = np.loadtxt(p, ndmin=1)
            top, subs = fma_genre[cid]; group = f'fma/{top}'; use = True
        if len(ref) < 8: continue  # no usable beat (ambient etc.)
        test = zlib.crc32(cid.encode()) % 10 < 3
        it = dict(f=files, ref=ref, group=group, use=use, test=test, id=cid)
        mp = f'{S}/data/prep/{cid}.meta.json'
        if os.path.exists(mp): it.update(json.load(open(mp)))
        items.append(it)
    return items

def score1(res):
    F = np.nanmean([r['F'] for r in res]); A = np.nanmean([r['AMLt'] for r in res])
    p = np.nanmean([r['prec'] for r in res]); c = np.nanmean([r['cover'] for r in res])
    cf = 2 * p * c / (p + c + 1e-9)
    return 0.5 * F + 0.2 * A + 0.3 * cf, dict(F=F, AMLt=A, prec=p, cover=c, confF=cf)

def score(res):
    """res: {kind: list of per-run metrics}. Objective = weighted mean J over the kinds."""
    per = {k: score1(v) for k, v in res.items()}
    w = {k: (TALK_W if k == 'talk' else 1.0 - TALK_W if 'talk' in per else 1.0) for k in per}
    w = {k: v / sum(w.values()) for k, v in w.items()}
    return sum(w[k] * per[k][0] for k in per), per

def run(pool, items, prm, nstarts=TRAIN_STARTS, train=False):
    """Runs every clip of every kind from nstarts start moments. Returns {kind: [metrics...]},
    and the clip index of each run in the same order. train=True skips the talking runs whose
    talker is quieter than TALK_MAX_SNR below the music."""
    jobs, idx = {k: [] for k in KINDS}, {k: [] for k in KINDS}
    for i, it in enumerate(items):
        for k in KINDS:
            if train and k == 'talk' and it.get('talk_snr', -99) >= TALK_MAX_SNR: continue
            for c in starts(it['id'], k, nstarts):
                jobs[k].append((LIB, it['f'][k], it['ref'], prm, c)); idx[k].append(i)
    flat = [(k, j) for k in KINDS for j in jobs[k]]
    out = pool.map(run_one, [j for _, j in flat], chunksize=8)
    res = {k: [] for k in KINDS}
    for (k, _), r in zip(flat, out): res[k].append(r)
    return res, idx

def report(pool, items, prm, title, nstarts=4):
    res, idx = run(pool, items, prm, nstarts)
    j, per = score(res)
    print(f'{title}: J {j:.4f}  ({nstarts} starts per clip)', flush=True)
    for k in KINDS:
        jk, m = per[k]
        print(f'  [{k}] J {jk:.4f}  ' + '  '.join(f'{kk} {v:.3f}' for kk, v in m.items()))
        groups = sorted({it['group'] for it in items})
        for g in groups:
            rr = [r for r, i in zip(res[k], idx[k]) if items[i]['group'] == g]
            jj, mm = score1(rr)
            print(f'    {g:<20s} n={len(rr)//nstarts:3d}  F {mm["F"]:.3f}  AMLt {mm["AMLt"]:.3f}  prec {mm["prec"]:.3f}  cover {mm["cover"]:.3f}')
        if k == 'talk':
            # by how loud the talker is (prep.py draws music-over-talk SNR from -4 to 14 dB)
            for lo, hi, name in [(-4, 2, 'talk louder or equal'), (2, 8, 'talk 2-8 dB under'), (8, 14, 'talk 8-14 dB under')]:
                rr = [r for r, i in zip(res[k], idx[k]) if lo <= items[i].get('talk_snr', 99) < hi]
                if rr:
                    jj, mm = score1(rr)
                    print(f'    {name:<20s} n={len(rr)//nstarts:3d}  F {mm["F"]:.3f}  AMLt {mm["AMLt"]:.3f}  confF {mm["confF"]:.3f}')
        off = np.nanmedian([r['offset'] for r in res[k]])
        print(f'    median timing offset {off*1000:+.1f} ms (negative = lights early)')
    return j

# search space: (name, lo, hi)
SPACE = [('alpha', 0.80, 0.97), ('eta', 2.0, 10.0), ('tempoCenter', 95, 150), ('tempoWidth', 0.3, 1.5),
         ('tempoDrift', 0.01, 0.10), ('wLow', 0.1, 4.0), ('wHigh', 0.1, 4.0), ('gateDb', 30, 70),
         ('confTau', 3, 12), ('confScale', 2, 8)]
# FIX="tempoCenter,..." keeps those parameters at their DEFAULT (or FIX="tempoCenter=124" at a given value)
FIXED = {}
for f in filter(None, os.environ.get('FIX', '').split(',')):
    k, _, v = f.partition('='); FIXED[k] = float(v) if v else DEFAULT[k]
SPACE = [sp for sp in SPACE if sp[0] not in FIXED]

def decode(z):
    prm = dict(DEFAULT, **FIXED)
    for (k, lo, hi), v in zip(SPACE, z):
        prm[k] = lo + (hi - lo) * float(np.clip(v, 0, 1))
    return prm

if __name__ == '__main__':
    items = load()
    if len(sys.argv) > 2 and sys.argv[2] == 'report':
        prm = dict(DEFAULT)
        if len(sys.argv) > 3: prm.update(json.load(open(sys.argv[3])))
        with Pool() as pool:
            report(pool, [it for it in items if it['use'] and it['test']], prm, 'TEST')
        sys.exit()
    train = [it for it in items if it['use'] and not it['test']]
    test = [it for it in items if it['use'] and it['test']]
    print(f'{len(items)} clips; train {len(train)}, test {len(test)}; fixed {FIXED or "none"}; searching {[sp[0] for sp in SPACE]}')
    with Pool() as pool:
        t0 = time.time(); base, _ = run(pool, train, DEFAULT, train=True); jb, bper = score(base)
        print(f'baseline train J {jb:.4f}  ' + '  '.join(f'{k} {v[0]:.4f} (n={len(base[k])})' for k, v in bper.items()) + f'  ({time.time()-t0:.1f}s per evaluation)', flush=True)
        x0 = [(DEFAULT[k] - lo) / (hi - lo) for k, lo, hi in SPACE]
        es = cma.CMAEvolutionStrategy(x0, 0.2, {'bounds': [0, 1], 'popsize': 12, 'maxfevals': int(sys.argv[2]) if len(sys.argv) > 2 else 240, 'seed': 3, 'verbose': -9})
        best = (jb, DEFAULT); last_gain, gen = 0, 0
        while not es.stop():
            gen += 1
            zs = es.ask()
            js = []
            for z in zs:
                j, per = score(run(pool, train, decode(z), train=True)[0]); js.append(-j)
                if j > best[0]:
                    best = (j, decode(z)); last_gain = gen
                    json.dump(dict(best[1], _trainJ=j, **{f'_J_{k}': v[0] for k, v in per.items()}),
                              open(f'{S}/best_params_partial.json', 'w'), indent=1)
            es.tell(zs, js)
            print(f'  evals {es.countevals:4d}  best train J {best[0]:.4f}  ({time.time()-t0:.0f}s)', flush=True)
            if es.countevals >= MIN_EVALS and gen - last_gain >= PATIENCE_GENS:
                print(f'  stopping: no improvement for {PATIENCE_GENS} generations', flush=True); break
        prm = best[1]
        json.dump(prm, open(f'{S}/best_params.json', 'w'), indent=1)
        print('best params:', json.dumps({k: round(v, 3) for k, v in prm.items()}))
        report(pool, test, DEFAULT, 'TEST baseline')
        report(pool, test, prm, 'TEST tuned   ')
