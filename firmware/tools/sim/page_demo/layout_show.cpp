// README simulation: the firmware's own BeatDetector + Show + current limiter + dither + flash limiter,
// unmodified, on the RevA LED positions (hardware/RevA/Docs/led_map_RevA.csv, chain order). RevA has no IMU.
#include <cmath>
#include <cstring>
#include "BeatDetector.h"
#include "Power.h"
#include "Show.h"
extern "C" int run_layout(const int32_t *x, int n, const float *lx, const float *ly, int N, int mode, float bright,
                          float budgetMa, float maPerCh, float idleMa, uint8_t *frames) {
  static beat::BeatDetector *det = nullptr; delete det; det = new beat::BeatDetector(beat::Params());
  static Show show; show = Show();
  static PixelPos layout[144];
  for (int i = 0; i < N; i++) layout[i] = {lx[i], ly[i]};
  show.begin(layout, N, 0, 0); show.setMode(mode); show.setVariety(true);
  beat::Frame f; static RGB16 px[144]; static RGB8 out[144];
  power::FlashLimiter fl;
  int fr = 0;
  for (int i = 0; i + beat::kHop <= n; i += beat::kHop, fr++) {
    det->process(&x[i], f);
    Motion m;  // healthy = false: no motion sensor on RevA
    show.motion(m); show.update(f, 1.0f / beat::kFps);
    show.render(px, bright);
    power::limit(px, N, budgetMa, maPerCh, idleMa);
    power::dither(px, out, N, (uint32_t)fr, 2);
    fl.apply(out, N, bright, (uint32_t)(fr * 1000.0f / beat::kFps));
    memcpy(frames + (size_t)fr * N * 3, out, N * 3);
  }
  return fr;
}
