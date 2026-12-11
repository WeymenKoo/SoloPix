import sys, os, glob, time
import numpy as np, torch
from beat_this.inference import File2Beats
dev = 'cuda' if torch.cuda.is_available() else 'mps' if torch.backends.mps.is_available() else 'cpu'
f2b = File2Beats(checkpoint_path='final0', device=dev, dbn=False)
out = sys.argv[1]; files = sys.argv[2:]
os.makedirs(out, exist_ok=True)
t0 = time.time(); n = 0
for f in files:
    cid = os.path.splitext(os.path.basename(f))[0]
    dst = f'{out}/{cid}.beats'
    if os.path.exists(dst): continue
    try:
        beats, downbeats = f2b(f)
    except Exception as e:
        print('fail', f, e); continue
    np.savetxt(dst, np.asarray(beats), fmt='%.4f'); n += 1
print(f'{n} files in {time.time()-t0:.0f}s on {dev}')
