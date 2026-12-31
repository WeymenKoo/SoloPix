// SoloPix RevA bring-up test. Not the product firmware.
//   pio run -e revA_bringup -t upload
// Serial commands: r = passive report, l = LED walk, x = LED rail off.
// Buttons: MODE = LED walk, PWR = LED rail off.
// Pins: hardware/RevA/Docs/PIN_MAP_RevA.md, checked against the schematic netlist.
#include <Arduino.h>
#include <driver/i2s.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <math.h>
#include "../src/LedStrip.h"

constexpr int VBAT = 0, LED_EN = 1, STRAP2 = 2, PWR = 5, MIC_WS = 6, MIC_SD = 7, MIC_BCLK = 8,
              MODE = 9, NCHG = 10, LED_DATA = 21;
constexpr int N = 16;

// ---- LED limits. One LED at a time, one colour at a time.
constexpr uint8_t kLevel = 16;              // of 255
constexpr float kMaPerChannel = 12.0f, kIdleMa = 0.6f;  // WS2812B-2020-V6 datasheet p.1 and p.3
constexpr float kWorstMa = N * kIdleMa + 3 * kMaPerChannel * kLevel / 255.0f;
static_assert(kWorstMa <= 15.0f, "bring-up LED current estimate must stay under 15 mA");
// Per board: unlock only after VLED-GND has been measured and is not a short or a reversed-LED diode drop.
// First board, 2026-12-29: 1.6 V in DMM diode mode, unlocked.
constexpr bool kLedRailUnlocked = true;
constexpr uint32_t kRailMaxMs = 15000;    // enforced by a timer, even if the test code hangs
constexpr uint32_t kHoldMs = 3000;        // rail on, LEDs black: read the idle current on the PSU
constexpr int kVbatMinMv = 3500, kVbatMaxMv = 4300, kMaxDipMv = 200;  // slow check only: R10||R11 x C6 = 50 ms

static LedStrip strip;
static bool stripUp = false;
static int fails = 0;

static void check(const char *name, bool ok, const char *fmt, ...) {
  char b[96];
  va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a);
  Serial.printf("%s  %-10s %s\n", ok ? "PASS" : "FAIL", name, b);
  if (!ok) fails++;
}

static int vbatMv() {
  uint32_t s = 0;
  for (int i = 0; i < 32; i++) s += analogReadMilliVolts(VBAT);
  return s / 32 * 2;  // R10/R11 = 1M/1M
}

// Soft start: PWM on LED_EN averages the current R8 pulls from Q2's gate, and C5 (gate-drain) turns that
// into a slow VLED ramp. dV/dt = (D x ~0.3 mA - ~10 uA through R9) / 100 nF, so ~25 mA into ~46 uF at D = 20 %.
// Hand calculation. Needed without a cell: a plain switch-on (0.23 A simulated) reset the board on USB alone.
constexpr int kEnCh = 4, kEnBits = 8;  // LEDC channel; duty 0..256
static esp_timer_handle_t cutoff;
static void onCutoff(void *) { ledcWrite(kEnCh, 0); }  // LED_EN low, so Q1 and Q2 turn off

static bool railOn(int v0, int *vmin) {
  esp_timer_stop(cutoff);
  if (esp_timer_start_once(cutoff, (uint64_t)kRailMaxMs * 1000) != ESP_OK) return false;
  ledcSetup(kEnCh, 20000, kEnBits);
  ledcWrite(kEnCh, 0);
  ledcAttachPin(LED_EN, kEnCh);
  // The LEDs lit white by themselves at power-up (seen on the first board, 2026-12-29), before any data.
  // Full white is ~575 mA by the datasheet, so keep sending black while VLED rises.
  for (int d = 0; d <= 256; d += 4) {  // ~65 ms
    ledcWrite(kEnCh, d);
    strip.show();
    delayMicroseconds(1000);  // 16 LEDs take ~0.5 ms, then > 280 us low latches the frame
  }
  for (uint32_t t = millis(); millis() - t < 200;) {  // VBAT sense is a 50 ms filter: let it catch up
    strip.show();
    *vmin = min(*vmin, vbatMv());
    if (v0 - *vmin > kMaxDipMv) return false;
  }
  return true;
}

