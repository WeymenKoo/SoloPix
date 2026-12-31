// SoloPix firmware. Hardware specifics (pins, LED matrix, battery) are in Board.h.
//
// Controls
//   One-button boards (breadboard):  short = next look, double-click = penlight colour,
//                                    long (0.6-2 s) = brightness, hold 2 s = off
//   Two-button boards (PCB):         MODE short = next look, MODE double or long = penlight colour
//                                    (club look: MODE double = next palette, MODE long = shift by half a beat, if it flashes on the off-beat)
//                                    PWR short = brightness, PWR hold 1.5 s = off
//   Switching on again: shake it (4 swings in about a second), or press a button for ~0.3 s.
//   It also switches itself off after lying still in a quiet room for board::kAutoOffMinutes.
//
// "Off" is deep sleep, except while a computer is connected over USB: then it is a standby
// that keeps the USB serial port alive, so the monitor stays connected and uploads still work.
//
// Onboard LEDs (boards that have them, i.e. the dev kit). Serial 'l' cycles the mode:
//   sync   RGB LED copies the matrix: its average colour at the brightness of its brightest pixel
//   debug  RGB LED: red = mic dead, magenta = IMU unhealthy, blue = only background noise (idling),
//          green = following music (brighter with tempo confidence), white flash = predicted beat,
//          yellow flash = a frame ran over its 8 ms budget
//   off    both dark
// In debug only, the red LED is a heartbeat driven by the main loop: two quick blinks a
// second while running, one blink every 2 s in standby. If it stops, the loop has stopped.
//
// Serial commands (115200): '?' lists them.

#include <Arduino.h>
#include <Preferences.h>
#include <driver/gpio.h>
#include <driver/i2s.h>
#include <esp_sleep.h>

#include "BeatDetector.h"
#include "Board.h"
#include "Imu.h"
#include "LedStrip.h"
#include "Power.h"
#include "Show.h"

namespace beat { extern uint32_t gProf[6]; }

using board::kNumLeds;
static const i2s_port_t I2S_PORT = I2S_NUM_0;

LedStrip grid;
LedStrip statusRgb;
beat::BeatDetector detector;
Show show;
Imu imu;
Motion motion;
Preferences prefs;

static int brightIdx = board::kDefaultBrightness;
static bool debugView = false;
static bool printStats = board::kStatsDefault;
static bool standby = false;          // "off" while a USB host is attached
static uint32_t imuTestUntil = 0;     // serial 't': live IMU readout until this time

static int32_t i2sBuf[beat::kHop * 2];
static int32_t mono[beat::kHop];

static bool usbHost() { return HWCDC::isPlugged(); }

// ---------------------------------------------------------------- settings (flash)

static uint8_t savedMode = 255, savedBright = 255, savedColour = 255, savedStatus = 255, savedVariety = 255;
static bool settingsOpen = false, i2sUp = false;

enum StatusMode { kStatusOff, kStatusSync, kStatusDebug, kNumStatusModes };
static int statusMode = board::kStatusDefault;

static void loadSettings() {
  settingsOpen = prefs.begin("glow", false);
  // Key "bri2": the brightness steps changed on 2026-12-09, so an index saved before then is not reused.
  brightIdx = prefs.getUChar("bri2", board::kDefaultBrightness) % board::kNumBrightness;
  show.setMode(prefs.getUChar("mode", board::kDefaultLook));
  show.setColour(prefs.getUChar("col", Show::kShuffle));
  statusMode = prefs.getUChar("sled", board::kStatusDefault) % kNumStatusModes;
  show.setVariety(prefs.getUChar("var", 1) != 0);
  savedVariety = show.variety();
  savedMode = show.mode(); savedBright = brightIdx; savedColour = show.colour(); savedStatus = statusMode;
}

// Writes only what changed, so flash wear is a non-issue. Called every few seconds and at power-off.
static void saveSettings() {
  if (!settingsOpen) return;
  if (show.mode() != savedMode) prefs.putUChar("mode", savedMode = show.mode());
  if (brightIdx != savedBright) prefs.putUChar("bri2", savedBright = brightIdx);
  if (show.colour() != savedColour) prefs.putUChar("col", savedColour = show.colour());
  if (statusMode != savedStatus) prefs.putUChar("sled", savedStatus = statusMode);
  if (show.variety() != savedVariety) prefs.putUChar("var", savedVariety = show.variety());
}

// ---------------------------------------------------------------- microphone

