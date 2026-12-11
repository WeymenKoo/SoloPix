import glob as _glob
PORT = (_glob.glob('/dev/cu.usbmodem*') + _glob.glob('/dev/ttyACM*') + ['?'])[0]  # the board's USB serial port
"""Play every synthetic case quietly through the laptop speaker, record it with the device mic ('r'),
align to the source by cross-correlating envelopes, save wav + true beat times."""
import sys, os, time, subprocess, wave, numpy as np, serial
from scipy import signal
FW = sys.argv[1]; OUT = sys.argv[2]; VOL = int(sys.argv[3]); assert VOL <= 45
sys.path.insert(0, FW + "/tools/sim")
from synth import make_clip, CASES, SR
os.makedirs(OUT, exist_ok=True)

def env(x):
    e = np.abs(signal.hilbert(x.astype(np.float64)))
    b, a = signal.butter(2, 20, fs=SR); e = signal.lfilter(b, a, e)
    return e[::40] - e[::40].mean()          # 400 Hz envelope

def capture(s, src):
    """Starts recording, then playback, so the capture contains the start of the music."""
    time.sleep(0.6); s.reset_input_buffer(); s.write(b"r")
    win = b""; t0 = time.time()
    while not win.endswith(b"RAW1"):
        b = s.read(1)
        if not b and time.time() - t0 > 5: raise RuntimeError("no header")
        win = (win + b)[-4:]
    sr = int.from_bytes(s.read(4), "little"); total = int.from_bytes(s.read(4), "little")
    p = subprocess.Popen(['afplay', src])
    try:
        data = bytearray()
        while len(data) < total * 3:
            c = s.read(min(65536, total * 3 - len(data)))
            if not c: raise RuntimeError("timeout")
            data += c
        if s.read(4) != b"DONE": raise RuntimeError("corrupt")
    finally:
        p.kill()
    return bytes(data)

old = subprocess.run(['osascript','-e','output volume of (get volume settings)'],capture_output=True,text=True).stdout.strip()
s = serial.Serial(); s.port=PORT; s.baudrate=115200; s.timeout=1; s.dtr=False; s.rts=False; s.open()
s.write(b"s") if False else None
try:
    subprocess.run(['osascript','-e',f'set volume output volume {VOL}'])
    for i, case in enumerate(CASES):
        c = dict(case); c.update(snr_db=40, wet=0.0, bass_db=0, level_dbfs=-20, clip=False)
        x, beats, _ = make_clip(c)
        xf = x.astype(np.float64); xf = xf / np.abs(xf).max() * 0.8
        src = f"src{i}.wav"
        w = wave.open(src, "wb"); w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR); w.writeframes((xf*32767).astype('<i2').tobytes()); w.close()
        raw = None
        for attempt in range(4):
            try: raw = capture(s, src); break
            except RuntimeError as e:
                print("  retry:", e, flush=True); time.sleep(3); s.reset_input_buffer()
        if raw is None: print("  FAILED", case["name"]); continue
        b = np.frombuffer(raw, np.uint8).reshape(-1, 3).astype(np.int32)
        y = b[:,0] | (b[:,1] << 8) | (b[:,2] << 16); y = np.where(y & 0x800000, y - 0x1000000, y)
        ey, ex = env(y), env(xf)
        # the capture starts before the music: find d in 0..2 s with ey[t + d] ~ ex[t]
        n = min(len(ex), len(ey)) - 800
        cc = np.array([np.dot(ey[d:d + n], ex[:n]) for d in range(800)])
        d = cc.argmax(); lag = -d * 40 / SR
        ref = beats - lag; ref = ref[(ref >= 0) & (ref < len(y)/SR)]
        name = f"{i:02d}_" + case["name"].replace(" ", "_").replace("(", "").replace(")", "").replace("->", "to")
        w = wave.open(f"{OUT}/{name}.wav", "wb"); w.setnchannels(1); w.setsampwidth(3); w.setframerate(SR); w.writeframes(raw); w.close()
        np.savetxt(f"{OUT}/{name}.beats.txt", ref, fmt="%.4f")
        rms = 20*np.log10(np.sqrt((y.astype(np.float64)**2).mean())/8388608)
        print(f"{name}: lag {lag:.2f}s  corr peak/median {cc.max()/abs(np.median(cc)):.1f}  rms {rms:.1f} dBFS  {len(ref)} beats", flush=True)
        time.sleep(1.5)
finally:
    subprocess.run(['osascript','-e',f'set volume output volume {old}'])
    s.close()
