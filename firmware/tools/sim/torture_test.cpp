// Torture test for the detector and the light show, built with the address and
// undefined-behaviour sanitizers: hostile audio (silence, DC, full-scale square, clipping
// noise, level jumps, a 3-hour run) and hostile detector frames (random and extreme values)
// through every look and several layouts. Fails loudly on any out-of-bounds access, integer
// overflow, NaN, or pixel brighter than the brightness it was asked for.
// Build + run:
// (shift-base is excluded: the FFT shifts negative numbers left, which every compiler in use
// defines as multiply-by-two and C++20 makes official; real overflow is still caught.)
//   c++ -O1 -g -std=c++17 -fsanitize=address,undefined -fno-sanitize=shift-base -fno-sanitize-recover=all -I../../lib/beat -I../../src \
//       torture_test.cpp ../../src/Show.cpp ../../lib/beat/BeatDetector.cpp -o /tmp/torture && /tmp/torture
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include "BeatDetector.h"
#include "Power.h"
#include "Show.h"

static uint32_t rs = 1;
static uint32_t rnd() { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs; }
static float rf() { return (rnd() & 0xFFFFFF) / 16777216.0f; }
static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { if (fails++ < 20) { printf("FAIL: " __VA_ARGS__); printf("\n"); } } } while (0)

static void checkFrame(const beat::Frame &f, const char *what) {
  CHECK(std::isfinite(f.onset) && std::isfinite(f.bpm) && std::isfinite(f.confidence) && std::isfinite(f.periodFrames) &&
        std::isfinite(f.beatPhase) && std::isfinite(f.onsetNorm), "%s: non-finite detector output", what);
  CHECK(f.bpm > 40 && f.bpm < 260, "%s: bpm %f", what, f.bpm);
  CHECK(f.confidence >= 0 && f.confidence <= 1.0001f, "%s: confidence %f", what, f.confidence);
}

static void checkPixels(const RGB16 *px, int n, float bright, const char *what) {
  const uint32_t top = (uint32_t)(bright * 255.0f * 256.0f + 1.5f);
  for (int i = 0; i < n; i++)
    CHECK(px[i].r <= top && px[i].g <= top && px[i].b <= top, "%s: pixel %d = %u %u %u above %u", what, i, px[i].r, px[i].g, px[i].b, top);
}

// Audio generators: fill one hop.
typedef void (*Gen)(int32_t *x, long hop);
static void gSilence(int32_t *x, long) { for (int i = 0; i < beat::kHop; i++) x[i] = 0; }
static void gDc(int32_t *x, long) { for (int i = 0; i < beat::kHop; i++) x[i] = 8388607; }
static void gNegDc(int32_t *x, long) { for (int i = 0; i < beat::kHop; i++) x[i] = -8388608; }
static void gSquare(int32_t *x, long h) { for (int i = 0; i < beat::kHop; i++) x[i] = ((h * beat::kHop + i) / 40) & 1 ? 8388607 : -8388608; }
static void gNoiseFull(int32_t *x, long) { for (int i = 0; i < beat::kHop; i++) x[i] = (int32_t)(rnd() >> 8) - 8388608; }
static void gNoiseTiny(int32_t *x, long) { for (int i = 0; i < beat::kHop; i++) x[i] = (int32_t)(rnd() & 7) - 4; }
static void gClicks(int32_t *x, long h) { for (int i = 0; i < beat::kHop; i++) x[i] = (h % 61 == 0 && i < 8) ? 8388607 : (int32_t)(rnd() & 63) - 32; }
static void gJumps(int32_t *x, long h) {  // silence <-> full-scale noise every 2 s
  if ((h / 250) & 1) gNoiseFull(x, h); else gSilence(x, h);
}
static void gOutOfRange(int32_t *x, long) { for (int i = 0; i < beat::kHop; i++) x[i] = (int32_t)rnd(); }  // not 24-bit: a broken mic