static void i2sStart() {
  i2s_config_t cfg = {};
  cfg.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_RX);
  cfg.sample_rate = beat::kSampleRate;
  cfg.bits_per_sample = I2S_BITS_PER_SAMPLE_32BIT;
  cfg.channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT;
  cfg.communication_format = I2S_COMM_FORMAT_STAND_I2S;
  cfg.dma_buf_count = 16;  // 128 ms of slack for occasional heavy frames
  cfg.dma_buf_len = beat::kHop;
  i2s_driver_install(I2S_PORT, &cfg, 0, nullptr);
  i2s_pin_config_t pins = {};
  pins.mck_io_num = I2S_PIN_NO_CHANGE;
  pins.bck_io_num = board::kPinMicBclk;
  pins.ws_io_num = board::kPinMicWs;
  pins.data_out_num = I2S_PIN_NO_CHANGE;
  pins.data_in_num = board::kPinMicDout;
  i2s_set_pin(I2S_PORT, &pins);
  i2sUp = true;
}

static void i2sStop() {
  if (i2sUp) i2s_driver_uninstall(I2S_PORT);  // clocks stop -> the mic drops into its sleep mode by itself
  i2sUp = false;
}

// Blocks until one hop (8 ms) of audio is available. waitedUs tells the caller how long
// it blocked: ~0 means audio was already queued, i.e. the loop is running behind.
static bool readHop(uint32_t *waitedUs = nullptr) {
  size_t got = 0;
  uint32_t t0 = micros();
  i2s_read(I2S_PORT, i2sBuf, sizeof(i2sBuf), &got, pdMS_TO_TICKS(100));
  if (waitedUs) *waitedUs = micros() - t0;
  if (got != sizeof(i2sBuf)) return false;
  for (int i = 0; i < beat::kHop; i++) mono[i] = i2sBuf[2 * i + board::kMicSlot] >> 8;
  return true;
}

// ---------------------------------------------------------------- LEDs

static float lastLedMa = 0;

// Starts the LED driver (once) and switches the LED rail on, dark.
// WS2812B-2020s can power up lit: on the first RevA board (2026-12-29) all 16 flashed white and the
// surge reset the board on USB. So the rail ramps up slowly while black frames are being sent.
static void ledsOn() {
  static bool driverUp = false;
  if (!driverUp) driverUp = grid.begin(board::kPinLeds, kNumLeds);  // its buffer starts out black
  if (board::kPinLedEnable < 0) return;
  const int kCh = 4, kBits = 8;  // LEDC channel; duty 0..256
  gpio_deep_sleep_hold_dis();
  gpio_hold_dis((gpio_num_t)board::kPinLedEnable);
  if (!driverUp) return;  // without the driver the LEDs could not be kept dark: leave the rail off
  ledcSetup(kCh, 20000, kBits);
  ledcWrite(kCh, 0);
  ledcAttachPin(board::kPinLedEnable, kCh);
  for (int d = 0; d <= 256; d += 4) {  // ~65 ms; the rail switch's gate RC averages the PWM
    ledcWrite(kCh, d);
    grid.show();
    delayMicroseconds(1000);  // 16 LEDs take ~0.5 ms, then > 280 us low latches the frame
  }
  // Back to a plain output, so powerOff() can switch it with digitalWrite and hold it through sleep.
  ledcDetachPin(board::kPinLedEnable);
  pinMode(board::kPinLedEnable, OUTPUT);
  digitalWrite(board::kPinLedEnable, HIGH);
}

// ---- onboard status LEDs (compile out on boards without them)

// Sends only when the colour changes, so it costs nothing on most frames.
static void statusColour(uint8_t r, uint8_t g, uint8_t b) {
  if (board::kPinStatusRgb < 0) return;
  static uint32_t last = 0xFFFFFFFF;
  uint32_t c = (uint32_t)r << 16 | (uint32_t)g << 8 | b;
  if (c == last) return;
  last = c;
  statusRgb.set(0, r, g, b);
  statusRgb.show();
}

static void statusRed(bool on) {
  if (board::kPinStatusLed >= 0) digitalWrite(board::kPinStatusLed, on);
}

// Both dark. The RGB LED latches its last colour and stays powered in deep sleep, so this
// must run (and the data must be out) before sleeping.
static void statusOff() {
  statusColour(0, 0, 0);
  statusRed(false);
}

// Sync: the matrix's average colour, scaled up so it is as bright as the brightest pixel.
static void statusSync(const RGB16 *px) {
  uint32_t r = 0, g = 0, b = 0, peak = 0;
  for (int i = 0; i < kNumLeds; i++) {
    r += px[i].r; g += px[i].g; b += px[i].b;
    uint32_t m = max(px[i].r, max(px[i].g, px[i].b));
    if (m > peak) peak = m;
  }
  uint32_t top = max(r, max(g, b));
  if (!top) return statusColour(0, 0, 0);
  // 64-bit: sum (up to 2^23) x peak (2^16) overflows 32 bits
  statusColour((uint64_t)r * peak / top >> 8, (uint64_t)g * peak / top >> 8, (uint64_t)b * peak / top >> 8);
}

