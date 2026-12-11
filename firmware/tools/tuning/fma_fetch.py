import sys, ast, os, random
import pandas as pd
from concurrent.futures import ThreadPoolExecutor
from remotezip import RemoteZip
D = sys.argv[1]
t = pd.read_csv(f'{D}/fma_metadata/tracks.csv', index_col=0, header=[0, 1])
g = pd.read_csv(f'{D}/fma_metadata/genres.csv', index_col=0)
s = t[t[('set', 'subset')] == 'small']
random.seed(1)
want_el = {'Dance','House','Techno','Dubstep','Drum & Bass','Chip Music','Chiptune','Glitch','Jungle','Bigbeat','Electronic','IDM','Trip-Hop','Skweee','Breakcore - Hard'}
rows = []
for tid, r in s.iterrows():
    top = r[('track', 'genre_top')]
    subs = {g.loc[x, 'title'] for x in ast.literal_eval(r[('track', 'genres')])}
    rows.append((tid, top, subs))
el = [x for x in rows if x[1] == 'Electronic' and (x[2] & (want_el - {'Electronic'}))]
el_plain = [x for x in rows if x[1] == 'Electronic' and not (x[2] & (want_el - {'Electronic'}))]
pick = random.sample(el, min(420, len(el))) + random.sample(el_plain, 80)
pick += random.sample([x for x in rows if x[1] == 'Pop'], 150)
pick += random.sample([x for x in rows if x[1] == 'Hip-Hop'], 100)
os.makedirs(f'{D}/audio', exist_ok=True)
with open(f'{D}/picked.tsv', 'w') as f:
    for tid, top, subs in pick: f.write(f"{tid:06d}\t{top}\t{'|'.join(sorted(subs))}\n")
URL = 'https://os.unil.cloud.switch.ch/fma/fma_small.zip'
def fetch(chunk):
    with RemoteZip(URL) as z:
        names = set(z.namelist())
        for tid, _, _ in chunk:
            n = f'fma_small/{tid:06d}'[:-3] + f'/{tid:06d}.mp3'
            out = f'{D}/audio/{tid:06d}.mp3'
            if os.path.exists(out) or n not in names: continue
            data = z.read(n)
            open(out, 'wb').write(data)
chunks = [pick[i::8] for i in range(8)]
with ThreadPoolExecutor(8) as ex: list(ex.map(fetch, chunks))
print('downloaded', len(os.listdir(f'{D}/audio')), 'of', len(pick))
