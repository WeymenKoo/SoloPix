// Board definitions: everything that changes between the breadboard and a PCB lives here.
// Pick one with a build flag (platformio.ini):  -DBOARD_REVA, -DBOARD_BREADBOARD or -DBOARD_PCB_V4
//
// Porting to a new PCB = copy a block, edit the pins and LED numbers. No other file
// needs to change. A pin set to -1 means "not fitted" and its feature compiles out.
//
// ESP32-C3 pin rules the PCB block must respect (checked by static_asserts below):
//   - Buttons that wake the device from power-off must be on GPIO0-5 (the only pins
//     that can wake the C3 from deep sleep).
//   - Battery sense must be on GPIO0-4 (ADC1).
//   - GPIO2, GPIO8, GPIO9 are strapping pins: they must read HIGH at reset (GPIO9 low =
//     USB download mode). Only put signals there that idle high.
//   - GPIO18/19 are USB D-/D+. GPIO12-17 are the module's flash.
#pragma once
#include <stdint.h>
#include "LayoutRevA.h"

namespace board {

#if defined(BOARD_REVA)
// ---------------------------------------------------------------------------------
// SoloPix RevA. Pins: hardware/RevA/Docs/PIN_MAP_RevA.md. Brought up 2026-12-29.
// Mic and LEDs only: no IMU, and the radio is never started.
// ---------------------------------------------------------------------------------
constexpr char kName[] = "revA";

constexpr int kPinLeds = 21;          // through R18 (1k)
constexpr int kPinLedEnable = 1;      // high = LED rail on, R5 pulls it down
constexpr int kLedW = kRevALeds, kLedH = 1;  // one chain; positions come from kRevAXY
constexpr bool kLedSerpentine = false;
constexpr float kLedMaPerChannel = 12.0f;  // WS2812B-2020-V6 datasheet p.1
constexpr float kLedIdleMa = 0.6f;         // same datasheet p.3, maximum
// The charger is the only supply on USB without a cell: K_ISET 490 (min) / 2.55k = 192 mA (BQ21040
// datasheet). The firmware cannot tell a missing cell reliably, so one budget covers every case.
constexpr float kLedBudgetMa = 100.0f;
constexpr float kChargerMinMa = 192.0f, kBoardMaxMa = 60.0f;  // 60 = allowance for ESP32 (no radio) + mic, not measured
static_assert(kLedBudgetMa + kBoardMaxMa <= kChargerMinMa, "LED budget too high to run from USB without a cell");

constexpr int kPinMicBclk = 8, kPinMicWs = 6, kPinMicDout = 7;
constexpr int kMicSlot = 0;

constexpr int kPinSda = -1, kPinScl = -1;  // no IMU
constexpr int kPinImuInt = -1;
constexpr int kImuIntOutput = 2;
constexpr int kImuQuarterTurns = 0;

constexpr int kPinBtnMode = 9;            // also the download-mode strap: held at plug-in = USB download. Cannot wake the chip
constexpr int kPinBtnPower = 5;           // the only wake source

constexpr int kPinVbat = 0;
constexpr float kVbatDivider = 2.0f;      // R10 / R11, 1M / 1M
constexpr int kPinChgStat = 10;           // low = charging

constexpr int kPinStatusRgb = -1;
constexpr int kPinStatusLed = -1;

constexpr bool kWaitForSerial = false;
constexpr bool kStatsDefault = false;     // serial 's' turns the stats on

#elif defined(BOARD_PCB_V4)
// ---------------------------------------------------------------------------------
// Wristband PCB (proposed pin map - edit to match the schematic, see README.md section 3.3)
// ---------------------------------------------------------------------------------
constexpr char kName[] = "pcb-v4";

// LED matrix
constexpr int kPinLeds = 21;          // U0TXD: boot-log chatter here is harmless because LED power is still off
constexpr int kPinLedEnable = 20;     // high = LED rail on (boost EN / load switch). Needs a pull-DOWN on the PCB.
constexpr int kLedW = 8, kLedH = 8;
constexpr bool kLedSerpentine = false;  // true if every other row is wired right-to-left
constexpr float kLedMaPerChannel = 5.0f;  // SK6805-EC15 / WS2812B-2020 class: ~5 mA per colour at 255
constexpr float kLedIdleMa = 0.35f;       // per pixel, lit or not, while the rail is on
constexpr float kLedBudgetMa = 350.0f;    // firmware never lets the estimated LED current exceed this

// I2S microphone (ICS-43434)
constexpr int kPinMicBclk = 6, kPinMicWs = 2, kPinMicDout = 7;
constexpr int kMicSlot = 0;           // 0 = mic L/R pin low (left slot), 1 = high

// I2C: IMU (ICM-42670-P, AD0 low = 0x68)
constexpr int kPinSda = 10, kPinScl = 8;  // SCL's pull-up doubles as the GPIO8 strap
constexpr int kPinImuInt = 4;             // IMU interrupt -> wakes the ESP from power-off on a shake
constexpr int kImuIntOutput = 2;          // which IMU pin is wired to it: 1 = INT1, 2 = INT2 (v3 schematic used INT2)
constexpr int kImuQuarterTurns = 0;       // IMU rotation about Z relative to the LED matrix, x90 deg

// Buttons (to GND, external 100k pull-up recommended so they work in deep sleep)
constexpr int kPinBtnMode = 3;
constexpr int kPinBtnPower = 1;

// Battery
constexpr int kPinVbat = 0;               // VBAT through a divider
constexpr float kVbatDivider = 2.0f;      // (Rtop + Rbot) / Rbot, e.g. 1M / 1M
constexpr int kPinChgStat = 5;            // charger STAT, low = charging (open drain, pull-up to 3V3)

// Status LEDs (none on this PCB). See the breadboard block.
constexpr int kPinStatusRgb = -1;
constexpr int kPinStatusLed = -1;

constexpr bool kWaitForSerial = false;    // don't delay start-up waiting for a USB host
constexpr bool kStatsDefault = false;

#else
// ---------------------------------------------------------------------------------
// Breadboard: ESP32-C3-DevKit-RUST-1 + Adafruit ICS-43434 + 5x5 NeoPixel BFF + 1 button
// Wiring confirmed on hardware 2026-12-08.
// ---------------------------------------------------------------------------------
#ifndef BOARD_BREADBOARD
#define BOARD_BREADBOARD
#endif
constexpr char kName[] = "breadboard";

constexpr int kPinLeds = 1;
constexpr int kPinLedEnable = -1;
constexpr int kLedW = 5, kLedH = 5;
constexpr bool kLedSerpentine = false;
constexpr float kLedMaPerChannel = 5.0f;  // 1.5 mm NeoPixels on the BFF. Check with a USB meter and correct.
constexpr float kLedIdleMa = 0.35f;
constexpr float kLedBudgetMa = 300.0f;    // comfortable on a USB port next to the dev kit

constexpr int kPinMicBclk = 4, kPinMicWs = 5, kPinMicDout = 6;
constexpr int kMicSlot = 0;

constexpr int kPinSda = 10, kPinScl = 8;  // onboard IMU + SHTC3
// The dev kit does not route the IMU's interrupt to the ESP (INT1 is unconnected, INT2 ends
// at test point TP2). So shake-to-wake here works by waking twice a second to ask the IMU
// whether it saw motion. To get the real thing, solder a wire from TP2 to GPIO0 and set
// kPinImuInt = 0 (kImuIntOutput is already 2).
constexpr int kPinImuInt = -1;
constexpr int kImuIntOutput = 2;
constexpr int kImuQuarterTurns = 0;

constexpr int kPinBtnMode = 3;            // the one button: short = next look, double = colour, long = brightness, hold 2 s = off
constexpr int kPinBtnPower = -1;

constexpr int kPinVbat = -1;
constexpr float kVbatDivider = 2.0f;
constexpr int kPinChgStat = -1;

// The dev kit's own LEDs. The RGB one (WS2812) either copies the matrix or shows debug
// colours; the red one is a heartbeat in debug mode only. Serial 'l' switches (see main.cpp).
constexpr int kPinStatusRgb = 2;          // strapping pin, but only an output to the LED's data input
constexpr int kPinStatusLed = 7;          // plain red LED, high = on

constexpr bool kWaitForSerial = true;     // 1.5 s pause so the boot messages are visible in the monitor
constexpr bool kStatsDefault = true;
#endif

constexpr int kNumLeds = kLedW * kLedH;
constexpr bool kHasImu = kPinSda >= 0;

// Brightness steps (fraction of full PWM). These LEDs are far brighter than a dark venue
// needs: 8 % already reads clearly under a desk lamp. The current limiter applies on top.
constexpr float kBrightness[] = {0.03f, 0.08f, 0.20f};
constexpr int kNumBrightness = sizeof(kBrightness) / sizeof(kBrightness[0]);
constexpr int kDefaultBrightness = 1;
#if defined(BOARD_REVA)
constexpr int kDefaultLook = 3;  // Show::kClub; used until a look has been chosen and saved
#else
constexpr int kDefaultLook = 0;  // Show::kRipple
#endif
// At these levels the LEDs' 8-bit PWM only has a handful of steps, so fades would look
// stepped. Each pixel is alternated between neighbouring PWM values over 2^bits frames
// (125 frames/s) to fill in the steps in between. 0 = off, 1 = half steps, 2 = quarter steps.
// If a steady dim colour seems to shimmer, drop this to 1.
constexpr int kDitherBits = 2;

// Onboard status LEDs at start-up: 0 = off, 1 = sync (RGB LED copies the matrix),
// 2 = debug (RGB LED shows what the firmware thinks is going on). The last choice made
// with serial 'l' is remembered. The red LED blinks as a heartbeat in mode 2 only.
constexpr int kStatusDefault = 1;

// Shake-to-wake: while off, the IMU's accelerometer keeps watch (wake-on-motion); when it
// trips, the firmware looks for a deliberate shake (4 swings in ~1 s) before switching on.
constexpr bool kShakeToWake = kHasImu;
constexpr uint32_t kShakePollMs = 500;    // only without an interrupt pin: how often to ask the IMU
// Switch off by itself after this long lying still in a quiet room (0 = never). Without an IMU,
// after this long with no music and a quiet room. Skipped
// while a computer is connected over USB.
constexpr int kAutoOffMinutes = 15;
constexpr float kAutoOffQuietDb = -55.0f; // "quiet" = below this level, dBFS (about 65 dB SPL)

// Battery thresholds, mV at the cell, measured with the LEDs running (so they include sag).
constexpr int kBattLowMv = 3500;       // dim to the lowest brightness + red corner blink
constexpr int kBattCutoffMv = 3300;    // switch off (the pack's protection IC cuts at ~2.8-3.0 V; stay above it)
constexpr int kBattResumeMv = 3600;    // refuse to switch on below this unless charging

constexpr bool wakeCapable(int pin) { return pin >= 0 && pin <= 5; }
constexpr bool strapping(int pin) { return pin == 2 || pin == 8 || pin == 9; }

// Pins that bring the device back from power-off (deep sleep). All are "wake on low".
constexpr uint64_t wakeBit(int pin) { return wakeCapable(pin) ? 1ULL << (pin & 63) : 0ULL; }
constexpr uint64_t kButtonMask = wakeBit(kPinBtnMode) | wakeBit(kPinBtnPower);
constexpr uint64_t kImuIntMask = kPinImuInt >= 0 ? 1ULL << (kPinImuInt & 63) : 0ULL;

static_assert(kNumLeds <= 144, "raise Show::kMax for a bigger matrix");
static_assert(kButtonMask != 0, "at least one button must be on GPIO0-5, or the band cannot be switched on again");
static_assert(kPinBtnPower < 0 || wakeCapable(kPinBtnPower), "power button must be on GPIO0-5 to wake from deep sleep");
static_assert(kPinImuInt < 0 || wakeCapable(kPinImuInt), "IMU interrupt must be on GPIO0-5 to wake from deep sleep");
static_assert(kImuIntOutput == 1 || kImuIntOutput == 2, "kImuIntOutput is 1 or 2");
static_assert(kPinVbat < 0 || kPinVbat <= 4, "battery sense must be on an ADC1 pin (GPIO0-4)");
// GPIO9 is allowed for MODE: held at reset it selects USB download mode, which RevA uses on purpose.
static_assert((!strapping(kPinBtnMode) || kPinBtnMode == 9) && !strapping(kPinBtnPower), "a held button on a strapping pin stops the chip booting");
static_assert(!strapping(kPinLedEnable) && !strapping(kPinMicDout) && !strapping(kPinImuInt) && !strapping(kPinChgStat),
              "this signal can be low at reset; keep it off GPIO2/8/9");
static_assert(kPinStatusLed < 0 || !strapping(kPinStatusLed), "a plain LED loads the pin at reset; keep it off GPIO2/8/9");
static_assert(kPinSda != 9 && kPinScl != 9, "GPIO9 low at reset = download mode; keep I2C off it");

}  // namespace board