// Debug: what the firmware thinks is going on (colours are listed at the top of this file).
static void statusDebug(const beat::Frame &f, bool micFault, bool overBudget) {
  static uint8_t beatFlash = 0, slowFlash = 0;  // frames left
  if (f.beat) beatFlash = 6;                    // ~50 ms
  if (overBudget) slowFlash = 25;               // 0.2 s, so a single slow frame is visible
  if (beatFlash) beatFlash--;
  if (slowFlash) slowFlash--;
  if (micFault) statusColour(24, 0, 0);
  else if (!motion.healthy) statusColour(16, 0, 16);
  else if (slowFlash) statusColour(24, 16, 0);
  else if (beatFlash && show.listening()) statusColour(24, 24, 24);
  else if (!show.listening()) statusColour(0, 0, 6);
  else statusColour(0, 2 + (uint8_t)(f.confidence * 14), 0);
}

// Red LED heartbeat, called once per pass of the main loop.
static void statusHeartbeat() {
  if (statusMode != kStatusDebug) return statusRed(false);  // a blinking red light is for the bench, not for wearing
  uint32_t t = millis();
  if (standby) statusRed(t % 2000 < 40);
  else statusRed(t % 1000 < 40 || (t % 1000 >= 180 && t % 1000 < 220));
}

static void nextStatusMode() {
  static const char *const names[] = {"off", "sync with the matrix", "debug"};
  statusMode = (statusMode + 1) % kNumStatusModes;
  statusOff();
  if (board::kPinStatusRgb < 0 && board::kPinStatusLed < 0) Serial.println("this board has no status LEDs");
  else Serial.printf("onboard LEDs: %s\n", names[statusMode]);
}

// px is the show's 16-bit frame; logical pixel i is row-major (x = i % W, y = i / W).
// Applies the current limit, dithers down to 8 bits, caps the flash rate (3 per second),
// applies the matrix wiring order, sends. bright: the brightness step the frame was drawn at.
static void pushFrame(RGB16 *px, float bright) {
  static uint32_t frame = 0;
  static RGB8 out[kNumLeds];
  static power::FlashLimiter flashLimit;
  lastLedMa = power::limit(px, kNumLeds, board::kLedBudgetMa, board::kLedMaPerChannel, board::kLedIdleMa);
  if (statusMode == kStatusSync) statusSync(px);
  power::dither(px, out, kNumLeds, frame++, board::kDitherBits);
  flashLimit.apply(out, kNumLeds, bright, millis());
  for (int i = 0; i < kNumLeds; i++) {
    int x = i % board::kLedW, y = i / board::kLedW;
    int phys = (board::kLedSerpentine && (y & 1)) ? y * board::kLedW + (board::kLedW - 1 - x) : i;
    grid.set(phys, out[i].r, out[i].g, out[i].b);
  }
  grid.show();
}

// All pixels black except (optionally) one, in plain 8-bit PWM values.
static void showDot(int index, uint8_t r, uint8_t g, uint8_t b) {
  static RGB16 px[kNumLeds];
  for (int i = 0; i < kNumLeds; i++) px[i] = {0, 0, 0};
  if (index >= 0 && index < kNumLeds) px[index] = {(uint16_t)(r << 8), (uint16_t)(g << 8), (uint16_t)(b << 8)};
  pushFrame(px, 1.0f);  // a single dim dot is never a whole-band flash
}

// ---------------------------------------------------------------- battery

static int battMv = 0;       // filtered, 0 = no reading yet / not fitted
static bool battLow = false;

static bool charging() {
  return board::kPinChgStat >= 0 && digitalRead(board::kPinChgStat) == LOW;
}

static int readBattMvRaw() {
  if (board::kPinVbat < 0) return 0;
  uint32_t mv = 0;
  for (int i = 0; i < 4; i++) mv += analogReadMilliVolts(board::kPinVbat);
  return (int)(mv * board::kVbatDivider / 4.0f);
}

// A reading under 2.5 V is not a LiPo: no cell fitted, or running from USB on the bench.
static bool battPresent(int mv) { return mv >= 2500; }

// ---------------------------------------------------------------- power off / on

static bool anyButtonDown() {
  return digitalRead(board::kPinBtnMode) == LOW || (board::kPinBtnPower >= 0 && digitalRead(board::kPinBtnPower) == LOW);
}

