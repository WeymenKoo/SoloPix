#include "LedStrip.h"

#include <stdlib.h>
#include <string.h>
#include <freertos/FreeRTOS.h>
#include <driver/rmt.h>
#include <esp_attr.h>

namespace {

// WS2812B-2020-V6 timings (ns), datasheet p.4: T0H 220-380, T1H / T0L / T1L 580-1000
const uint32_t T0H = 300, T0L = 900, T1H = 800, T1L = 650;
static_assert(T0H >= 220 && T0H <= 380 && T0L >= 580 && T0L <= 1000 && T1H >= 580 && T1H <= 1000 &&
              T1L >= 580 && T1L <= 1000, "outside the WS2812B-2020-V6 datasheet limits");
uint32_t t0h, t0l, t1h, t1l;

// Converts bytes to RMT symbols on the fly (called from the RMT ISR).
void IRAM_ATTR translate(const void *src, rmt_item32_t *dest, size_t srcSize, size_t wanted,
                         size_t *translated, size_t *itemNum) {
  if (!src || !dest) {
    *translated = 0;
    *itemNum = 0;
    return;
  }
  const rmt_item32_t bit0 = {{{t0h, 1, t0l, 0}}};
  const rmt_item32_t bit1 = {{{t1h, 1, t1l, 0}}};
  size_t size = 0, num = 0;
  const uint8_t *p = (const uint8_t *)src;
  rmt_item32_t *d = dest;
  while (size < srcSize && num < wanted) {
    for (int b = 7; b >= 0; b--) {
      d->val = (p[size] >> b) & 1 ? bit1.val : bit0.val;
      d++;
      num++;
    }
    size++;
  }
  *translated = size;
  *itemNum = num;
}

}  // namespace

bool LedStrip::begin(int pin, int numPixels, int channel) {
  const rmt_channel_t kChannel = (rmt_channel_t)channel;
  ch_ = channel;
  n_ = numPixels;
  grb_ = (uint8_t *)calloc(n_ * 3, 1);
  tx_ = (uint8_t *)calloc(n_ * 3, 1);
  if (!grb_ || !tx_) return false;

  rmt_config_t cfg = RMT_DEFAULT_CONFIG_TX((gpio_num_t)pin, kChannel);
  cfg.clk_div = 2;  // 40 MHz -> 25 ns ticks
  if (rmt_config(&cfg) != ESP_OK) return false;
  if (rmt_driver_install(kChannel, 0, 0) != ESP_OK) return false;
  uint32_t hz = 0;
  rmt_get_counter_clock(kChannel, &hz);
  float ticksPerNs = hz / 1e9f;
  t0h = T0H * ticksPerNs; t0l = T0L * ticksPerNs;
  t1h = T1H * ticksPerNs; t1l = T1L * ticksPerNs;
  rmt_translator_init(kChannel, translate);
  show();
  return true;
}

void LedStrip::set(int i, uint8_t r, uint8_t g, uint8_t b) {
  if (i < 0 || i >= n_) return;
  grb_[3 * i] = g;
  grb_[3 * i + 1] = r;
  grb_[3 * i + 2] = b;
}

void LedStrip::show() {
  // Previous frame (~0.8 ms for 25 px) is long finished by the next 8 ms tick; this
  // also guarantees the >50 us reset gap.
  if (!tx_) return;
  rmt_wait_tx_done((rmt_channel_t)ch_, pdMS_TO_TICKS(10));
  memcpy(tx_, grb_, n_ * 3);
  rmt_write_sample((rmt_channel_t)ch_, tx_, n_ * 3, false);
}
