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

// Flash-rate limiter: product safety line, at most 3 whole-band flashes in any 1 s window.
// Counted the way WCAG 2.3.1 counts general flashes: a flash is a rise and a fall in the frame's
// average luminance (Rec. 709 weights) of at least 10 % of the current brightness step's full white.
// It runs on the 8-bit frame that is actually sent (after limit() and dither()) and uses exactly the
// rule tools/sim/safety_report.py measures with, so what it counts is what the check counts.
// It only ever scales a frame DOWN, so it cannot raise LED current or exceed a brightness ceiling.
// Once 5 reversals have happened in the last second, a further rise is held to 7 % above the low,
// under the 10 % that would count, so at most 6 reversals = 3 flashes fit in any second.
// Checked by tools/sim (every look, step and layout, a 10 Hz strobe, random light) via gates.py.
class FlashLimiter {
 public:
  static constexpr float kThreshold = 0.10f;  // a reversal this big (fraction of step full white) counts
  static constexpr float kGuard = 0.07f;      // a blocked rise is held this far above the low
  static constexpr uint32_t kWindowMs = 1000;
  static constexpr int kMaxReversals = 6;     // 3 flashes

  // bright: the step's ceiling (0..1, as passed to Show::render). nowMs: when this frame is shown.
  void apply(RGB8 *px, int n, float bright, uint32_t nowMs) {
    if (n <= 0 || bright <= 0.0f) return;
    while (count_ > 0 && nowMs - times_[head_] >= kWindowMs) { head_ = (head_ + 1) % kMaxReversals; count_--; }
    float y = luma(px, n, bright);
    if (!started_) { hi_ = lo_ = y; started_ = true; }
    if (dir_ <= 0 && y - lo_ >= kGuard && count_ >= kMaxReversals - 1) {
      float k = (lo_ + kGuard) / y;  // < 1: scale down only, rounding down
      uint32_t q = (uint32_t)(k * 256.0f);
      for (int i = 0; i < n; i++) {
        px[i].r = (uint8_t)((px[i].r * q) >> 8);
        px[i].g = (uint8_t)((px[i].g * q) >> 8);
        px[i].b = (uint8_t)((px[i].b * q) >> 8);
      }
      y = luma(px, n, bright);
    }
    // Track reversals of what is shown: same rule as safety_report.transitions().
    if (y > hi_) hi_ = y;
    if (y < lo_) lo_ = y;
    if (dir_ >= 0 && hi_ - y >= kThreshold) { push(nowMs); dir_ = -1; lo_ = y; }
    else if (dir_ <= 0 && y - lo_ >= kThreshold) { push(nowMs); dir_ = 1; hi_ = y; }
  }
  int reversalsInWindow() const { return count_; }

 private:
  static float luma(const RGB8 *px, int n, float bright) {
    float sum = 0;
    for (int i = 0; i < n; i++) sum += 0.2126f * px[i].r + 0.7152f * px[i].g + 0.0722f * px[i].b;
    return sum / (n * bright * 255.0f);
  }
  void push(uint32_t t) {
    if (count_ == kMaxReversals) { head_ = (head_ + 1) % kMaxReversals; count_--; }  // keeps the ring safe
    times_[(head_ + count_) % kMaxReversals] = t;
    count_++;
  }
  uint32_t times_[kMaxReversals] = {};
  int head_ = 0, count_ = 0, dir_ = 0;
  float hi_ = 0, lo_ = 0;
  bool started_ = false;
};

}  // namespace power