// Deep sleep until a button is pressed or (if shakeArmed) the IMU reports motion.
// Never returns; waking is a fresh boot that lands in setup().
static void deepSleep(bool shakeArmed) {
  uint64_t mask = board::kButtonMask;
  if (shakeArmed) {
    if (board::kPinImuInt >= 0) mask |= board::kImuIntMask;                   // the IMU pulls its interrupt pin low
    else esp_sleep_enable_timer_wakeup((uint64_t)board::kShakePollMs * 1000);  // no pin: wake briefly and ask it
  }
  esp_deep_sleep_enable_gpio_wakeup(mask, ESP_GPIO_WAKEUP_GPIO_LOW);
  esp_deep_sleep_start();
}

// Arms the IMU (or switches it off if shake-to-wake is disabled or it isn't answering).
static bool armShake() {
  if (!board::kShakeToWake) {
    imu.sleep();
    return false;
  }
  uint8_t wom = 0;
  bool armed = imu.armWake(&wom);
  if (!armed) imu.sleep();
  Serial.printf("shake-to-wake %s (WOM_CONFIG reads 0x%02X)\n", armed ? "armed" : "NOT armed, button only", wom);
  return armed;
}

static void powerOff(const char *why) {
  saveSettings();
  showDot(-1, 0, 0, 0);
  statusOff();
  delay(10);  // frame out
  i2sStop();
  if (board::kPinLedEnable >= 0) digitalWrite(board::kPinLedEnable, LOW);

  if (usbHost()) {
    // A computer is attached: stay awake with everything dark so the serial port survives.
    // The IMU keeps running and the main loop watches it for a shake.
    standby = true;
    Serial.printf("standby: %s (USB host attached, so not deep sleep). %s to wake.\n", why,
                  board::kShakeToWake ? "Shake or press" : "Press");
    return;
  }

  Serial.printf("power off: %s\n", why);
  if (settingsOpen) prefs.end();
  settingsOpen = false;
  if (board::kPinLedEnable >= 0) {
    gpio_hold_en((gpio_num_t)board::kPinLedEnable);  // keep the rail off through deep sleep
    gpio_deep_sleep_hold_en();
  }
  // The buttons wake on "low", so wait for release or we'd wake straight away.
  uint32_t t0 = millis();
  while (anyButtonDown() && millis() - t0 < 10000) {
    feedLoopWDT();
    delay(10);
  }
  delay(50);
  bool armed = armShake();  // last, so putting the band down after pressing "off" doesn't count as motion
  Serial.flush();
  deepSleep(armed);
}

static void wakeFromStandby(const char *why) {
  standby = false;
  ledsOn();
  i2sStart();
  show.setMode(show.mode());  // the mode-change blip doubles as "I'm on"
  Serial.printf("wake: %s\n", why);
}

// ---------------------------------------------------------------- buttons

struct Button {
  enum Event { kNone, kShort, kDouble, kLong, kHold };
  int pin = -1;
  uint32_t holdMs = 2000, doubleMs = 0;  // doubleMs 0 = no double-click (short presses report at once)
  bool down = false, holdFired = false, armed = false, pending = false;
  uint32_t changedAt = 0, downAt = 0, pendingAt = 0;

  void begin(int p, uint32_t hold, uint32_t dbl) {
    pin = p;
    holdMs = hold;
    doubleMs = dbl;
    if (pin < 0) return;
    pinMode(pin, INPUT_PULLUP);
    down = digitalRead(pin) == LOW;  // still held from the wake-up press: ignore until released
    armed = !down;
  }
  Event poll() {
    if (pin < 0) return kNone;
    uint32_t now = millis();
    bool lvl = digitalRead(pin) == LOW;
    if (lvl != down && now - changedAt >= 25) {  // debounce
      changedAt = now;
      down = lvl;
      if (down) {
        downAt = now;
        holdFired = false;
      } else {
        bool was = armed && !holdFired;
        armed = true;
        if (was) {
          if (now - downAt >= 600) { pending = false; return kLong; }
          if (!doubleMs) return kShort;
          if (pending) { pending = false; return kDouble; }
          pending = true;  // wait to see whether a second click follows
          pendingAt = now;
        }
      }
    }
    if (pending && !down && now - pendingAt > doubleMs) {
      pending = false;
      return kShort;
    }
    if (down && armed && !holdFired && now - downAt >= holdMs) {
      holdFired = true;
      pending = false;
      return kHold;
    }
    return kNone;
  }
};

static Button btnMode, btnPower;

