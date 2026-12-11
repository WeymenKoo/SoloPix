// Minimal WS2812/SK6812 driver on the ESP32 RMT peripheral.
// Sets the RMT channel up once and sends frames in the background, so show() costs
// microseconds of CPU instead of the ~4 ms the Adafruit library spends re-installing
// the RMT driver on every call.
#pragma once
#include <stdint.h>
#include <stddef.h>

class LedStrip {
 public:
  // channel: RMT TX channel, one per strip (the C3 has two: 0 and 1).
  bool begin(int pin, int numPixels, int channel = 0);
  void set(int i, uint8_t r, uint8_t g, uint8_t b);
  void show();  // non-blocking; waits only if the previous frame is still going out

 private:
  int n_ = 0, ch_ = 0;
  uint8_t *grb_ = nullptr;   // staging buffer
  uint8_t *tx_ = nullptr;    // buffer owned by the RMT while sending
};
