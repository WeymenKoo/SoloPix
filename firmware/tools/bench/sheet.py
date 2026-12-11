import sys, ctypes, numpy as np
sys.path.insert(0, '.')
from PIL import Image
from synth import CASES, make_clip
import show_report as sr
lib = ctypes.CDLL(sys.argv[1])
c = dict(CASES[14]); c["dur"] = 90        # house 126 with breakdown
xs = []; 
x, beats, _ = make_clip(c)
x = np.concatenate([x, make_clip(CASES[0])[0], make_clip(CASES[5])[0]])
W = H = 8
raw, lim, fr = sr.run(lib, x, W, H, 0, 1.0, 5000, frames=True)
print("frames", fr.shape, "mean mA at full", raw.mean())
# one tile every 60 ms for 100 s -> rows of 2 s
step = 8; cols = 32; tiles = fr[::step]; rows = len(tiles) // cols
S = 6
img = Image.new("RGB", (cols * (W * S + 2), rows * (H * S + 2)), (20, 20, 20))
for k in range(rows * cols):
    t = np.clip(tiles[k].astype(float) * 1.0, 0, 255).astype(np.uint8)
    im = Image.fromarray(t, "RGB").resize((W * S, H * S), Image.NEAREST)
    img.paste(im, ((k % cols) * (W * S + 2), (k // cols) * (H * S + 2)))
img.save(sys.argv[2]); print(img.size)
