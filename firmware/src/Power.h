// LED current estimate + limiter, and the dither that turns the show's 16-bit frames into
// the 8-bit values the LEDs take. Header-only and platform-free so the host simulator
// (tools/sim) uses the identical code to predict battery life.
#pragma once
#include <stdint.h>
#include "Show.h"

namespace power {

// Estimated LED rail current for one frame, mA. WS2812-type LEDs are constant-current
// PWM: current is proportional to the PWM value on each colour, plus a small
// quiescent draw per pixel.
inline float estimateMa(const RGB16 *px, int n, float maPerChannel, float idleMa) {
  uint32_t sum = 0;
  for (int i = 0; i < n; i++) sum += px[i].r + px[i].g + px[i].b;
  return sum * (maPerChannel / (255.0f * 256.0f)) + n * idleMa;
}

// Scales the whole frame down if it would exceed budgetMa. Returns the current after limiting.
inline float limit(RGB16 *px, int n, float budgetMa, float maPerChannel, float idleMa) {
  float ma = estimateMa(px, n, maPerChannel, idleMa);
  if (ma <= budgetMa) return ma;
  float idle = n * idleMa;
  float k = (budgetMa - idle) / (ma - idle);
  if (k < 0) k = 0;
  uint32_t q = (uint32_t)(k * 256.0f);
  for (int i = 0; i < n; i++) {
    px[i].r = (uint16_t)((px[i].r * q) >> 8);
    px[i].g = (uint16_t)((px[i].g * q) >> 8);
    px[i].b = (uint16_t)((px[i].b * q) >> 8);
  }
  return estimateMa(px, n, maPerChannel, idleMa);
}

// 16-bit -> 8-bit with temporal dithering: a value between two PWM steps is shown as a mix
// of both over 2^bits frames. Each pixel runs the pattern at a different phase, so the
// matrix as a whole never flickers in step. `frame` must increase by 1 per frame sent.
inline void dither(const RGB16 *in, RGB8 *out, int n, uint32_t frame, int bits) {
  static const uint8_t order[4] = {0, 2, 1, 3};
  for (int i = 0; i < n; i++) {
    uint32_t thr = 128;  // bits == 0: plain rounding
    if (bits == 1) thr = ((frame + i) & 1) ? 192 : 64;
    else if (bits >= 2) thr = order[(frame + ((i * 2654435761u) >> 30)) & 3] * 64 + 32;
    uint32_t r = (in[i].r + thr) >> 8, g = (in[i].g + thr) >> 8, b = (in[i].b + thr) >> 8;
    out[i].r = r > 255 ? 255 : (uint8_t)r;
    out[i].g = g > 255 ? 255 : (uint8_t)g;
    out[i].b = b > 255 ? 255 : (uint8_t)b;
  }
}

}  // namespace power