static void nextMode() {
  show.setMode(show.mode() + 1);
  Serial.printf("mode %s\n", Show::modeName(show.mode()));
}
static void nextBrightness() {
  brightIdx = (brightIdx + 1) % board::kNumBrightness;
  Serial.printf("brightness %.0f%%\n", board::kBrightness[brightIdx] * 100);
}
static void nextColour() {
  if (show.mode() == Show::kClub) {  // club is always a three-colour palette: skip to the next one
    show.nextPalette();
    Serial.println("next palette");
    return;
  }
  show.setColour(show.colour() + 1);
  Serial.printf("penlight colour %d%s\n", show.colour(), show.colour() == Show::kShuffle ? " (shuffling palettes)" : "");
}

static void nudgeBeat() {
  detector.nudgeHalfBeat();
  Serial.println("beat moved by half a beat");
}

static void pollButtons() {
  const bool twoButtons = board::kPinBtnPower >= 0;
  Button::Event m = btnMode.poll(), p = btnPower.poll();
  if (standby) {  // any completed press switches back on
    if (m == Button::kShort || m == Button::kDouble || m == Button::kLong || p == Button::kShort || p == Button::kLong)
      wakeFromStandby("button");
    return;
  }
  switch (m) {
    case Button::kShort: nextMode(); break;
    case Button::kDouble: nextColour(); break;
    case Button::kLong:
      if (show.mode() == Show::kClub) nudgeBeat();
      else twoButtons ? nextColour() : nextBrightness();
      break;
    case Button::kHold: if (!twoButtons) powerOff("button"); break;
    default: break;
  }
  switch (p) {
    case Button::kShort: nextBrightness(); break;
    case Button::kHold: powerOff("button"); break;
    default: break;
  }
}

// ---------------------------------------------------------------- serial tools

// "RAW1", uint32 rate, uint32 frames, 24-bit LE samples, "DONE" (see tools/capture.py)
static void streamRaw(uint32_t seconds) {
  uint32_t total = beat::kSampleRate * seconds, sr = beat::kSampleRate, sent = 0;
  Serial.write((const uint8_t *)"RAW1", 4);
  Serial.write((const uint8_t *)&sr, 4);
  Serial.write((const uint8_t *)&total, 4);
  static uint8_t out[beat::kHop * 3];
  showDot(kNumLeds / 2, 12, 0, 12);
  while (sent < total) {
    feedLoopWDT();
    if (!readHop()) continue;
    int n = 0;
    for (int i = 0; i < beat::kHop && sent < total; i++, sent++) {
      out[n++] = mono[i] & 0xFF;
      out[n++] = (mono[i] >> 8) & 0xFF;
      out[n++] = (mono[i] >> 16) & 0xFF;
    }
    Serial.write(out, n);
  }
  Serial.write((const uint8_t *)"DONE", 4);
  Serial.flush();
}

static void printImuSelfTest() {
  Imu::SelfTest t = imu.selfTest();
  Serial.printf("IMU self-test: %s  (gravity %.2f g, expect 1.00; gyro peak %.1f dps, expect <20 at rest; read errors %lu)\n",
                t.verdict, t.accelG, t.gyroDps, (unsigned long)t.errors);
}

static void printInfo() {
  Serial.printf("board %s  leds %dx%d on GPIO%d (budget %.0f mA)  mic bclk/ws/dout %d/%d/%d  i2c sda/scl %d/%d  imu int %d\n",
                board::kName, board::kLedW, board::kLedH, board::kPinLeds, board::kLedBudgetMa, board::kPinMicBclk,
                board::kPinMicWs, board::kPinMicDout, board::kPinSda, board::kPinScl, board::kPinImuInt);
  Serial.printf("mode %s  brightness %.0f%%  colour %d  battery %d mV%s  usb host %s  imu %s\n", Show::modeName(show.mode()),
                board::kBrightness[brightIdx] * 100, show.colour(), battMv, charging() ? " (charging)" : "",
                usbHost() ? "yes" : "no", !board::kHasImu ? "none" : imu.ok() ? "ok" : "NOT FOUND");
}

