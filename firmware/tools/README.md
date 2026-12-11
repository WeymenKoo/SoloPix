# Firmware tools

Everything here runs on a laptop. Details and results: [`firmware/README.md`](../README.md), sections 8 and 9.

| Path | What |
|---|---|
| `sim/` | Tests that need no hardware: synthetic venue audio, detector and show reports, the sanitizer torture test. `make check` runs the gates (CI does the same) |
| `tuning/` | Dataset pipeline and optimiser for the beat-detector parameters |
| `bench/` | Scripts used with the board plugged in: serial logging, playback, recording |
| `captures/` | Recordings made with the device's own microphone, with true beat times |
| `beatlib.cpp`, `host_test.cpp` | the detector built as a host library, and a host test |
| `capture.py`, `wav16.py` | record raw audio from the device over serial; convert it to 16-bit WAV |
