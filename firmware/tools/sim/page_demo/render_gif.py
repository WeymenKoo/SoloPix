"""Top-down GIFs of the simulated firmware output on the RevA board render, for the README."""
import json, sys, numpy as np, cv2, subprocess
import os
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.normpath(os.path.join(HERE, "../../../.."))
from PIL import Image, ImageDraw, ImageFont
D = np.load("frames.npz"); lx, ly, B = D["lx"], D["ly"], float(D["bright"])
SIMFPS, FPS = 125.0, 15
src = np.asarray(Image.open(os.path.join(ROOT, "hardware/RevA/Images/render_RevA_top.png")).convert("RGB")).astype(np.float32)
X0, Y0, PX = 216, 25, 1500 / 35.0          # board corner and px/mm in the KiCad render
board = src[Y0:Y0 + int(44 * PX), X0:X0 + int(35 * PX)]
S = 5.2                                     # output px per mm
BW, BH = int(35 * S), int(44 * S)
alb = cv2.resize((board / 255) ** 2.2, (BW, BH), interpolation=cv2.INTER_AREA)
vv, uu = np.mgrid[0:BH, 0:BW].astype(np.float32)
gx, gy = uu / S, vv / S
d2 = np.stack([(gx - x) ** 2 + (gy - y) ** 2 for x, y in zip(lx, ly)])
core = np.stack([np.clip(1.2 - np.maximum(abs(gx - x), abs(gy - y)) / 1.0, 0, 1) for x, y in zip(lx, ly)])  # 2x2 mm package
spill = np.exp(-d2 / (2 * 2.4 ** 2)) * 0.6 + np.exp(-d2 / (2 * 6.5 ** 2)) * 0.06
FONT = "/usr/share/fonts/opentype/inter/InterDisplay-Medium.otf"
f_l, f_s = ImageFont.truetype(FONT, 17), ImageFont.truetype(FONT, 12)

def leds(fr, t):
    a = min(int(t * SIMFPS), len(fr) - 1); b = max(a + 1, min(int((t + 1 / FPS) * SIMFPS), len(fr)))
    return fr[a:b].astype(np.float32).mean(0) / (B * 255)   # 0..1 of the step's full scale

def panel(c):
    lit = alb * (0.022 + 0.9 * np.tensordot(c.T, spill, axes=(1, 0)).transpose(1, 2, 0))
    em = np.tensordot(core.transpose(1, 2, 0), c, axes=(2, 0))
    em = em * 6 + em.max(-1, keepdims=True) * 0.4
    out = lit + em
    out = out + sum(w * cv2.GaussianBlur(em, (0, 0), s) for s, w in ((2, 0.4), (8, 0.35), (22, 0.2)))
    m = out.max(-1, keepdims=True) + 1e-6
    out = out / m * (1 - np.exp(-m * 1.8))
    return (np.clip(out, 0, 1) ** (1 / 2.2) * 255).astype(np.uint8)

def compose(names, t, labels, caption, pad=24, top=44, bot=54):
    W = len(names) * BW + (len(names) + 1) * pad; H = top + BH + bot
    im = Image.new("RGB", (W, H), (10, 11, 16))
    d = ImageDraw.Draw(im)
    for i, n in enumerate(names):
        x = pad + i * (BW + pad)
        im.paste(Image.fromarray(panel(leds(D[n], t))), (x, top))
        d.text((x, 12), labels[i], font=f_l, fill=(230, 232, 240))
    for k, line in enumerate(caption):
        d.text((pad, top + BH + 10 + 19 * k), line, font=f_s, fill=(150, 156, 172))
    return im

def gif(path, names, labels, caption, t0, t1):
    frames = [compose(names, t0 + k / FPS, labels, caption) for k in range(int((t1 - t0) * FPS))]
    W, H = frames[0].size
    p = subprocess.Popen(["ffmpeg", "-y", "-loglevel", "error", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", f"{W}x{H}", "-r", str(FPS), "-i", "-",
                          "-vf", "split[a][b];[a]palettegen=max_colors=96:stats_mode=full[p];[b][p]paletteuse=dither=bayer:bayer_scale=4:diff_mode=rectangle", "-loop", "0", path],
                         stdin=subprocess.PIPE)
    for f in frames: p.stdin.write(f.tobytes())
    p.stdin.close(); p.wait()

CAP = ["Software simulation, not a recording: the firmware's own code hearing a synthesized 128 BPM track",
       "through a simulated microphone, drawn at the real RevA LED positions. Top brightness step."]
if __name__ == "__main__":
    which = sys.argv[1]
    if which == "still":
        compose(["ripple", "orb", "penlight"], float(sys.argv[2]), ["Ripple", "Orb", "Penlight"], CAP).save("still.png")
    elif which == "looks":
        gif(os.path.join(ROOT, "docs/sim/sim_looks.gif"), ["ripple", "orb", "penlight"], ["Ripple", "Orb", "Penlight"], CAP, 9.0, 17.0)
