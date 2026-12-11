# Firmware design notes

The long version of [`firmware/README.md`](../README.md): how each part works, how it was tuned and tested.

PlatformIO project for the ESP32-C3 (Arduino 2.x / ESP-IDF 4.4). It listens through an I²S microphone, tracks the beat
and drives the LEDs on it.

> **Status.** It runs on the breadboard prototype (ESP32-C3 dev kit, ICS-43434 mic, 5 × 5 LED grid, IMU). The `pcb_v4`
> build target describes an earlier, larger wristband design (8 × 8 matrix, IMU). The SoloPix RevA board (16 LEDs, no IMU)
> has no target in `src/Board.h` yet: its pin map is in [`hardware/RevA/Docs/PIN_MAP_RevA.md`](../../hardware/RevA/Docs/PIN_MAP_RevA.md).
> Where this document says "8×8" or gives runtime figures, they are for that earlier target.

| Folder | What |
|---|---|
| `src/` | `Board.h` (all pins and board numbers), `main.cpp`, `Show`, `LedStrip`, `Imu`, `Power.h` |
| `lib/beat/` | `BeatDetector`: the beat tracker, platform-free C++ shared by the chip, the tests and the tuner |
| [`tools/`](.) | tests that need no hardware, the tuning pipeline, bench scripts, recordings |

Commands in this document are written from the repository root unless they start with `cd firmware`.
Section links below refer to this file.

