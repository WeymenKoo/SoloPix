#!/usr/bin/env python3
"""Unattended end of a tuning run (written 2026-12-09 so the overnight run could finish alone).

    python finish_run.py WORK_DIR [--no-flash]

1. Waits for tune.py in WORK_DIR to finish (tune_log.txt contains "TEST tuned").
2. Scores the defaults and best_params.json with tools/sim/talk_report.py (8 starts per clip).
3. Accepts the new parameters only if ALL of these hold:
   - held-out test, talking version: J up by at least 0.010
   - held-out test, plain version: J down by no more than 0.003
   - synthetic clean set: mean best-F down by no more than 0.01, worst clip down by no more than 0.05
   - real-mic recordings: mean best-F down by no more than 0.01
4. If accepted: writes them into lib/beat/BeatDetector.h, tools/tuning/evalset.py and
   tools/sim/beat_report.py, rebuilds, reruns robust_report (synthetic + real mic), react_report,
   quiet_room_test and the sanitizer torture test, builds both firmwares and flashes the breadboard.
5. Either way: a 90 s silent check of the board over serial (no audio is played): fps, worst
   frame, gate, returns / drops (must not change in silence), mic fault.
Everything goes to WORK_DIR/overnight_results.txt. No audio is ever played.
"""
import json, os, re, shutil, subprocess, sys, time

W = os.path.abspath(sys.argv[1]); FLASH = '--no-flash' not in sys.argv
FW = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
SIM = os.path.join(FW, 'tools', 'sim')
HOME = os.path.expanduser('~')
# Machine-specific paths: the defaults are the Windows laptop this was written on; override with
# GLOWSTICK_LLVM_BIN, GLOWSTICK_PYTHON and GLOWSTICK_BUILD on any other computer.
LLVM = os.environ.get('GLOWSTICK_LLVM_BIN', os.path.join(HOME, r'AppData\Local\Microsoft\WinGet\Packages\MartinStorsjo.LLVM-MinGW.UCRT_Microsoft.Winget.Source_8wekyb3d8bbwe\llvm-mingw-20261117-ucrt-x86_64\bin'))
ENV = dict(os.environ, HOME=HOME, PATH=os.pathsep.join([LLVM, os.path.join(HOME, '.local', 'bin'), os.environ.get('PATH', '')]))
TESTPY = os.environ.get('GLOWSTICK_PYTHON', os.path.join(HOME, 'glowstick-venv', 'Scripts', 'python.exe'))
BUILD = os.environ.get('GLOWSTICK_BUILD', os.path.join(HOME, 'glowstick-build')); os.makedirs(BUILD, exist_ok=True)
OUT = open(os.path.join(W, 'overnight_results.txt'), 'a', encoding='utf-8')
NAMES = ['alpha', 'eta', 'tempoCenter', 'tempoWidth', 'tempoDrift', 'wLow', 'wMid', 'wHigh', 'gateDb', 'pickK', 'leadFrames', 'confTau', 'confScale']


def log(*a):
    s = ' '.join(str(x) for x in a)
    print(s, flush=True); OUT.write(s + '\n'); OUT.flush()


def sh(cmd, cwd=None, timeout=3600):
    # Windows CreateProcess looks programs up in OUR PATH, not ENV's, so resolve the name here
    cmd = [shutil.which(cmd[0], path=ENV['PATH']) or cmd[0], *cmd[1:]]
    r = subprocess.run(cmd, cwd=cwd, env=ENV, capture_output=True, text=True, timeout=timeout)
    return r.returncode, (r.stdout or '') + (r.stderr or '')


def cxx(out, srcs, extra=()):
    inc = ['-I' + os.path.join(FW, 'lib', 'beat'), '-I' + os.path.join(FW, 'src')]
    return sh(['c++', '-O2', '-std=c++17', *extra, *inc, *srcs, '-o', out], cwd=SIM)


def talk_report(lib, *params):
    rc, o = sh([TESTPY, 'talk_report.py', lib, *params], cwd=SIM, timeout=7200)
    rows = {}
    for l in o.splitlines():
        m = re.match(r'(\S+)\s+((?:[\d.]+/[\d.]+\s+){5})\s*([\d.]+)/([\d.]+)', l)
        if m:
            v = [tuple(map(float, p.split('/'))) for p in m.group(2).split()]
            rows[m.group(1)] = dict(zip(['clean', 'talk-10', 'talk0', 'talk+6', 'real'], v))
    return rows, o


