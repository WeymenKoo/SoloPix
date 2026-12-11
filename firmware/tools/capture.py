#!/usr/bin/env python3
"""Record raw mic audio from the SoloPix board over USB serial into a 24-bit WAV.

Usage: capture.py OUT.wav [PORT]      (PORT e.g. COM5 on Windows; found automatically on a Mac/Linux)
The firmware streams 30 s when it receives 'r'. The port is opened without touching DTR/RTS,
so the board is not reset.
"""
import glob
import sys
import time
import wave

import serial


def main():
    out = sys.argv[1]
    port = sys.argv[2] if len(sys.argv) > 2 else (glob.glob("/dev/cu.usbmodem*") + glob.glob("/dev/ttyACM*"))[0]
    s = serial.Serial()
    s.port, s.baudrate, s.timeout = port, 115200, 1
    s.dtr = s.rts = False
    s.open()
    time.sleep(0.3)
    s.reset_input_buffer()
    s.write(b"r")

    # Skip any text until the binary header.
    window = b""
    t0 = time.time()
    while not window.endswith(b"RAW1"):
        b = s.read(1)
        if not b and time.time() - t0 > 5:
            sys.exit("no RAW1 header from device")
        window = (window + b)[-4:]
    sr = int.from_bytes(s.read(4), "little")
    total = int.from_bytes(s.read(4), "little")
    need = total * 3
    print(f"recording {total / sr:.1f} s at {sr} Hz ...", flush=True)

    data = bytearray()
    while len(data) < need:
        chunk = s.read(min(65536, need - len(data)))
        if not chunk:
            sys.exit(f"timeout after {len(data) // 3} of {total} samples")
        data += chunk
    tail = s.read(4)
    if tail != b"DONE":
        sys.exit(f"stream corrupted (bytes dropped): expected DONE trailer, got {tail!r}")

    with wave.open(out, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(3)
        w.setframerate(sr)
        w.writeframes(bytes(data))
    print(f"saved {out}")


if __name__ == "__main__":
    main()