static void runAudio(const char *name, Gen g, long hops, int W, int H, int mode) {
  beat::BeatDetector *det = new beat::BeatDetector();
  Show show;
  std::vector<PixelPos> lay(W * H);
  for (int i = 0; i < W * H; i++) lay[i] = {(float)(i % W), (float)(i / W)};
  show.begin(lay.data(), W * H, W, H);
  show.setMode(mode);
  show.seed(rnd());
  std::vector<RGB16> px(W * H);
  std::vector<RGB8> out(W * H);
  int32_t x[beat::kHop];
  beat::Frame f;
  for (long h = 0; h < hops; h++) {
    g(x, h);
    det->process(x, f);
    checkFrame(f, name);
    Motion m;
    m.healthy = (h / 500) % 5 != 4;
    m.energy = rf(); m.tiltX = 2 * rf() - 1; m.tiltY = 2 * rf() - 1; m.flick = rnd() % 400 == 0;
    show.motion(m);
    show.update(f, 1.0f / beat::kFps);
    float bright = (h / 700) % 3 == 0 ? 0.03f : ((h / 700) % 3 == 1 ? 0.2f : 1.0f);
    if (h % 3000 < 300) show.renderDebug(px.data(), f, bright); else show.render(px.data(), bright);
    if (h % 3000 >= 300) checkPixels(px.data(), W * H, bright, name);
    float ma = power::limit(px.data(), W * H, 300.0f, 5.0f, 0.35f);
    CHECK(std::isfinite(ma) && ma <= 300.5f, "%s: limiter let %f mA through", name, ma);
    power::dither(px.data(), out.data(), W * H, (uint32_t)h, 2);
    if (h % 2500 == 0) show.setMode(show.mode() + 1);
  }
  delete det;
}

// Hostile detector frames straight into the show.
static void runFrames(int W, int H, bool variety) {
  Show show;
  std::vector<PixelPos> lay(W * H);
  for (int i = 0; i < W * H; i++) lay[i] = {(float)(i % W), (float)(i / W)};
  show.begin(lay.data(), W * H, W, H);
  show.setVariety(variety);
  std::vector<RGB16> px(W * H);
  int seen[Show::kNumPatterns] = {};
  for (long h = 0; h < 400000; h++) {
    beat::Frame f;
    int kind = (h / 20000) % 4;
    f.onset = kind == 3 ? 1e6f * rf() : 3 * rf();
    f.isOnset = rnd() % 9 == 0; f.lowHit = rnd() % (kind == 1 ? 2000 : 30) == 0; f.midHit = rnd() % 20 == 0; f.highHit = rnd() % 11 == 0;
    f.onsetNorm = kind == 3 ? 1e9f * rf() : 4 * rf();
    f.periodFrames = kind == 2 ? (rnd() & 1 ? 37.0f : 136.0f) : 37 + 99 * rf();
    f.beat = h % (long)f.periodFrames == 0 || rnd() % 97 == 0;
    f.confidence = kind == 0 ? rf() : 1.0f;
    f.levelDb = kind == 3 ? -180.0f + 190.0f * rf() : -30.0f;
    f.beatPhase = 2 * rf();
    Motion m; m.healthy = true; m.energy = rf(); m.tiltX = 4 * rf() - 2; m.tiltY = 4 * rf() - 2; m.flick = rnd() % 300 == 0;
    show.motion(m);
    show.update(f, 1.0f / beat::kFps);
    for (int mode = 0; mode < Show::kNumModes; mode++) {
      if (h % 7 == 0) show.setMode(mode);
      show.render(px.data(), 1.0f);
      checkPixels(px.data(), W * H, 1.0f, "frames");
    }
    show.setMode(Show::kRipple);
    seen[show.pattern()]++;
  }
  if (variety) {
    printf("  %dx%d patterns used:", W, H);
    for (int p = 0; p < Show::kNumPatterns; p++) {
      printf(" %s %.0f%%", Show::patternName(p), 100.0 * seen[p] / 400000);
      CHECK(seen[p] > 0, "pattern %s never chosen", Show::patternName(p));
    }
    printf("\n");
  }
}

int main() {
  struct { const char *n; Gen g; } gens[] = {{"silence", gSilence}, {"dc", gDc}, {"negative dc", gNegDc}, {"square", gSquare},
      {"full-scale noise", gNoiseFull}, {"tiny noise", gNoiseTiny}, {"clicks", gClicks}, {"level jumps", gJumps}, {"32-bit garbage", gOutOfRange}};
  int layouts[][2] = {{5, 5}, {8, 8}, {12, 12}, {16, 1}, {1, 1}};
  for (auto &g : gens)
    for (auto &l : layouts) runAudio(g.n, g.g, 20000, l[0], l[1], (int)(rnd() % Show::kNumModes));
  printf("  hostile audio: %zu inputs x %zu layouts ok\n", sizeof gens / sizeof gens[0], sizeof layouts / sizeof layouts[0]);
  runAudio("3 hours of clicks", gClicks, 3L * 3600 * 125, 5, 5, 0);
  printf("  3-hour run ok\n");
  for (auto &l : layouts) { runFrames(l[0], l[1], true); runFrames(l[0], l[1], false); }
  printf(fails ? "FAILED: %d checks\n" : "ALL PASSED%.0d\n", fails);
  return fails ? 1 : 0;
}