def silent_check(secs=90):
    import serial
    s = serial.Serial(); s.port, s.baudrate, s.timeout = 'COM5', 115200, 0.1; s.dtr = s.rts = False
    s.open(); s.write(b's'); t0 = time.time(); buf = b''
    while time.time() - t0 < secs:
        buf += s.read(4096)
    s.write(b's'); time.sleep(0.3); buf += s.read(65536); s.close()
    txt = buf.decode('utf-8', 'replace')
    c = re.findall(r'drops (\d+)\s+returns (\d+)', txt)
    fps = [float(x) for x in re.findall(r'fps ([\d.]+)', txt)]
    mx = [int(x) for x in re.findall(r'max\s+(\d+) us', txt)]
    gate = re.findall(r'gate: (\w+)', txt)
    lvl = [float(x) for x in re.findall(r'level (-?[\d.]+) dBFS', txt)]
    log(f'  silent {secs}s: {len(fps)} stats lines, fps {min(fps) if fps else 0:.1f}-{max(fps) if fps else 0:.1f}, worst frame {max(mx) if mx else 0} us,'
        f' gate open {100 * gate.count("open") / max(len(gate), 1):.0f}%, level median {sorted(lvl)[len(lvl) // 2] if lvl else 0:.0f} dBFS,'
        f' drops {c[0] if c else "?"} -> {c[-1] if c else "?"}, MIC FAULT {"YES" if "MIC FAULT" in txt else "no"}')
    open(os.path.join(W, 'silent_check_serial.txt'), 'w', encoding='utf-8').write(txt)
    return c and c[0] == c[-1]


def patch_defaults(p):
    r = {k: round(float(p[k]), 3) for k in NAMES if k in p}
    h = os.path.join(FW, 'lib', 'beat', 'BeatDetector.h'); s = open(h, encoding='utf-8').read()
    for k in ['alpha', 'eta', 'tempoCenter', 'tempoWidth', 'tempoDrift', 'gateDb', 'confTau', 'confScale']:
        s, n = re.subn(rf'(float {k} = )[\d.]+f;', rf'\g<1>{r[k]}f;', s); assert n == 1, k
    s, n = re.subn(r'float wLow = [\d.]+f, wMid = 1.0f, wHigh = [\d.]+f;', f'float wLow = {r["wLow"]}f, wMid = 1.0f, wHigh = {r["wHigh"]}f;', s); assert n == 1
    open(h, 'w', encoding='utf-8').write(s)
    e = os.path.join(FW, 'tools', 'tuning', 'evalset.py'); s = open(e, encoding='utf-8').read()
    for k in r:
        s, n = re.subn(rf'(\b{k}=)[\d.]+', rf'\g<1>{r[k] if k not in ("wMid", "leadFrames") else int(r[k])}', s, count=1)
    open(e, 'w', encoding='utf-8').write(s)
    b = os.path.join(SIM, 'beat_report.py'); s = open(b, encoding='utf-8').read()
    lst = [r[k] if k not in ('leadFrames',) else int(r[k]) for k in NAMES]
    s, n = re.subn(r'^DEFAULT = \[.*\]$', 'DEFAULT = [' + ', '.join(str(v) for v in lst) + ']', s, flags=re.M); assert n == 1
    open(b, 'w', encoding='utf-8').write(s)
    return r


