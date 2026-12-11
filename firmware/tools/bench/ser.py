import glob as _glob
PORT = (_glob.glob('/dev/cu.usbmodem*') + _glob.glob('/dev/ttyACM*') + ['?'])[0]  # the board's USB serial port
import sys, time, serial
# usage: ser.py <seconds> [cmd@t ...]   e.g. ser.py 8 i@2 l@4
dur = float(sys.argv[1])
cmds = sorted((float(a.split('@')[1]), a.split('@')[0]) for a in sys.argv[2:])
s = serial.Serial()
s.port = PORT; s.baudrate = 115200; s.timeout = 0.1
s.dtr = False; s.rts = False
s.open()
t0 = time.time(); buf = b''
while time.time() - t0 < dur:
    while cmds and time.time() - t0 >= cmds[0][0]:
        c = cmds.pop(0)[1]
        if c == 'RESET':
            s.rts = True; time.sleep(0.1); s.rts = False
        else:
            s.write(c.encode())
        sys.stdout.write(f"\n>>> [{time.time()-t0:.1f}s] sent {c}\n")
    d = s.read(4096)
    if d:
        sys.stdout.write(d.decode('utf-8', 'replace')); sys.stdout.flush()
s.close()
