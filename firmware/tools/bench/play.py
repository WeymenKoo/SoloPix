import glob as _glob
PORT = (_glob.glob('/dev/cu.usbmodem*') + _glob.glob('/dev/ttyACM*') + ['?'])[0]  # the board's USB serial port
"""play.py <label> <seconds> [wav] [sysvol]  -> logs serial stats while (optionally) playing wav. Restores volume."""
import sys, time, subprocess, re, serial, statistics as st
label, dur = sys.argv[1], float(sys.argv[2])
wav = sys.argv[3] if len(sys.argv) > 3 else None
vol = int(sys.argv[4]) if len(sys.argv) > 4 else 10
assert vol <= 45, "too loud for night"
s = serial.Serial(); s.port=PORT; s.baudrate=115200; s.timeout=0.1; s.dtr=False; s.rts=False; s.open()
old = subprocess.run(['osascript','-e','output volume of (get volume settings)'],capture_output=True,text=True).stdout.strip()
p = None
try:
    if wav:
        subprocess.run(['osascript','-e',f'set volume output volume {vol}'])
        p = subprocess.Popen(['afplay', wav])
    t0=time.time(); buf=''
    while time.time()-t0 < dur:
        buf += s.read(4096).decode('utf-8','replace')
finally:
    if p: p.kill()
    subprocess.run(['osascript','-e',f'set volume output volume {old}'])
    s.close()
open(f'log_{label}.txt','w').write(buf)
rows=[]
lines=buf.split('\n')
for i,l in enumerate(lines):
    m=re.match(r'bpm\s+([\d.]+)\s+conf ([\d.]+)\s+beats\s+(\d+)\s+onsets\s+(\d+)\s+level\s+(-?[\d.]+)',l)
    if m and i+1<len(lines):
        g=re.search(r'gate: (\w+)\s+spikiness ([\d.]+).*peak level (-?[\d.]+)',lines[i+1])
        mx=re.search(r'max\s+(\d+) us.*skipped draws (\d+)',l)
        if g: rows.append((float(m[1]),float(m[2]),int(m[3]),float(m[5]),g[1],float(g[2]),float(g[3]),int(mx[1]),int(mx[2])))
n=len(rows)
if not n: print(label,'no rows'); sys.exit()
op=sum(r[4]=='open' for r in rows)
half=rows[n//2:]
print(f"{label}: {n} rows  gate open {100*op/n:.0f}%  level med {st.median(r[3] for r in rows):.1f} max {max(r[3] for r in rows):.1f}  peaklvl med {st.median(r[6] for r in rows):.1f}  spik med {st.median(r[5] for r in rows):.1f}")
print(f"   2nd half: bpm med {st.median(r[0] for r in half):.1f} (min {min(r[0] for r in half):.1f} max {max(r[0] for r in half):.1f})  conf med {st.median(r[1] for r in half):.2f}  beats {half[-1][2]-half[0][2]} in {len(half)*0.5:.0f}s  max frame {max(r[7] for r in rows)} us  skipped/row med {st.median(r[8] for r in rows)}")
