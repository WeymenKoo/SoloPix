// Checks the shake-to-wake logic against synthetic wrist motion, using the firmware's own
// ShakeDetector (src/Imu.h) and the same wake-on-motion rule the IMU chip applies while
// the band is off (any axis changing by more than the threshold between two 25 Hz samples).
// Build + run: c++ -O2 -std=c++17 -I../../src shake_test.cpp -o /tmp/shake_test && /tmp/shake_test
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include "Imu.h"

struct Case {
  const char *name;
  float amp, hz, dur;   // swing amplitude (g) along one axis, frequency, seconds of motion
  bool knock;           // one 3 g, 30 ms spike instead of a swing
  bool wantChipWake, wantOn;
};

int main() {
  const Case cases[] = {
      {"lying on a table", 0.0f, 0, 3, false, false, false},
      {"walking, band in a bag", 0.30f, 2.0f, 5, false, false, false},
      {"picked up and put down", 0.35f, 0.7f, 2, false, false, false},
      {"one knock on the table", 0, 0, 2, true, true, false},
      {"gentle wave", 0.6f, 1.5f, 3, false, false, false},
      {"deliberate shake, 3 Hz", 2.2f, 3.0f, 2, false, true, true},
      {"hard shake, 5 Hz", 3.5f, 5.0f, 1.5f, false, true, true},
      {"lazy shake, 2.5 Hz", 1.5f, 2.5f, 2.5f, false, true, true},
  };
  const float womThr = 128 / 256.0f;  // kWomThreshold in Imu.cpp
  int bad = 0;
  printf("%-26s %-10s %-10s %s\n", "motion", "chip wakes", "switches on", "");
  for (const Case &c : cases) {
    srand(1);
    ShakeDetector det;
    bool chip = false, on = false;
    float prev25[3] = {0, 0, 1};
    for (int i = 0; i < (int)((c.dur + 1) * 1000); i++) {  // 1 kHz timeline, motion starts at 0.5 s
      float t = i / 1000.0f - 0.5f;
      float a[3] = {0, 0, 1};  // gravity on z
      bool moving = t >= 0 && t < c.dur;
      if (moving && c.knock) { if (t < 0.03f) a[2] += 3.0f; }
      else if (moving) {
        float s = c.amp * sinf(2 * 3.14159265f * c.hz * t);
        a[0] += 0.8f * s; a[2] += 0.6f * s;  // swing direction partly along gravity, as on a wrist
      }
      for (float &v : a) v += 0.01f * ((rand() % 2001) / 1000.0f - 1.0f);  // sensor noise
      if (i % 40 == 0) {  // the chip, 25 Hz
        for (int k = 0; k < 3; k++) if (fabsf(a[k] - prev25[k]) > womThr) chip = true;
        for (int k = 0; k < 3; k++) prev25[k] = a[k];
      }
      if (i % 10 == 0 && det.feed(sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]), (uint32_t)i)) on = true;  // firmware, 100 Hz
    }
    bool ok = chip == c.wantChipWake && on == c.wantOn && (!on || chip);
    if (!ok) bad++;
    printf("%-26s %-10s %-10s %s\n", c.name, chip ? "yes" : "no", on ? "yes" : "no", ok ? "" : "<-- UNEXPECTED");
  }
  return bad;
}