static void railOff() {
  if (stripUp) { for (int i = 0; i < N; i++) strip.set(i, 0, 0, 0); strip.show(); delay(2); }
  ledcWrite(kEnCh, 0);
  ledcDetachPin(LED_EN);
  pinMode(LED_EN, OUTPUT);
  digitalWrite(LED_EN, LOW);
}

static int readPulledDown(int pin) {  // 10k pull-up beats the ~45k internal pull-down only if it is fitted
  pinMode(pin, INPUT_PULLDOWN); delay(2);
  int v = digitalRead(pin);
  pinMode(pin, INPUT);
  return v;
}

static void mic() {
  i2s_config_t c = {};
  c.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_RX);
  c.sample_rate = 16000;
  c.bits_per_sample = I2S_BITS_PER_SAMPLE_32BIT;
  c.channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT;
  c.communication_format = I2S_COMM_FORMAT_STAND_I2S;
  c.dma_buf_count = 8; c.dma_buf_len = 128;
  i2s_pin_config_t p = {};
  p.mck_io_num = I2S_PIN_NO_CHANGE; p.bck_io_num = MIC_BCLK; p.ws_io_num = MIC_WS;
  p.data_out_num = I2S_PIN_NO_CHANGE; p.data_in_num = MIC_SD;
  if (i2s_driver_install(I2S_NUM_0, &c, 0, nullptr) != ESP_OK || i2s_set_pin(I2S_NUM_0, &p) != ESP_OK) {
    check("mic", false, "I2S driver error"); return;
  }
  static int32_t buf[256];
  size_t got;
  for (int i = 0; i < 40; i++) i2s_read(I2S_NUM_0, buf, sizeof buf, &got, pdMS_TO_TICKS(100));  // 320 ms settle
  double sum = 0, sq = 0; int n = 0, changes = 0, right = 0; int32_t prev = 0, peak = 0;
  for (int h = 0; h < 125; h++) {  // 1 s
    if (i2s_read(I2S_NUM_0, buf, sizeof buf, &got, pdMS_TO_TICKS(100)) != ESP_OK) break;
    for (size_t i = 0; i + 1 < got / 4; i += 2) {
      int32_t s = buf[i] >> 8;
      if (buf[i + 1] >> 8) right++;
      sum += s; sq += (double)s * s; n++;
      if (s != prev) changes++;
      prev = s;
      if (abs(s) > peak) peak = abs(s);
    }
  }
  i2s_driver_uninstall(I2S_NUM_0);
  double mean = n ? sum / n : 0, rms = n ? sqrt(fmax(sq / n - mean * mean, 0)) : 0;
  double db = 20 * log10(fmax(rms, 1) / 8388608.0);
  // ICS-43434 idles near -90 dBFS; stuck lines give a constant (no changes) or full scale.
  check("mic", n > 15000 && changes > n / 2 && db > -100 && db < -10,
        "rms %.1f dBFS, peak %ld, dc %.0f, n %d, changing %d, right-slot nonzero %d", db, (long)peak, mean, n, changes, right);
}