static void pollSerial() {
  while (Serial.available()) {
    int c = Serial.read();
    if (standby) {  // only "wake" and "info" make sense while dark
      if (c == 'z' || c == 'w') wakeFromStandby("serial");
      if (c == 'i') printInfo();
      continue;
    }
    switch (c) {
      case 'r': streamRaw(30); break;
      case 'd': debugView = !debugView; break;
      case 's': printStats = !printStats; break;
      case 'm': nextMode(); break;
      case 'b': nextBrightness(); break;
      case 'c': nextColour(); break;
      case 'h': nudgeBeat(); break;
      case 'i': printInfo(); break;
      case 'l': nextStatusMode(); break;
      case 'v':
        show.setVariety(!show.variety());
        Serial.printf("variety %s\n", show.variety() ? "on: patterns, palettes and surprises change every phrase" : "off: plain ring on every beat");
        break;
      case 't':  // IMU check: keep it still for the self-test, then move it and watch the numbers
        printImuSelfTest();
        Serial.println("live for 15 s: tilt it (tilt x/y follow), flick it (FLICK), shake it hard (SHAKE)");
        imuTestUntil = millis() + 15000;
        break;
      case 'z': powerOff("serial"); break;
      case '?':
        Serial.println("s stats  d debug view  m next look  b brightness  c penlight colour  h shift half a beat  l onboard LEDs  v variety  t IMU test  i info  r record 30 s  z off/on");
        break;
      default: break;
    }
  }
}

// ---------------------------------------------------------------- setup

// Runs first thing after any wake from deep sleep, before anything is powered up.
// Decides whether this wake is a real "switch on"; if not, goes straight back to sleep.
static void checkWake() {
  esp_sleep_wakeup_cause_t cause = esp_sleep_get_wakeup_cause();
  bool byButton = cause == ESP_SLEEP_WAKEUP_GPIO && (esp_sleep_get_gpio_wakeup_status() & board::kButtonMask);
  bool byImu = cause == ESP_SLEEP_WAKEUP_GPIO && !byButton;
  bool byTimer = cause == ESP_SLEEP_WAKEUP_TIMER;
  if (!byButton && !byImu && !byTimer) return;  // power-on, reset or upload: just start

  if (byButton || anyButtonDown()) {
    // A deliberate ~0.3 s press, so a bump in a bag doesn't switch it on.
    for (int i = 0; i < 30; i++) {
      delay(10);
      if (!anyButtonDown()) deepSleep(armShake());
    }
    return;
  }
  // Motion. The timer path first asks the IMU whether anything moved at all (a few ms awake);
  // then either path wants to see a real shake before switching on.
  if (byTimer && !imu.motionFlagged()) deepSleep(true);  // still armed: the chip keeps watching
  if (imu.confirmShake(500, 2500)) return;
  deepSleep(armShake());
}

void setup() {
  pinMode(board::kPinBtnMode, INPUT_PULLUP);
  if (board::kPinBtnPower >= 0) pinMode(board::kPinBtnPower, INPUT_PULLUP);
  checkWake();

  // Room for a whole stats printout (about 1 kB), so printing never stalls a frame waiting
  // for the computer to collect it.
  Serial.setTxBufferSize(2048);
  Serial.begin(115200);
  if (board::kPinChgStat >= 0) pinMode(board::kPinChgStat, INPUT_PULLUP);

  ledsOn();
  if (board::kPinStatusRgb >= 0) statusRgb.begin(board::kPinStatusRgb, 1, 1);  // also clears a colour left over from before a reset
  if (board::kPinStatusLed >= 0) pinMode(board::kPinStatusLed, OUTPUT);

  // Flat battery: three red blinks, then off again (unless it's on the charger).
  // The 1M / 1M divider with 100 nF needs ~250 ms to settle after power arrives; sooner reads low.
  while (board::kPinVbat >= 0 && millis() < 400) delay(5);
  int mv = readBattMvRaw();
  if (battPresent(mv)) battMv = mv;
  if (battPresent(mv) && mv < board::kBattResumeMv && !charging()) {
    for (int k = 0; k < 6; k++) {
      showDot((k & 1) ? -1 : 0, 12, 0, 0);
      delay(150);
    }
    powerOff("battery flat");
  }

  static PixelPos layout[kNumLeds];
  for (int i = 0; i < kNumLeds; i++) {
#if defined(BOARD_REVA)
    layout[i] = {kRevAXY[i][0], kRevAXY[i][1]};
#else
    layout[i] = {(float)(i % board::kLedW), (float)(i / board::kLedW)};
#endif
  }
  show.begin(layout, kNumLeds, board::kLedW, board::kLedH);
  show.seed(esp_random());  // each band makes its own choices
  loadSettings();

  btnMode.begin(board::kPinBtnMode, 2000, 350);
  btnPower.begin(board::kPinBtnPower, 1500, 0);

  i2sStart();
  bool imuOk = imu.begin();
  imu.startTask();
  if (board::kWaitForSerial) delay(1500);  // let USB serial attach so this is visible
  if (board::kHasImu) Serial.printf("IMU %s (WHO_AM_I=0x%02X), SCL idle level %d\n", imuOk ? "ok" : "NOT FOUND", imu.whoAmI(), imu.sclIdle_);
  if (imuOk && board::kWaitForSerial) printImuSelfTest();  // dev builds only: it takes 0.3 s
  printInfo();
  enableLoopWDT();  // a hung loop resets the chip instead of freezing the lights
}

