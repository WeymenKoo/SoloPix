// Runs the firmware's detector + light show + current limiter on a clip, on a computer.
// Same source files as the device, so what this draws and the current it predicts are
// what the hardware will do. Used by show_report.py.
// Build: c++ -O2 -std=c++17 -shared -fPIC -I../../lib/beat -I../../src showlib.cpp ../../src/Show.cpp ../../lib/beat/BeatDetector.cpp -o /tmp/showlib.so
#include <cmath>
#include <cstring>
#include "BeatDetector.h"
#include "LayoutRevA.h"
#include "Power.h"
#include "Show.h"

extern "C" {

// Options for the next run_show() calls (react_report.py): variety on/off, and the show's random seed.
static int gVariety = 1;
static uint32_t gSeed = 0x12345678;
void set_show_options(int variety, uint32_t seed) { gVariety = variety; gSeed = seed; }
// Detector flywheel settings (kickless_test.py); negative = keep the default.
static float gFlyDropDb = -1, gFlyHold = -1;
void set_flywheel(float dropDb, float hold) { gFlyDropDb = dropDb; gFlyHold = hold; }

// frames: optional, nFrames*W*H*3 bytes (what is sent to the LEDs: limited, dithered, 8-bit). maRaw/maOut: optional, per frame.
// Motion is synthetic: slow wrist tilt, dance energy `energy`, and a flick every flickEvery seconds (0 = never).
int run_show(const int32_t *x, int n, int W, int H, int mode, float bright, float budgetMa, float maPerCh,
             float idleMa, float energy, float flickEvery, int ditherBits, uint8_t *frames, float *maRaw, float *maOut, uint8_t *listening) {
  static beat::BeatDetector *det = nullptr;
  delete det;
  beat::Params bp;
  if (gFlyDropDb >= 0) bp.flyDropDb = gFlyDropDb;
  if (gFlyHold >= 0) bp.flyHold = gFlyHold;
  det = new beat::BeatDetector(bp);
  static Show show;
  show = Show();
  const int N = W * H;
  static PixelPos layout[144];
  for (int i = 0; i < N; i++) layout[i] = {(float)(i % W), (float)(i / W)};
  if (W == kRevALeds && H == 1)  // 16x1 means the RevA board: its real LED positions
    for (int i = 0; i < N; i++) layout[i] = {kRevAXY[i][0], kRevAXY[i][1]};
  show.begin(layout, N, W, H);
  show.setMode(mode);
  show.setVariety(gVariety != 0);
  show.seed(gSeed);
  beat::Frame f;
  static RGB16 px[144];
  static RGB8 out[144];
  power::FlashLimiter flashLimit;
  int fr = 0;
  float nextFlick = flickEvery;
  for (int i = 0; i + beat::kHop <= n; i += beat::kHop, fr++) {
    det->process(&x[i], f);
    float t = fr / beat::kFps;
    Motion m;
    m.healthy = true;
    m.energy = energy;
    m.tiltX = 0.5f * sinf(t * 1.1f);
    m.tiltY = 0.5f * cosf(t * 0.7f);
    if (flickEvery > 0 && t >= nextFlick) { m.flick = true; nextFlick += flickEvery; }
    show.motion(m);
    show.update(f, 1.0f / beat::kFps);
    if (listening) listening[fr] = show.listening();  // optional, per frame: is the "something to react to" gate open
    show.render(px, bright);
    if (maRaw) maRaw[fr] = power::estimateMa(px, N, maPerCh, idleMa);
    float ma = power::limit(px, N, budgetMa, maPerCh, idleMa);
    if (maOut) maOut[fr] = ma;
    power::dither(px, out, N, (uint32_t)fr, ditherBits);
    flashLimit.apply(out, N, bright, (uint32_t)(fr * 1000.0f / beat::kFps));
    if (frames) memcpy(frames + (size_t)fr * N * 3, out, N * 3);
  }
  return fr;
}

// Pushes raw 16-bit frames (nFrames x N x 3) through dither and the flash limiter, the way
// main.cpp sends them, for the strobe and random-light checks in safety_report.py.
int flash_limit_run(const uint16_t *in, int nFrames, int N, float bright, uint8_t *out) {
  power::FlashLimiter fl;
  static RGB16 px[144];
  static RGB8 o[144];
  if (N > 144) return 0;
  for (int fr = 0; fr < nFrames; fr++) {
    memcpy(px, in + (size_t)fr * N * 3, N * sizeof(RGB16));
    power::dither(px, o, N, (uint32_t)fr, 2);
    fl.apply(o, N, bright, (uint32_t)(fr * 1000.0f / beat::kFps));
    memcpy(out + (size_t)fr * N * 3, o, N * 3);
  }
  return nFrames;
}
}