static void report() {
  fails = 0;
  Serial.printf("\n== SoloPix RevA bring-up, reset reason %d, chip rev %d, flash %u, heap %u\n",
                (int)esp_reset_reason(), ESP.getChipRevision(), ESP.getFlashChipSize(), ESP.getFreeHeap());
  check("flash", ESP.getFlashChipSize() == 4u << 20, "%u bytes", ESP.getFlashChipSize());
  int v = vbatMv();
  check("vbat", v >= kVbatMinMv && v <= kVbatMaxMv, "%d mV at the VBAT node (cell or charger output)", v);
  int lo = 0, edges = 0, last = digitalRead(NCHG);
  for (int i = 0; i < 1000; i++) { int x = digitalRead(NCHG); lo += !x; edges += x != last; last = x; delay(1); }
  Serial.printf("INFO  nCHG       low %d %% of 1 s, %d edges\n", lo / 10, edges);
  check("strap IO2", readPulledDown(STRAP2), "R14 pull-up");
  check("strap IO8", readPulledDown(MIC_BCLK), "R17 pull-up");
  check("strap IO9", readPulledDown(MODE), "R16 pull-up, MODE released");
  check("PWR", digitalRead(PWR), "reads high, released");
  check("LED_EN", !digitalRead(LED_EN), "rail off");
  float t = temperatureRead();
  check("die temp", t > 0 && t < 70, "%.0f C", t);
  mic();
  Serial.printf("== passive: %d fail\n", fails);
}

static void ledWalk() {
  if (!kLedRailUnlocked) { check("led walk", false, "locked: measure VLED to GND first"); return; }
  int v0 = vbatMv();
  if (v0 < kVbatMinMv || v0 > kVbatMaxMv) { check("led walk", false, "refused, VBAT %d mV", v0); return; }
  if (!stripUp) stripUp = strip.begin(LED_DATA, N);  // sends black; rail still off, 1k R18 limits the current
  if (!stripUp) { check("led walk", false, "RMT driver error"); return; }
  uint32_t t0 = millis();
  int vmin = v0;
  bool ok = railOn(v0, &vmin);
  Serial.printf("INFO  LED rail   ramp %s, VBAT %d -> lowest %d mV\n", ok ? "done" : "ABORTED", v0, vmin);
  if (!ok) { railOff(); check("led walk", false, "ramp aborted, rail off"); return; }
  for (uint32_t t = millis(); millis() - t < kHoldMs;) { strip.show(); delay(5); }
  Serial.printf("  rail held, LEDs black, VBAT %d mV\n", vbatMv()); delay(5);
  Serial.println("  walking");
  for (int c = 0; c < 3 && ok; c++)
    for (int i = 0; i < N && ok; i++) {
      for (int k = 0; k < N; k++) strip.set(k, 0, 0, 0);
      strip.set(i, c == 0 ? kLevel : 0, c == 1 ? kLevel : 0, c == 2 ? kLevel : 0);
      strip.show();
      delay(120);
      vmin = min(vmin, vbatMv());
      ok = v0 - vmin <= kMaxDipMv && millis() - t0 < kRailMaxMs && digitalRead(PWR);
    }
  railOff();
  check("led walk", ok, "VBAT %d mV before, %d mV lowest (averaged ADC, misses short dips)", v0, vmin);
}

void setup() {
  digitalWrite(LED_EN, LOW);
  pinMode(LED_EN, OUTPUT);
  digitalWrite(LED_EN, LOW);
  setCpuFrequencyMhz(80);  // less load on the USB-only supply; APB stays at 80 MHz
  pinMode(PWR, INPUT); pinMode(MODE, INPUT); pinMode(NCHG, INPUT);
  esp_timer_create_args_t a = {};
  a.callback = onCutoff; a.name = "rail";
  ESP_ERROR_CHECK(esp_timer_create(&a, &cutoff));
  Serial.setTxTimeoutMs(20);  // do not stall when no USB host is attached
  Serial.begin(115200);
}

void loop() {
  static bool pm = true, pp = true;
  bool m = digitalRead(MODE), p = digitalRead(PWR);
  if (pm && !m) { Serial.println("BTN   MODE pressed"); ledWalk(); }
  if (pp && !p) { Serial.println("BTN   PWR pressed"); railOff(); }
  pm = m; pp = p;
  if (Serial.available()) switch (Serial.read()) {
    case 'r': report(); Serial.println("DONE"); break;
    case 'l': ledWalk(); Serial.println("DONE"); break;
    case 'x': railOff(); Serial.println("DONE"); break;
  }
  delay(20);
}