// ---------------------------------------------------------------- main loop

// Dark, but awake (USB host attached). Watches for a shake, a button or the cable being pulled.
static void standbyLoop() {
  delay(20);
  imu.latest(motion);
  if (board::kShakeToWake && motion.shake) {
    wakeFromStandby("shake");
    return;
  }
  static uint32_t unpluggedAt = 0;
  if (usbHost()) unpluggedAt = 0;
  else if (!unpluggedAt) unpluggedAt = millis();
  else if (millis() - unpluggedAt > 3000) {  // cable pulled: nothing to keep alive, sleep for real
    unpluggedAt = 0;
    standby = false;
    powerOff("usb removed while in standby");
  }
}

void loop() {
  pollButtons();
  pollSerial();
  statusHeartbeat();
  if (standby) {
    standbyLoop();
    return;
  }

  // ---- audio in. If the mic interface stalls, restart it rather than going dark for good.
  static uint32_t i2sFails = 0, i2sRestarts = 0;
  uint32_t waitedUs = 0;
  if (!readHop(&waitedUs)) {
    if (++i2sFails >= 5) {
      i2sStop();
      i2sStart();
      i2sFails = 0;
      i2sRestarts++;
    }
    return;
  }
  i2sFails = 0;

  uint32_t t0 = micros();
  beat::Frame f;
  detector.process(mono, f);
  uint32_t tDetect = micros() - t0;

  // A working ICS-43434 never reads below about -90 dBFS (its own noise). Digital silence
  // for 2 s means the mic or its wiring is dead; reported in the stats line.
  static uint32_t silentFrames = 0;
  silentFrames = f.levelDb < -100.0f ? silentFrames + 1 : 0;
  const bool micFault = silentFrames > 250;

  imu.latest(motion);
  show.motion(motion);
  show.update(f, 1.0f / beat::kFps);

  // ---- render. If audio was already waiting when we asked for it, the loop is behind:
  // skip drawing (never more than 3 frames in a row) so beat tracking always keeps up.
  static uint32_t skipped = 0, droppedRenders = 0;
  const float bright = board::kBrightness[battLow ? 0 : brightIdx];
  if (waitedUs < 200 && skipped < 3) {
    skipped++;
    droppedRenders++;
  } else {
    skipped = 0;
    static RGB16 px[kNumLeds];
    if (debugView) show.renderDebug(px, f, bright);
    else show.render(px, bright);
    if (battLow && (millis() >> 8) % 8 == 0) px[0] = {12 << 8, 0, 0};  // red corner blink: charge me
    pushFrame(px, bright);
  }
  uint32_t tTotal = micros() - t0;
  if (statusMode == kStatusDebug) statusDebug(f, micFault, tTotal > 8000);

  // ---- housekeeping, once a second
  static uint32_t tick = 0;
  if (++tick % 125 == 0) {
    int mv = readBattMvRaw();
    if (battPresent(mv)) {
      battMv = battMv ? (battMv * 7 + mv) / 8 : mv;
      static int lowSecs = 0, cutSecs = 0;
      lowSecs = battMv < board::kBattLowMv ? lowSecs + 1 : 0;
      cutSecs = battMv < board::kBattCutoffMv ? cutSecs + 1 : 0;
      if (lowSecs >= 5) battLow = true;
      if (battMv > board::kBattLowMv + 150 || charging()) battLow = false;
      if (cutSecs >= 5 && !charging()) powerOff("battery empty");
    }
    // Forgotten on a table: still and quiet for long enough -> off. Without an IMU, "no music" stands
    // in for "still" and PWR switches it back on. Never while a computer is attached.
    static int idleSecs = 0;
    const bool still = board::kHasImu ? motion.healthy && motion.energy < 0.05f : !show.listening();
    bool idle = still && f.levelDb < board::kAutoOffQuietDb && !usbHost();
    idleSecs = idle ? idleSecs + 1 : 0;
    if (board::kAutoOffMinutes > 0 && idleSecs >= board::kAutoOffMinutes * 60) {
      idleSecs = 0;
      powerOff("idle");
    }
    if (tick % 625 == 0) saveSettings();
  }

  // ---- serial 't': live IMU readout, 5 lines a second
  static uint32_t flicksSeen = 0, shakesSeen = 0;
  if (motion.flick) flicksSeen++;
  if (motion.shake) shakesSeen++;
  if (imuTestUntil && tick % 25 == 0) {
    Serial.printf("imu  accel %+.2f %+.2f %+.2f g  tilt x/y %+.2f %+.2f  gyro %+5.0f %+5.0f %+5.0f dps  energy %.2f %s%s%s\n",
                  motion.ax, motion.ay, motion.az, motion.tiltX, motion.tiltY, motion.gx, motion.gy, motion.gz, motion.energy,
                  flicksSeen ? " FLICK" : "", shakesSeen ? " SHAKE" : "", motion.healthy ? "" : "  UNHEALTHY");
    flicksSeen = shakesSeen = 0;
    if ((int32_t)(millis() - imuTestUntil) > 0) {
      imuTestUntil = 0;
      Serial.println("imu test done");
    }
  }

  // ---- stats twice a second (only while a USB host is listening)
  static uint32_t maxDetect = 0, maxTotal = 0, onsets = 0, lastPrint = 0, frames = 0, flicks = 0;
  static uint64_t sumTotal = 0;
  static float sumMa = 0, maxMa = 0;
  frames++;
  sumTotal += tTotal;
  sumMa += lastLedMa;
  if (lastLedMa > maxMa) maxMa = lastLedMa;
  if (tDetect > maxDetect) maxDetect = tDetect;
  if (tTotal > maxTotal) maxTotal = tTotal;
  if (f.isOnset) onsets++;
  if (motion.flick) flicks++;
  if (millis() - lastPrint > 500) {
    uint32_t el = millis() - lastPrint;
    if (printStats && !imuTestUntil && Serial) {
      Serial.printf("bpm %5.1f  conf %.2f  beats %4lu  onsets %2lu  level %5.1f dBFS%s%s | fps %5.1f  cpu avg %4lu us  max %5lu us (budget 8000)  skipped draws %lu\n",
                    f.bpm, f.confidence, (unsigned long)f.beatCount, (unsigned long)onsets, f.levelDb,
                    micFault ? " MIC FAULT" : "", show.listening() ? "" : " (only background noise: idling)",
                    frames * 1000.0f / el,
                    (unsigned long)(sumTotal / (frames ? frames : 1)), (unsigned long)maxTotal, (unsigned long)droppedRenders);
      Serial.printf("   gate: %s  spikiness %.1f (opens at 5.0, closes at 3.8, needs level above %.0f)  peak level %.1f dBFS (always open above -45)\n",
                    show.listening() ? "open" : "closed", show.gateCrest(), Show::kGateFloorDb, show.gateLevelDb());
      Serial.printf("   max us: spectrum %lu  flux+onsets %lu  tempo %lu  cumscore %lu  predict %lu\n",
                    (unsigned long)beat::gProf[0], (unsigned long)beat::gProf[1], (unsigned long)beat::gProf[2],
                    (unsigned long)beat::gProf[3], (unsigned long)beat::gProf[4]);
      if (board::kHasImu) Serial.printf("   imu: accel %+.2f %+.2f %+.2f g (|a| %.2f)  gyro %+6.0f %+6.0f %+6.0f dps  energy %.2f  flicks %lu  i2c ok/err %lu/%lu  re-inits %lu  %s\n",
                    motion.ax, motion.ay, motion.az,
                    sqrtf(motion.ax * motion.ax + motion.ay * motion.ay + motion.az * motion.az),
                    motion.gx, motion.gy, motion.gz, motion.energy, (unsigned long)flicks,
                    (unsigned long)imu.reads_, (unsigned long)imu.errors_, (unsigned long)imu.reinits_,
                    motion.healthy ? "healthy" : "UNHEALTHY (motion effects off)");
      Serial.printf("   power: leds est. avg %.0f mA  peak %.0f mA (budget %.0f)  battery %d mV%s%s  mode %s  i2s restarts %lu\n",
                    sumMa / (frames ? frames : 1), maxMa, board::kLedBudgetMa, battMv, charging() ? " charging" : "",
                    battLow ? " LOW" : "", Show::modeName(show.mode()), (unsigned long)i2sRestarts);
      Serial.printf("   show: variety %s  pattern %s  drops %lu  returns %lu%s\n", show.variety() ? "on" : "off",
                    Show::patternName(show.pattern()), (unsigned long)show.drops(), (unsigned long)show.returns(),
                    show.hush() ? "  (hush: music turned down, waiting)" : (show.calm() ? "  (breakdown: calm)" : ""));
    }
    memset(beat::gProf, 0, sizeof(beat::gProf));
    frames = 0;
    sumTotal = 0;
    sumMa = maxMa = 0;
    flicks = 0;
    onsets = 0;
    droppedRenders = 0;
    maxDetect = maxTotal = 0;
    lastPrint = millis();
  }
}