**Contents:** [1 How it works](#1-how-it-works-in-one-picture) · [2 Build, flash, serial](#2-firmware-build-flash-serial) ·
[3 Beat detection](#3-beat-detection) · [4 Light show](#4-light-show) · [5 IMU](#5-imu) ·
[6 Fitting the ESP32-C3](#6-making-it-fit-the-esp32-c3) · [7 Self-protection](#7-how-the-firmware-protects-itself) ·
[8 Tuning](#8-tuning-the-beat-detector) · [9 Tests without hardware](#9-simulation-and-tests-without-hardware) ·
[10 Performance](#10-performance-summary) · [11 Status and next steps](#11-status-known-weaknesses-next-steps) ·
[12 Development setup](#12-development-setup) · [13 Sources](#13-sources-and-credits)

---

## 1. How it works, in one picture

Everything runs in one 8 ms frame loop (125 frames/s). The IMU sits in its own task, so a slow
I²C transfer can never delay the audio.

```mermaid
flowchart LR
    MIC["ICS-43434 mic<br/>I²S, 24-bit, 16 kHz"] -->|"128 samples<br/>every 8 ms"| BD
    subgraph LOOP["main loop, one 8 ms frame"]
        BD["BeatDetector<br/>spectrum → onsets → tempo → beat phase"] --> SHOW
        SHOW["Show<br/>noise gate, looks, variety, hush / drop"] --> PWR
        PWR["Power<br/>current limiter + 16→8-bit dither"] --> LED
        LED["LedStrip<br/>RMT driver, non-blocking"]
    end
    LED --> MATRIX["LED matrix<br/>5×5 grid / board matrix"]
    IMU["IMU task, 100 Hz<br/>tilt, dance energy, flick, shake"] -->|Motion| SHOW
    BTN["buttons"] --> LOOP
    SER["USB serial<br/>stats, debug, raw audio"] <--> LOOP
```

What makes it different from a typical "sound-reactive" LED project:
- It tracks the **beat**, not the volume. It predicts the next beat and fires 16 ms early to
  cancel its own analysis delay, so the light lands on the beat.
- Its settings were **tuned on 1,700 real music clips** run through a simulation of this mic in a
  room. The detector is the same C++ file on the chip and on the laptop (section 8).
- It keeps the beat when the kick goes away. In a vocal verse, a synth section or a build-up it
  holds the grid it had, the way a dancer keeps the beat in their head, and follows whatever is
  leading on top of it. When the kick comes back, it lands on the beat (section 3, step 7).
- It knows when there is nothing to react to (a quiet room, a fan) and idles instead of flickering.
- Every claim below comes with the test that measured it (section 9).

## 2. Firmware: build, flash, serial

```sh
cd firmware
pio run -e breadboard -t upload && pio device monitor   # dev-kit rig
pio run -e pcb_v4                                        # earlier wristband design (compiles and links; no RevA target yet)
```

`platformio.ini` puts the build directory in `~/.platformio/workspaces/glowstick` (outside any
synced folder). Platform `espressif32 @ ^6.9.0`, Arduino-ESP32 2.0.17, no external libraries.
The image is about 345 KB.

All board-specific numbers (pins, matrix size and wiring, LED currents, battery thresholds) live
in `src/Board.h`, one block per board, chosen by the PlatformIO environment.

| File | Role |
|---|---|
| `src/main.cpp` | I²S setup, main loop (mic hop → detector → IMU → show → limiter → LEDs), buttons, power off/on, battery, saved settings, serial |
| `lib/beat/BeatDetector.{h,cpp}` | The beat tracker (section 3) |
| `src/Show.{h,cpp}` | Detector + motion → light. Written against pixel positions, so the same code drives 5×5, 8×8, a strip or glasses |
| `src/LedStrip.{h,cpp}` | WS2812 driver on RMT, installed once, non-blocking |
| `src/Power.h` | LED current estimate + limiter, temporal dither from 16-bit frames to 8-bit LEDs |
| `src/Imu.{h,cpp}` | ICM-42670-P driver and motion features in their own FreeRTOS task; self-test; flick and shake detectors; wake-on-motion |

**Serial commands** (115200 baud):

| Key | Does |
|---|---|
| `s` | Stats every 0.5 s: BPM, confidence, beat count, level, fps, CPU per frame (budget 8000 µs) with a per-stage profile, gate state, LED current estimate, battery, IMU health, drops / returns counters, `MIC FAULT` if the mic reads digital silence for 2 s |
| `d` | Debug LED view: row 0 beat flash, row 2 low/mid/high hits (red/green/blue), row 4 confidence bar |
| `r` | Stream 30 s of raw mic audio; record with `tools/capture.py out.wav [port]` |
| `l` | Onboard LEDs: sync (RGB copies the matrix) → debug (red = mic dead, magenta = IMU unhealthy, blue = idling, green = following music, white = predicted beat, yellow = frame over budget; red LED heartbeat) → off |
| `t` | IMU self-test, then 15 s of live tilt / gyro with `FLICK` and `SHAKE` markers |
| `v` | Variety on/off for the ripple look |
| `m` `b` `c` `z` `i` `?` | Next look, brightness, penlight colour, off/on, board info, help |

### 2.1 The breadboard rig

What the firmware runs on today: an ESP32-C3-DevKit-RUST-1, whose ICM-42670-P IMU sits on the board's own I²C bus.

![Breadboard prototype](../../docs/photos/breadboard_0645.jpg)

| Signal | GPIO | Notes |
|---|---|---|
| LED data, 5 × 5 NeoPixel grid | 1 | RMT channel 0 |
| Button to GND | 3 | the only button on the rig |
| ICS-43434 BCLK / WS / DOUT | 4 / 5 / 6 | L/R pin to GND: left slot |
| I²C SDA / SCL (onboard) | 10 / 8 | IMU |
| Onboard WS2812 / red LED | 2 / 7 | status LEDs, RMT channel 1 |

## 3. Beat detection

Frame = 128 samples at 16 kHz → **125 frames/s, 8 ms**. All per-frame maths is integer or
fixed-point (section 6).

```mermaid
flowchart TD
    A["128 new samples, 24-bit"] --> B["Hann window + 512-point real FFT<br/>fixed point, block floating point"]
    B --> C["24 log-spaced bands, 40 Hz – 7.5 kHz<br/>power in dB via integer log2"]
    C --> D["SuperFlux onset strength<br/>rise vs. the max of neighbouring bands 2 frames back"]
    D --> E["weighted sum: wLow · low + wMid · mid + wHigh · high<br/>frames under gateDb ignored"]
    D --> H["adaptive peak picking per band group<br/>→ kick / snare / hat hits"]
    E --> F["onset envelope, last 4 s"]
    F --> T["TEMPO, every 16 frames, spread over 4 frames<br/>autocorrelation via FFT → comb filter 1–4× period<br/>→ log-Gaussian prior around tempoCenter<br/>→ HMM over tempo states (tempoDrift)<br/>→ sub-frame period, 55–203 BPM"]
    F --> P["BEAT PHASE<br/>BTrack cumulative score (alpha, eta), Q10<br/>simulate forward → predict the next beat"]
    T --> P
    P --> L["fire leadFrames (16 ms) early<br/>to cancel the analysis delay"]
    L --> OUT["beat flag, BPM, beat phase, flywheel"]
    C --> FW["FLYWHEEL<br/>loudest band under 125 Hz vs. its groove level<br/>≥ 12 dB down → hold the grid"]
    FW -->|"holding: feed the held beat,<br/>freeze tempo and confidence"| P
    L --> CF["CONFIDENCE<br/>was there a real onset within ±3 frames?<br/>EMA over confTau beats"]
    CF --> OUT
    H --> OUT
```

In words:
1. **Spectrum.** A 512-point real FFT (as a 256-point complex FFT with Q31 twiddles), power summed
   into 24 log-spaced bands.
2. **Onsets (SuperFlux).** Each band's rise against the *maximum of its neighbours two frames
   back*. That ignores vibrato and pitch slides (vocals, supersaws), which a plain spectral flux
   reads as hits. Low, mid and high groups are weighted and summed.
3. **Tempo.** Autocorrelation of 4 s of onset envelope; a comb filter adds the lags at 1–4× each
   period, which reinforces the true tempo; a prior centred on `tempoCenter` BPM resolves
   double/half ambiguity; an HMM stops the tempo jumping between frames; parabolic interpolation
   gives a sub-frame period (an integer period made the beats drift early).
4. **Phase.** The BTrack cumulative score: each frame's score is its onset strength plus the best
   score about one period back. After each beat, the score is run forward to predict the next one.
5. **Latency.** The flag fires 2 frames (16 ms) before the predicted beat.
6. **Confidence.** After each flash, check whether a real onset arrived within ±3 frames. The show
   uses this to decide whether to follow the beat grid or the raw hits.
7. **Flywheel** (added 2026-12-09). When the kick and bass that were there go away (a verse that
   is mostly vocals, a synth section, a breakdown, a build-up), the detector used to let the
   remaining sounds steer the beat: syllables and chord changes pulled it off the grid, and the
   kick often came back on the off-beat. Now it watches the loudest band under 125 Hz against the
   track's own groove level. When that falls 12 dB, it **holds the grid**: a fractional clock keeps
   ticking at the last tempo and is fed into the cumulative score in place of 70 % of the live
   onsets, the tempo estimate and confidence are frozen, and everything is released within
   0.1 s once the low end returns. It only compares against the track's own level, so a small
   speaker with no bass never triggers it. Measured with `tools/sim/kickless_test.py` (16 clips:
   house / pop / techno / hip-hop, each with a 32-beat section of chords only, vocals over chords,
   hats only, or a snare-roll build-up), detector beats on the true beat in the section:

   | Section | Before | Flywheel |
   |---|---|---|
   | vocals over chords (real speech) | 56 % | **91 %** |
   | chords only | 59 % | **74 %** |
   | hats and claps, no kick | 91 % | **100 %** |
   | snare-roll build-up | 97 % | 95 % |
   | first 8 beats after the kick returns, mean | 72 % | **84 %** |

   The misses that are left are mostly the techno clips, which were already on the off-beat before
   the section began; holding the grid also holds that mistake. No cost elsewhere: held-out
   dataset plain J 0.6978 → 0.6979, talking J 0.6226 → 0.6207 (within run-to-run noise),
   synthetic set mean F 0.93 → 0.93, real-mic recordings unchanged (a laptop speaker never
   triggers it). Settings `flyDropDb` and `flyHold` in `beat::Params`; 9 dB held more but cost
   0.004 on the dataset.

The 13 parameters (`beat::Params` in `BeatDetector.h`) were tuned on real music (section 8); the
flywheel's two settings were chosen with `kickless_test.py` and checked on the same dataset:

| alpha | eta | tempoCenter | tempoWidth | tempoDrift | wLow | wMid | wHigh | gateDb | pickK | leadFrames | confTau | confScale |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 0.808 | 4.55 | 123.6 | 1.054 | 0.016 | 0.343 | 1 | 0.772 | 60 | 1.5 | 2 | 6.79 | 2.0 |

## 4. Light show

Three looks, cycled with the button and remembered across power-off:
- **Ripple**, the music look. Changes pattern, colours and feel every phrase ("variety").
- **Orb**: a glowing ball that rolls as you tilt your wrist, swells on the beat. Lowest power.
- **Penlight**: one steady colour you pick (8 colours + white), breathing gently with the beat. Works with no music.

Brightness steps are 3 / 8 / 20 % of full PWM: these LEDs are far brighter than a dark venue
needs. At 8 % the brightest pixel is PWM 20 of 255, so the show draws 16-bit frames and
`power::dither` alternates each pixel between neighbouring PWM values over 4 frames to keep fades
smooth. Gamma ≈ 2.3 on output.

### 4.1 What drives each frame

```mermaid
flowchart TD
    IN["detector output + level + Motion"] --> G{"noise gate open?<br/>loud (> −45 dBFS), or spiky onsets<br/>(> 5× average) above −63 dBFS"}
    G -->|no| IDLE["idle: slow breathing glow"]
    G -->|yes| W["beatWeight = smoothstep(0.45, 0.75, confidence)"]
    W -->|confident| GRID["follow the beat grid<br/>whole-matrix pulse + phrase pattern"]
    W -->|not confident| HITS["follow raw hits directly<br/>so it never pulses on a wrong grid"]
    GRID --> MIX
    HITS --> MIX
    MIX["+ every kick lights the whole matrix<br/>+ strong onsets → white flash<br/>+ hats → sparkles<br/>+ no kick: the leading sound's notes as accents<br/>+ motion: tilt hue, a little glitter"] --> OUT["16-bit frame → limiter → dither → LEDs"]
```

- **Noise gate.** The detector is volume-independent by design, so on steady noise it still
  reports ~6 "hits" a second. The show therefore reacts only when there is something to react to.
  The level floor was added after the first hardware test: a real quiet room (−75 to −80 dBFS) is
  as spiky as music, and the spikiness test alone left the gate open about 95 % of the time. With
  the floor: 3 %.
- **No kick: follow what leads.** While the detector holds the grid (or the show is in a
  breakdown), onsets of whatever is leading (synth notes, vocal syllables, a snare roll) drive the
  light at full strength on top of the held beat, at most one full accent per 0.2 s so a fast
  arpeggio reads as a pulse rather than a flicker. The beat pulse stays at 80 % or more (it was
  cut to 60 % in breakdowns).
- **Decays follow the tempo** (a pulse decays over 0.28 of a beat), so the flash shape suits 90 or 170 BPM.
- **Nothing flashes faster than the beat.** No strobe, on purpose (photosensitivity).

### 4.2 Variety: a director that changes the look every phrase

While the beat is locked, the ripple look is re-rolled every phrase (8 or 16 beats):
- **Pattern:** ring out, ring in, a bar sweeping across, diagonal quadrants trading places, a
  rotating wedge, a plain flash, or "wash" (eight beats of slow colour, as a breather). Every
  pattern keeps a whole-matrix pulse underneath, so the beat reads even from a partial pattern.
- **Palette:** one colour across the matrix (45 %), a smooth gradient (40 %), the hue stepping
  every 4 beats (10 %), two opposite colours alternating (5 %). White accents in all.
- **Half-time:** every other beat only hinted at; more likely on fast tracks, never under 100 BPM.
- **Surprise:** about one phrase in eight, the last beat goes dark and the next one hits harder.
- **Movement is a minor ingredient on purpose:** a deliberate quick shake gives one white blink;
  dance energy adds a little glitter.

Design rules the owner set: uniform colour or gradient most of the time; white blinks are good;
scattered random colours only for big moments; a strong beat pulse; as reactive as possible;
no red blinking outside debug mode.

### 4.3 Breakdowns, hush and the drop

```mermaid
stateDiagram-v2
    [*] --> Music
    Music --> Breakdown: a kick that was there is gone for ~2 s (beat held, lead sound followed)
    Breakdown --> Drop: the kick returns
    Music --> Hush: after ≥ 8 s of music, level falls 18 dB or the gate closes
    Hush --> Return: 0.1 s average ≥ 6 dB over the hush minimum for 0.12 s, near the old level
    Hush --> Music: 4 s of open gate with no clear rise (quiet exit, no blink)
    Hush --> Music: 60 s timeout
    Return --> Drop: white blink now, drop on the next kick
    Drop --> Music: one white flash, colours scramble for half a beat, new phrase
```

- **Hush** is a DJ pulling the music down to talk, or the pause before a drop: the band calms and waits.
- **The drop** is the only place the scattered-colour scramble appears. At most one every 8 s.
- **Phantom-drop fix (2026-12-09).** In a quiet room, fan noise opened the gate for a moment about
  3 % of the time, and each opening during a hush counted as "the music is back": a blink and a
  colour scramble about every 15 s, forever. Now a return needs a real level rise (the rule
  above), a return restarts the 8 s count, and a hush with no clear rise ends quietly.
  `quiet_room_test.py` with a real fan recording from the device mic: 19 phantom returns → 0. A
  real return now blinks 0.14 s after the music is back (was 0.00 s).

## 5. IMU

ICM-42670-P on the dev kit (0x68): accel ±16 g, gyro ±2000 dps, 200 Hz, read in a 100 Hz FreeRTOS
task with bounded I²C timeouts.

- **Tilt** (0.3 s low-pass of gravity) shifts the hue and rolls the orb.
- **Dance energy** (linear acceleration + rotation over ~1 s) adds sparkle.
- **Flick:** three swings of ≥2.5 g inside 0.8 s → one white blink. Chosen from public wrist
  recordings of zumba classes (Berlin & Van Laerhoven, UbiComp 2012; used only to pick the numbers,
  not stored here): the original one-swing-over-1.6 g rule fired 64–74 times a minute of dancing,
  the three-swing rule 2–4 times. `tools/bench/wrist_dance_analysis.py` reproduces it.
- **Shake to wake:** 4 swings more than 0.8 g from 1 g inside 1.2 s.
- **Health:** every configuration write is read back; a failure-rate EMA switches motion effects
  off when reads are unreliable, and the task re-initialises the chip if data turns into the
  "sensor off" pattern.
- **Must-do: disable I3C at start-up.** The ICM-42670-P powers up with I3C enabled and then NACKs or
  garbles about half of plain I²C transfers (back-to-back transfers fail 100 %). `Imu::begin()`
  soft-resets it and clears `I3C_SDR_EN | I3C_DDR_EN` in `INTF_CONFIG1` (0x36: 0x4D → 0x41). After
  that, 0 errors in thousands of reads at 400 kHz. Found because the SHTC3 on the same bus read
  200/200 cleanly while the IMU failed in every power mode.

## 6. Making it fit the ESP32-C3

The C3 is a RISC-V core **without a floating-point unit**. Measured on the dev kit:

| Operation | Cost |
|---|---|
| float multiply | ~1.3 µs |
| `expf` / `log10f` / `sinf` | ~17 / ~24 / ~200 µs |
| int64 multiply | ~0.09 µs |

The first straight port took **19–40 ms per frame against an 8 ms budget**. Now: **~3.1 ms average,
worst frame 7.1–7.6 ms with music**. How:
- Integer / fixed-point maths and lookup tables (twiddles, bit reversal, Hann window, Gaussian, ln,
  exp) in all per-frame and per-pixel code. No transcendental float calls in the loop.
- O(n²) work (autocorrelation) done with FFTs.
- The tempo estimate (two 1024-point FFTs, 12 ms on the C3) overran the frame about six times a
  second (worst frames 16–21 ms). It now runs in four slices on consecutive frames, never in the
  frame that predicts a beat.
- No Adafruit_NeoPixel: it reinstalls the RMT driver on every `show()` (~4 ms). `LedStrip`
  installs once, waits for the previous frame, sends without blocking.
- Anything that can block (I²C) lives in its own task.
- Load shedding: if audio is already queued, the draw is skipped (max 3 in a row), so beat
  tracking never falls behind.

## 7. How the firmware protects itself

- **Current limiter:** every frame's LED current is estimated and scaled to `kLedBudgetMa`.
- **Flash-rate limiter:** at most 3 whole-band flashes in any second (WCAG 2.3.1 counting: a rise and a fall of
  10 % of the brightness step's full white). `power::FlashLimiter` runs on the frame that is sent and only scales
  down. Checked on every look, step and layout, a 10 Hz strobe and 200 random-light runs (`safety_report.py`).
- **Watchdog:** a hung loop resets the chip; a stalled I²S interface is reinstalled.
- **Bad input:** samples are clamped to 24 bits, every time counter in the show is bounded, so a
  glitching mic or a band left on for days can't overflow or freeze anything (checked by the
  torture test under AddressSanitizer / UBSan).
- **Battery** (PCB): below 3.5 V lowest brightness and one red pixel; below 3.3 V for 5 s it powers
  off; it refuses to start below 3.6 V unless charging.
- **Power off** is deep sleep: LEDs blanked, LED rail off and held, mic asleep, IMU in
  accelerometer-only wake-on-motion. With a computer attached it is a dark standby instead, so
  serial and uploads keep working.
- **Shake to wake:** the IMU wakes the ESP on motion; the ESP then wants a real shake within about a
  second, otherwise it sleeps again. On the dev kit the IMU interrupt isn't routed, so it polls
  every 0.5 s instead.
- **Auto-off** after 15 min lying still in a quiet room (never while a computer is attached).
- **Settings** (look, brightness, colour, LED mode, variety) are stored in flash only when changed.

## 8. Tuning the beat detector

**Goal:** parameters that work on the music people actually listen to, *as this mic hears it in a
room*, not on clean studio audio. The key trick: the tuner runs **the exact firmware C++**
(`BeatDetector.cpp` compiled into a shared library), so laptop results transfer to the chip. A
Python prototype matched it with correlation 1.0000.

```mermaid
flowchart LR
    subgraph DATA["data"]
        GT["GTZAN<br/>human beat labels"]
        FMA["FMA small<br/>749 clips: electronic, pop, hip-hop"]
        TCH["Beat This! model<br/>teacher labels<br/>(F 0.986 vs. human)"]
        LS["LibriSpeech<br/>real speech"]
        FMA --> TCH
    end
    GT --> PREP
    TCH --> PREP
    LS --> PREP
    PREP["prep.py: device simulation<br/>speaker EQ, room reverb, crowd noise,<br/>level −55..−12 dBFS, mic noise floor,<br/>24-bit; + a version with someone talking"]
    PREP --> TUNE["tune.py: CMA-ES<br/>calls the firmware detector (beatlib)<br/>on 1,003 training clips per evaluation"]
    TUNE --> BEST["best_params.json"]
    BEST --> FIN{"finish_run.py<br/>fixed acceptance rules<br/>on held-out data"}
    FIN -->|pass| APPLY["write defaults → rerun all tests<br/>→ build → flash"]
    FIN -->|fail| KEEP["keep current parameters"]
```

### 8.1 Data

| Set | Size | Labels |
|---|---|---|
| GTZAN, 30 s clips | dance-relevant genres: disco, pop, hip-hop, reggae, rock, metal, country | Human beat annotations (CPJKU `beat_this_annotations` v1.1) |
| Free Music Archive `fma_small` (CC-licensed) | 749 clips: 500 electronic (house, techno, dubstep, DnB, jungle, chiptune, IDM …), 150 pop, 100 hip-hop | Teacher labels from Beat This! (`final0`, no DBN) |
| LibriSpeech `dev-clean` (CC BY 4.0) | real speech for the "someone talking" version | |

Beat This! scored F = 0.986 against GTZAN's human labels, so its labels on FMA are close to human
quality. 1,734 clips in total; split by a hash of the clip id into **70 % train (1,003) and 30 %
test (432)**. The optimiser never sees the test set.

### 8.2 Device simulation (`prep.py`)

Each clip → mono 16 kHz, then one random but reproducible chain (seeded by the clip id):
speaker / venue EQ (laptop/phone high-pass 30 %, club bass shelf +6–12 dB 45 %, flat 25 %) →
room reverb (RT60 0.2–1.2 s) → crowd noise (SNR 6–25 dB) → level −55 to −12 dBFS → the
ICS-43434's −91 dBFS noise floor → 24-bit quantisation.

The **talking** version adds one real talker close to the mic, from 4 dB louder to 14 dB quieter
than the music, with light reverb; its own random stream, so the plain version stays
byte-identical. Real speech was chosen over a synthetic model after measuring both: the synthetic
speech-band bursts were far harsher than real voices (best-F with a talker as loud as the music
on techno / hip-hop: synthetic 0.47 / 0.40, real speech 0.96 / 0.77, no talker 0.87 / 0.67).

### 8.3 Metrics and objective (`evalset.py`, mir_eval)

- **F-measure** (±70 ms): are the flashes on real beats?
- **AMLt**: continuity, allowing double/half tempo and off-beat: is the tempo right even when the phase isn't?
- **confF**: F of the flashes made with confidence ≥ 0.6. This is what the eye sees, because the
  show follows the grid only when confident.

**Objective J = 0.5·F + 0.2·AMLt + 0.3·confF**, averaged over the plain and talking versions.

### 8.4 Optimiser (`tune.py`)

CMA-ES, population 12, up to 360 evaluations, seed 3, each parameter normalised to [0, 1] within
its range (alpha 0.80–0.97, eta 2–10, tempoCenter 95–150 BPM, tempoWidth 0.3–1.5, tempoDrift
0.01–0.10, wLow / wHigh 0.1–4 with wMid fixed at 1, gateDb 30–70, confTau 3–12, confScale 2–8).
One evaluation runs the detector on every training clip in parallel (~12 s on a 6-core laptop).
To keep each evaluation worth its cost: training uses one start per clip, trains the talking
version only where the talker is ≥8 dB under the music, and stops after 8 generations without
gain. `FIX=name=value` holds a parameter out of the search.

### 8.5 Results

**First tuning (2026-12-08), held-out test set (432 clips):**

| | Hand-set | Tuned |
|---|---|---|
| **Overall F** | 0.643 | **0.683** |
| Objective J | 0.649 | 0.698 |
| Real beats with a confident flash | 56 % | **71 %** |
| FMA electronic | 0.543 | 0.583 |
| FMA pop / hip-hop | 0.645 / 0.582 | 0.690 / 0.629 |
| GTZAN disco / hip-hop / metal / rock | 0.888 / 0.604 / 0.703 / 0.658 | 0.914 / 0.716 / 0.768 / 0.704 |

What it learned: **bass is down-weighted to about a third** (sub-bass, 808 slides and sidechain
pumping blur onset timing; snare/clap is the cleanest timing cue across genres), and slower tempo
changes with a wider tempo prior hold lock better through drops and breakdowns.

**Re-tune with real talking (2026-12-09, run 2): candidate rejected.** 360 evaluations, train J
0.652 → 0.676. `finish_run.py` judged it against rules fixed before the run:

| Held-out test, 4 starts per clip | Current | Candidate | Rule |
|---|---|---|---|
| Talking version J | 0.623 | 0.639 | ≥ +0.010 ✔ |
| Plain version J | 0.698 | 0.694 | ≥ −0.003 ✘ |
| Talker as loud as the music, F | 0.538 | 0.579 | |

| talk_report, best-F mean / worst clip, 8 starts | clean | talk −10 dB | talk 0 dB | talk +6 dB | real mic | plain F clean / real |
|---|---|---|---|---|---|---|
| Current | 0.970 / 0.88 | 0.793 / 0.37 | 0.490 / 0.34 | 0.423 / 0.31 | 0.946 / 0.81 | 0.930 / 0.817 |
| Candidate | 0.976 / 0.81 | 0.880 / 0.31 | 0.662 / 0.34 | 0.495 / 0.35 | 0.995 / 0.97 | 0.839 / 0.840 |

Better with talking and on the real-mic recordings (techno no longer on the off-beat), but its
tempo prior moved to 140 BPM, which brought more double/half-tempo locks (synthetic plain F
0.93 → 0.84).

**Run 3 (2026-12-09): `tempoCenter` fixed at 124, also rejected.** Stopped after 252 evaluations
(no gain for 8 generations), train J 0.652 → 0.671. Held-out: talking J 0.623 → 0.632 (+0.010
needed), plain J 0.698 → 0.693, synthetic worst clip 0.88 → 0.54 (one track lost), real mic
0.946 → 0.994. Fixing the tempo prior did not stop the plain-music loss, so the talking gain seems
to come with it: both runs moved the bass and treble weights up (wLow 0.34 → 0.9, wHigh 0.77 →
2.1–2.4), which suits talking (speech has little bass or treble) and the bass-less laptop-speaker
recordings, but not the full-range synthetic and dataset music. The current parameters stay.

**What failed and why (don't repeat):**
- **Off-beat lock** is the top failure on electronic music (30 of 64 failing electronic clips):
  right tempo, flashing on the off-beat hi-hats/bass of house and techno. Double tempo is next (10 of 64).
- A **kick-anchored phase check** (shift half a beat when the kick energy is stronger between beats)
  helped electronic untuned (0.54 → 0.58) but every threshold lowered J on top of the tuned
  parameters. Removed. A real fix likely needs bar-level structure or a small learned onset model.
- **Re-weighting bands away from speech** helped talking (0.79 → 0.86) but broke some clean tracks
  (worst clip 0.38). Rejected.
- GiantSteps (EDM with human labels) and Ballroom were unavailable (dead audio links).

### 8.6 Re-running it

Use a work directory outside any synced folder (the datasets are ~2.5 GB).

```sh
W=~/glowstick-tuning; mkdir -p $W/data
uv venv $W/venv
uv pip install --python $W/venv/bin/python numpy scipy soundfile mir_eval cma pandas remotezip beat-this
c++ -O2 -std=c++17 -shared -fPIC -Ifirmware/lib/beat firmware/tools/beatlib.cpp firmware/lib/beat/BeatDetector.cpp -o $W/beatlib.so
```

Data under `$W/data`: `gtzan/genres/<genre>/*.wav` (Hugging Face `marsyas/gtzan`),
`ann/beat_this_annotations-1.1/gtzan/annotations/beats/*.beats` (CPJKU release),
`fma/fma_metadata/`, and LibriSpeech `dev-clean` for the talking version.

```sh
P=$W/venv/bin/python; T=firmware/tools/tuning
$P $T/fma_fetch.py $W/data/fma                                        # pick 750 clips, fetch only those
$P $T/teacher.py $W/data/teacher_fma $W/data/fma/audio/*.mp3          # Beat This! labels (GPU helps: 3.5 min on an RTX 3060)
$P $T/prep.py list.tsv $W/data/prep $W/data/LibriSpeech/dev-clean     # device simulation, .dev + .talk
BEATLIB=$W/beatlib.so $P $T/tune.py $W 360                            # CMA-ES → $W/best_params.json
BEATLIB=$W/beatlib.so $P $T/tune.py $W report $W/best_params.json     # score any parameter set on the test split
python $T/finish_run.py $W                                            # unattended: judge, apply, test, flash, silent check
```

After accepting new values, copy them into `beat::Params` (`lib/beat/BeatDetector.h`), `DEFAULT`
in `evalset.py` and `DEFAULT` in `tools/sim/beat_report.py` (`finish_run.py` does all three).
Real-venue recordings (`tools/capture.py`, labelled with `teacher.py`) are the most valuable data to add.

## 9. Simulation and tests without hardware

**One command runs everything** (added 2026-12-10):

```sh
cd firmware/tools/sim
pip install -r requirements.txt
make test        # builds the host libraries, then runs every check in gates.py (~1 min)
make check       # the same plus the sanitizer torture test (~3 min): what CI runs
```

`gates.py` turns the reports below into pass / fail checks with fixed thresholds, and exits non-zero
if any fails. Three kinds: **gate** (must pass), **known-fail** (a known problem being fixed: shown,
does not fail the run; when it starts passing it says XPASS and becomes a gate) and **info**. Groups:

| Group | What it checks |
|---|---|
| setup | the detector settings are the same in `BeatDetector.h`, `beat_report.py` and `tools/tuning/evalset.py` |
| safety | on every frame of every look at every brightness, 5x5 and 8x8: LED current within budget (also at 100 % brightness, so the limiter is exercised), no pixel above its brightness ceiling, whole-matrix flashes per second (`safety_report.py`) |
| detector | beat F over 8 start moments (synthetic and real mic), kickless sections |
| show | visible jump on the beat, beat/gap brightness, kick contrast on and between beats (`punch_report.py`), noise gate, battery hours |
| programs | `quiet_room_test`, `shake_test` |

Known failing on 2026-12-10: the off-beat lock on real-mic techno, and kicks between beats looking weak
(worst clip 1.8x contrast against a 3x target). Checked that the gates bite: removing the current
limiter fails the LED-current gate (197 % of budget), and breaking the tempo prior fails 12 gates.

The individual reports still run on their own, as before:

The same source files compile into small host programs, so the show, the limiter and the detector
can be tested on a laptop with no mic or board.

```mermaid
flowchart LR
    SRC["firmware sources<br/>BeatDetector.cpp, Show.cpp, Power.h"] --> BL["beatlib (.so/.dll)"]
    SRC --> SL["showlib (.so/.dll)"]
    SRC --> MO["moments_test"]
    SRC --> TO["torture_test<br/>ASan + UBSan"]
    SYN["synth.py<br/>17 venue clips, exact beat times"] --> R1
    CAP["captures/<br/>real device-mic recordings"] --> R1
    BL --> R1["robust_report.py<br/>F from 8 start moments per clip"]
    BL --> R2["talk_report.py<br/>clean / talking / real mic"]
    SL --> R3["react_report.py<br/>how reactive it looks"]
    SL --> R4["show_report.py<br/>current, battery, gate, GIFs"]
    MO --> R5["quiet_room_test.py<br/>hush / return / drop vs. real fan noise"]
```

```sh
cd firmware/tools/sim
c++ -O2 -std=c++17 -shared -fPIC -I../../lib/beat ../beatlib.cpp ../../lib/beat/BeatDetector.cpp -o /tmp/beatlib.so
c++ -O2 -std=c++17 -shared -fPIC -I../../lib/beat -I../../src showlib.cpp ../../src/Show.cpp ../../lib/beat/BeatDetector.cpp -o /tmp/showlib.so
python3 robust_report.py /tmp/beatlib.so 8 -v                       # synthetic set, 8 start moments per clip
python3 robust_report.py /tmp/beatlib.so 8 -v ../captures/realmic-2026-12-09-laptop-speaker
python3 talk_report.py /tmp/beatlib.so [params.json ...]            # clean / talking / real-mic for parameter sets
python3 react_report.py /tmp/showlib.so                             # beats with a visible jump, with talking added
python3 show_report.py /tmp/showlib.so [gate | gif ../../docs]      # current + battery / noise gate / previews
python3 guide_visuals.py /tmp/showlib.so /tmp/guide                   # 8x8 look animations (not in the repo)
c++ -O2 -std=c++17 -I../../lib/beat -I../../src moments_test.cpp ../../src/Show.cpp ../../lib/beat/BeatDetector.cpp -o /tmp/moments
python3 quiet_room_test.py /tmp/moments                             # no phantom drops in a quiet room
python3 kickless_test.py /tmp/beatlib.so /tmp/showlib.so [SPEECH_DIR] # beat held through vocal / synth / build-up sections
c++ -O1 -g -std=c++17 -fsanitize=address,undefined -fno-sanitize=shift-base -fno-sanitize-recover=all \
    -I../../lib/beat -I../../src torture_test.cpp ../../src/Show.cpp ../../lib/beat/BeatDetector.cpp -o /tmp/torture && /tmp/torture
c++ -O2 -std=c++17 -I../../src shake_test.cpp -o /tmp/shake_test && /tmp/shake_test
```

On Windows (llvm-mingw clang) build the libraries as `.dll` with `-shared -static` instead of `-fPIC`.

- **`synth.py`** builds house / techno / DnB / hip-hop / trap / dubstep / pop from drum and synth
  models, then adds PA bass boost, reverb, crowd noise, level, mic noise and clipping. Beat times
  are exact, so no labelling is needed. Much easier than real music: a regression check, not a tuning target.
- **`robust_report.py` is the number to trust.** The result depends on the instant the detector
  starts listening (where the 128 ms tempo updates fall against the music): the same clip can
  score 0.97 from one start and 0.64 from another. One run per clip partly measures luck.
- **Real-mic recordings** (`tools/captures/realmic-2026-12-09-laptop-speaker/`): 8 of the
  synthetic tracks played quietly through a laptop speaker (−57 to −64 dBFS at the mic) and
  recorded with the device mic (`r`), 24-bit mono 16 kHz, 30 s, each with a `.beats.txt` of true
  beat times aligned by envelope correlation (good to ~10 ms; possibly off by whole beats, which
  doesn't affect the score). A laptop speaker has almost nothing below 150 Hz, so the kick is
  mostly missing: a worst case for anything relying on the kick.
- **`quietroom-2026-12-09-laptop-fan/fan_noise_1.wav`**: a real fan recorded with the device mic
  (−57 dBFS), used by `quiet_room_test.py` in 11 scenarios (fan only, music then a gap, music at fan
  level, DJ cut, clicks, long silences, steady house).
- **`torture_test.cpp`**: silence, DC, full-scale square, clipping noise, 2 s level jumps, 32-bit
  garbage and a 3-hour run through the detector; random and extreme frames through every look on
  5×5, 8×8, 12×12, 16×1 and 1×1 layouts. Passes clean.

## 10. Performance summary

| What | Result | Measured with |
|---|---|---|
| CPU per 8 ms frame on the C3 | ~3.1 ms average, worst 7.1–7.6 ms with music | serial `s` |
| Beat F, held-out real music (432 clips) | 0.683; 71 % of beats get a confident flash | `tune.py report` |
| Beat F, synthetic set, 8 starts | mean 0.93 (0.97 allowing double/half); 5 of 17 clips have a bad start, all off-beat phase | `robust_report.py` |
| Beat F, real device-mic recordings | house and hip-hop 0.96–1.00 from every start; techno off-beat from half the starts; DnB ~0.8 | `robust_report.py` |
| Reactiveness, music alone / talker 10 dB under / equal / 6 dB over (synthetic talk, a worst case) | 98 / 84 / 74 / 64 % of beats with a visible jump; beat vs. gap brightness 7.0× / 4.4× / 3.7× / 2.6× | `react_report.py` |
| Light timing | peaks ~12 ms after the true beat | `react_report.py` |
| Noise gate (simulated) | reacting 99–100 % on all 17 music clips, 0–1 % on hiss / rumble / fan, 10 % on talking alone | `show_report.py gate` |
| Noise gate (breadboard, real quiet room) | open 3 % of the time (95 % before the level floor) | serial `s` |
| Phantom drops in a quiet room | 19 → 0 | `quiet_room_test.py` |
| Beat kept through kickless sections (vocals / chords / hats / build-up) | 91 / 74 / 100 / 95 % of beats on the beat (was 56 / 59 / 91 / 97) | `kickless_test.py` |
| Robustness | no sanitizer errors on garbage input, a 3-hour run, 5 layouts | `torture_test.cpp` |
| Battery, 8×8 ripple at 8 % | ~4.2 h on 400 mAh (simulated) | `show_report.py` |

**On the breadboard with a camera** (2026-12-09, synthetic tracks from a laptop speaker, the board
in a box in front of a webcam):

| Music level at the mic | Track | Tempo locked | Time to lock | Gate open | Light pulse on camera |
|---|---|---|---|---|---|
| ~−55 dBFS (same as the laptop fan) | house 124 | 124.1 | ~8 s | 87 % | 122.9 BPM |
| | hip-hop 90 | 90.0 | ~8 s | 90 % | 90.4 BPM |
| | pop 100 | 100.0 | ~4 s | 94 % | 99.9 BPM |
| | techno 135 | 135 | ~18 s | 12 % | none (no kick from a laptop speaker) |
| ~−46 dBFS (10–20 dB over the fan) | five tracks incl. techno, and two with a real talker as loud as the music | all correct | **0.3–2.7 s** | 95 % | at the right tempo |

So slow locks at very low level are a level artefact: any party is 30 dB louder than the first row.

## 11. Status, known weaknesses, next steps

**Proven on the breadboard:** boot, IMU self-test, all serial commands, standby and wake by serial,
quiet-room gate, tempo lock from a speaker, light pulse at the right tempo on camera, onboard
status LEDs, frame budget.

**Not yet verified on hardware:** the phantom-drop fix and the flywheel with music playing (both flashed, simulated);
buttons, shake-to-wake, real deep sleep, auto-off, and the three-swing flick by hand (deferred:
sound comes first, buttons are expected to be easy); battery code (needs the PCB).

**Known weaknesses, measured:**
- **Off-beat lock on techno** from about half of the start moments (right tempo, wrong phase).
- **Talking near the mic:** with real speech as loud as the music, F 0.70 → 0.53 on the dataset;
  little effect 8 dB or more under.
- The flywheel holds whatever grid it had, so an off-beat lock before a breakdown stays off-beat
  through it (synthetic breakdown clip: 2 of 8 starts; before, the breakdown's chords sometimes
  knocked it back onto the beat).
- The real-mic test set covers 8 of 17 tracks, from a speaker with no bass.

**Next steps, most valuable first:**
1. On the board with music: confirm the phantom-drop fix and the flywheel (a track with a vocal
   or synth section and no kick; the stats should keep the BPM and the light keep pulsing).
2. Re-record the test set through a speaker with real bass, then work on the off-beat problem.
3. Group beat sync over ESP-NOW (the roadmap). Needs a second dev kit.
4. PCB: run ERC in KiCad 10, confirm BoM numbers, bench-test the LEDs below 3.7 V, write the LSM6DS3TR-C driver, route.

**PCB bring-up order:** before the cell, 3V3 present and LED rail at 0 V → flash `-e pcb_v4`,
`i` shows the pin map and battery voltage (fix `kVbatDivider` against a multimeter) → penlight
white: measure rail current against the `leds est.` stats line, correct `kLedMaPerChannel` → orb:
the ball should roll downhill, else `kImuQuarterTurns` → power off: log says
`shake-to-wake armed`, measure the off current, rail at 0 V, shake to wake → run from the cell
until it shuts itself off → known track with `d`: top row flashes on the beat.

## 12. Development setup

| Need | For | Install |
|---|---|---|
| PlatformIO Core 6.x | build and flash | `pip install platformio`, `brew install platformio`, or `uv tool install platformio` |
| ESP32 platform | same | downloaded by the first `pio run` (~1 GB) |
| C++17 compiler | host tests | macOS: Xcode CLT. Windows: `winget install MartinStorsjo.LLVM-MinGW.UCRT` (clang with ASan/UBSan) |
| Python 3.9+ with `numpy scipy pillow pyserial` | reports and bench scripts | `python3 -m venv ~/glowstick-venv && ~/glowstick-venv/bin/pip install numpy scipy pillow pyserial` |
| Tuning extras | section 8 | `soundfile mir_eval cma pandas remotezip beat-this`, PyTorch (CUDA build if you have an NVIDIA GPU) |

Notes:
- The board has built-in USB serial/JTAG, no driver needed: `/dev/cu.usbmodem*` on a Mac, a COM port on Windows.
- On Windows run `pio` from Git Bash (`platformio.ini` uses `$HOME`). For the torture test copy
  `libclang_rt.asan_dynamic-x86_64.dll` from the toolchain next to the executable.
- Open the serial port without toggling DTR/RTS (`tools/capture.py` does this), or the board resets.
- Bench scripts in `tools/bench/`: `ser.py` (log serial, send commands at set times),
  `play.py` (play a WAV while logging the detector; volume capped), `rec.py` (play every synthetic
  track and record it with the device mic), `gen.py` (write test tracks), `sheet.py` (contact sheet
  of the show), `wexp.py` (compare band weights), `wrist_dance_analysis.py` (the flick analysis).

## 13. Sources and credits

- GTZAN: https://huggingface.co/datasets/marsyas/gtzan · beat annotations: https://github.com/CPJKU/beat_this_annotations
- Beat This!: https://github.com/CPJKU/beat_this
- Free Music Archive: https://github.com/mdeff/fma · LibriSpeech: https://www.openslr.org/12 (CC BY 4.0)
- Wrist dance recordings: Berlin & Van Laerhoven, *Detecting Leisure Activities with Dense Motif
  Discovery*, UbiComp 2012 (scientific, non-commercial use with credit; not stored here).
- Methods: SuperFlux (Böck & Widmer, DAFx 2013); BTrack (Stark et al.) and Ellis 2007
  dynamic-programming beat tracking; mir_eval (Raffel et al., ISMIR 2014); CMA-ES (Hansen).
- KiCad official libraries 7.0.11 (CC-BY-SA 4.0 with the library exception); ESP32-C3-MINI-1
  footprint and 3D model from Espressif `kicad-libraries` (CC-BY-SA 4.0); ICM-42670-P symbol,
  footprint and model from Espressif `esp-rust-board` (CERN-OHL).

## Licence

Copyright (C) 2026 Weymen Koo. The firmware and its tools are licensed under the GNU General Public License v3.0 ([LICENSE](../LICENSE)).