def main():
    log(f'\n===== finish_run {time.strftime("%Y-%m-%d %H:%M")} =====')
    tl = os.path.join(W, 'tune_log.txt')
    t0 = time.time()
    while 'TEST tuned' not in (open(tl, encoding='utf-8', errors='replace').read() if os.path.exists(tl) else ''):
        if time.time() - t0 > 5 * 3600: log('tuner did not finish within 5 h; stopping'); return
        time.sleep(60)
    time.sleep(90)  # let the final report finish printing
    tlog = open(tl, encoding='utf-8', errors='replace').read()
    log('--- tuner log (end) ---'); log('\n'.join(tlog.splitlines()[-60:]))
    js = re.findall(r'\[(dev|talk)\] J ([\d.]+)', tlog)
    base = {k: float(v) for k, v in js[:2]}; tuned = {k: float(v) for k, v in js[2:4]}
    best = json.load(open(os.path.join(W, 'best_params.json')))
    log('best params:', json.dumps({k: round(v, 3) for k, v in best.items() if not k.startswith('_')}))
    lib = os.path.join(W, 'beatlib.dll')
    rows, o = talk_report(lib, 'defaults', os.path.join(W, 'best_params.json'))
    rows0 = rows.get('defaults'); rows1 = rows.get('best_params.json')
    log('--- talk_report (best-F mean/worst over 8 starts) ---'); log(o.strip())
    checks = [
        ('test talking J +0.010', tuned.get('talk', 0) - base.get('talk', 1) >= 0.010, f"{base.get('talk')} -> {tuned.get('talk')}"),
        ('test plain J >= -0.003', tuned.get('dev', 0) - base.get('dev', 1) >= -0.003, f"{base.get('dev')} -> {tuned.get('dev')}"),
    ]
    if rows0 and rows1:
        checks += [
            ('synthetic clean mean >= -0.01', rows1['clean'][0] - rows0['clean'][0] >= -0.01, f"{rows0['clean']} -> {rows1['clean']}"),
            ('synthetic clean worst >= -0.05', rows1['clean'][1] - rows0['clean'][1] >= -0.05, ''),
            ('real-mic mean >= -0.01', rows1['real'][0] - rows0['real'][0] >= -0.01, f"{rows0['real']} -> {rows1['real']}"),
        ]
    else:
        checks.append(('talk_report parsed', False, ''))
    for name, ok, info in checks: log(f"  {'PASS' if ok else 'FAIL'}  {name}  {info}")
    accept = all(ok for _, ok, _ in checks)
    log('DECISION:', 'ACCEPT new parameters' if accept else 'KEEP current parameters')
    if accept:
        r = patch_defaults(best); log('wrote defaults:', r)
        newlib = os.path.join(BUILD, 'beatlib_new.dll')
        rc, o = cxx(newlib, ['../beatlib.cpp', '../../lib/beat/BeatDetector.cpp'], ['-shared', '-static']); log('beatlib build rc', rc, o[-300:])
        for args in ([newlib, '8', '-v'], [newlib, '8', '-v', '../captures/realmic-2026-12-09-laptop-speaker']):
            rc, o = sh([TESTPY, 'robust_report.py', *args], cwd=SIM); log('--- robust_report', ' '.join(args[1:]), '---'); log(o.strip()[-2500:])
        shl = os.path.join(BUILD, 'showlib_new.dll')
        rc, o = cxx(shl, ['showlib.cpp', '../../src/Show.cpp', '../../lib/beat/BeatDetector.cpp'], ['-shared', '-static'])
        rc, o = sh([TESTPY, 'react_report.py', shl], cwd=SIM); log('--- react_report ---'); log(o.strip()[-1200:])
    mom = os.path.join(BUILD, 'moments.exe')
    cxx(mom, ['moments_test.cpp', '../../src/Show.cpp', '../../lib/beat/BeatDetector.cpp'])
    rc, o = sh([TESTPY, 'quiet_room_test.py', mom], cwd=SIM); log('--- quiet_room_test ---'); log(o.strip()[-1600:])
    tort = os.path.join(BUILD, 'torture.exe')
    rc, o = cxx(tort, ['torture_test.cpp', '../../src/Show.cpp', '../../lib/beat/BeatDetector.cpp'],
                ['-O1', '-g', '-fsanitize=address,undefined', '-fno-sanitize=shift-base', '-fno-sanitize-recover=all'])
    rc, o = sh([tort], cwd=BUILD, timeout=1800); log('--- torture_test rc', rc, '---'); log(o.strip()[-400:])
    if accept:
        rc, o = sh(['pio', 'run', '-e', 'pcb_v4'], cwd=FW, timeout=1800); log('pcb_v4 build rc', rc, o.strip()[-200:])
        if FLASH:
            rc, o = sh(['pio', 'run', '-e', 'breadboard', '-t', 'upload', '--upload-port', 'COM5'], cwd=FW, timeout=1800)
            log('breadboard flash rc', rc, o.strip()[-300:]); time.sleep(8)
    try:
        silent_check(90)
    except Exception as e:
        log('silent check failed to run:', e)
    log('===== done', time.strftime('%H:%M'), '=====')


if __name__ == '__main__':
    main()
