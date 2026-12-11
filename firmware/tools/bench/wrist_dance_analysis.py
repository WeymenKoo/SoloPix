import sys, glob, os, csv, datetime as dt, numpy as np
D = sys.argv[1]
ann = [(dt.datetime.strptime(_r[0], "%Y-%m-%d %H:%M"), dt.datetime.strptime(_r[1], "%Y-%m-%d %H:%M"), _r[2])
       for _r in list(csv.reader(open(D + "/activities_annotations.csv"), delimiter=";"))[1:] if len(_r) == 3]
def ordf(t): return t.toordinal() + (t.hour * 3600 + t.minute * 60) / 86400.0
def load(p):
    d = np.load(p, allow_pickle=False).view(np.recarray)
    return d
def calib(d):
    # still samples = long runs; fit offset + scale so |a| = 1 g
    m = d.d >= 50
    P = np.stack([d.x[m], d.y[m], d.z[m]], 1).astype(float)
    P = np.unique(P, axis=0)
    # sphere fit: |p - c|^2 = r^2  ->  2 p.c + (r^2 - c.c) = p.p
    A = np.hstack([2 * P, np.ones((len(P), 1))]); b = (P ** 2).sum(1)
    sol = np.linalg.lstsq(A, b, rcond=None)[0]; c = sol[:3]; r = np.sqrt(sol[3] + c @ c)
    res = np.abs(np.linalg.norm(P - c, axis=1) - r)
    return c, r, len(P), np.median(res) / r
def flicks(lin, thr, hold):
    over = lin > thr; conf = over[1:] & over[:-1]; n = 0; last = -10**9
    for i in np.flatnonzero(conf):
        if i - last >= hold: n += 1; last = i
    return n
rows = []
for p in sorted(glob.glob(D + "/*.npy")):
    act = os.path.basename(p).split("_")[0]
    d = load(p); c, r, npts, res = calib(d)
    for a, b, name in ann:
        if name != act: continue
        m = (d.t >= ordf(a)) & (d.t < ordf(b))
        if m.sum() < 1000: continue
        seg = d[m]
        rep = seg.d.astype(int)
        acc = (np.stack([seg.x, seg.y, seg.z], 1).astype(float) - c) / r
        acc = np.repeat(acc, rep, axis=0)                      # 100 Hz
        clip = ((seg.x == 0) | (seg.x == 255) | (seg.y == 0) | (seg.y == 255) | (seg.z == 0) | (seg.z == 255)).mean()
        g = np.zeros(3); lin = np.empty(len(acc))
        g[:] = acc[0]
        for i in range(len(acc)):
            g += (acc[i] - g) * 0.03
            lin[i] = np.linalg.norm(acc[i] - g)
        mins = len(acc) / 6000.0
        rows.append((os.path.basename(p), mins, r, res, 255 / r / 2, clip, lin))
        print(f"{os.path.basename(p):16s} {mins:5.1f} min  {r:5.1f} counts/g (fit residual {100*res:.0f}%, range about +-{127.5/r:.1f} g, clipped {100*clip:.2f}%)  lin accel g: median {np.median(lin):.2f} p90 {np.percentile(lin,90):.2f} p99 {np.percentile(lin,99):.2f} p99.9 {np.percentile(lin,99.9):.2f} max {lin.max():.2f}")
def shakes(lin, thr, rearm, need, win, hold=50):
    armed = True; times = []; n = 0; last = -10**9
    for i in range(len(lin)):
        v = lin[i]
        if armed and v > thr:
            armed = False; times.append(i); times = [t for t in times if i - t <= win]
            if len(times) >= need and i - last >= hold: n += 1; last = i; times = []
        elif v < rearm: armed = True
    return n
print()
rules = [("1 swing 4.0g", lambda l: flicks(l, 4.0, 50)), ("1 swing 4.5g", lambda l: flicks(l, 4.5, 50)), ("1 swing 5.0g", lambda l: flicks(l, 5.0, 50)),
         ("2x2.5g/0.4s", lambda l: shakes(l, 2.5, 1.0, 2, 40)), ("3x2.5g/0.8s", lambda l: shakes(l, 2.5, 1.0, 3, 80)),
         ("3x3.0g/0.8s", lambda l: shakes(l, 3.0, 1.2, 3, 80)), ("4x2.5g/1.0s", lambda l: shakes(l, 2.5, 1.0, 4, 100)), ("3x2.0g/0.6s", lambda l: shakes(l, 2.0, 0.8, 3, 60))]
print("events per minute while dancing:")
print(f"{'file':16s} " + " ".join(f"{n:>13s}" for n, _ in rules))
for name, mins, r, res, rng, clip, lin in rows:
    print(f"{name:16s} " + " ".join(f"{f(lin)/mins:13.2f}" for _, f in rules))
