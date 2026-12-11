// ICM-42670-P 6-axis IMU (I2C 0x68; pins and mounting rotation come from Board.h).
// Reads accel + gyro and turns them into things the light show can use, and handles
// shake-to-wake (wake-on-motion in the chip + a shake check in firmware).
#pragma once
#include <stdint.h>

struct Motion {
  float ax = 0, ay = 0, az = 1;  // acceleration, g
  float gx = 0, gy = 0, gz = 0;  // rotation rate, deg/s
  float energy = 0;              // 0..1 smoothed "how hard are you dancing"
  float tiltX = 0, tiltY = 0;    // gravity direction, -1..1 (for colour/position effects)
  bool flick = false;            // sharp punch/flick this frame
  float flickStrength = 0;       // g above threshold
  bool shake = false;            // deliberate shake completed (used to wake from standby)
  bool healthy = false;          // I2C reads reliable lately; effects ignore motion otherwise
};

// "Flick": the wearer deliberately shaking the band, which the show answers with a white
// blink. It is three swings of at least kFlickG (gravity removed) inside 0.8 s, not one.
// Chosen 2026-12-09 from public wrist-accelerometer recordings of people dancing (three
// zumba classes, 100 Hz, dominant wrist; Berlin & Van Laerhoven, "Detecting Leisure
// Activities with Dense Motif Discovery", UbiComp 2012), run through this same code:
//   one swing over 1.6 g (the original rule)   64-74 per minute: constant, drowned the beat
//   one swing over 3 g                         14-17 per minute
//   one swing over 4 g                         4-6 per minute
//   three swings over 2.5 g in 0.8 s           2-4 per minute   <- this
// A single threshold can't do it: hard dancing reaches 4 g routinely. A quick deliberate
// shake (about 4 Hz, a few cm) reaches 3-5 g on every swing. Feed it at the IMU task's 100 Hz.
constexpr float kFlickG = 2.5f;
struct FlickDetector {
  static constexpr float kRearmG = 1.0f;  // must fall below this between swings
  static constexpr int kSwings = 3, kWindow = 80, kLockout = 50;  // samples at 100 Hz
  bool feed(float linG) {
    tick_++;
    if (armed_ && linG > kFlickG) {
      armed_ = false;
      t2_ = t1_; t1_ = t0_; t0_ = tick_;  // times of the last three swings
      if (t0_ - t2_ <= (uint32_t)kWindow && tick_ - last_ >= (uint32_t)kLockout) {
        last_ = tick_;
        t0_ = t1_ = 0;  // these swings are spent
        return true;
      }
    } else if (linG < kRearmG) {
      armed_ = true;
    }
    return false;
  }

 private:
  bool armed_ = true;
  uint32_t tick_ = 100000, t0_ = 0, t1_ = 0, t2_ = 0, last_ = 0;
};

// A deliberate shake = 4 strong swings inside 1.2 s. Works on |acceleration| alone, so it
// needs no orientation or settling time. Platform-free (also used by tools/sim).
struct ShakeDetector {
  static constexpr float kSwingG = 0.8f;    // | |a| - 1 g | above this counts as a swing...
  static constexpr float kRearmG = 0.4f;    // ...once it has dropped below this in between
  static constexpr int kSwings = 4;
  static constexpr uint32_t kWindowMs = 1200;
  bool feed(float accelMagG, uint32_t nowMs) {
    float dev = accelMagG > 1.0f ? accelMagG - 1.0f : 1.0f - accelMagG;
    if (armed_ && dev > kSwingG) {
      armed_ = false;
      if (n_ == 0 || nowMs - first_ > kWindowMs) { n_ = 0; first_ = nowMs; }
      if (++n_ >= kSwings) { n_ = 0; return true; }
    } else if (dev < kRearmG) {
      armed_ = true;
    }
    return false;
  }
  int swings() const { return n_; }

 private:
  bool armed_ = true;
  int n_ = 0;
  uint32_t first_ = 0;
};

class Imu {
 public:
  bool begin();  // false if the chip doesn't answer or won't take its configuration
  bool ok() const { return ok_; }
  // Runs the IMU in its own low-priority task at 100 Hz, so a slow or failed I2C transfer
  // can never stall the audio loop. Call latest() from the main loop.
  void startTask();
  void latest(Motion &m);  // copy of the newest reading; flick and shake are reported once
  void update(Motion &m);  // one read + processing (used by the task)
  uint8_t whoAmI() const { return who_; }

  // Stand still for 0.3 s: checks gravity reads ~1 g, the gyro is quiet and the bus is clean.
  struct SelfTest { bool pass; float accelG; float gyroDps; uint32_t errors; const char *verdict; };
  SelfTest selfTest();

  // ---- power-off support
  // Everything off (microamps). No shake-to-wake.
  void sleep();
  // Accelerometer only, low-power 25 Hz, wake-on-motion armed (and routed to the INT pin if
  // Board.h has one). Returns false if the chip didn't accept it. womConfig gets the readback.
  bool armWake(uint8_t *womConfig = nullptr);
  // After waking from deep sleep, before begin(): did the chip flag motion since armWake()?
  bool motionFlagged();
  // After waking from deep sleep, before begin(): watch the accelerometer for a deliberate
  // shake. Returns as soon as one completes, or false after quietMs without a swing / maxMs in total.
  bool confirmShake(uint32_t quietMs, uint32_t maxMs);

  uint32_t errors_ = 0, reads_ = 0, reinits_ = 0;
  int sclIdle_ = -1, sdaIdle_ = -1, sdaAfter_ = -1;

 private:
  bool configure();
  volatile bool ok_ = false;
  volatile bool paused_ = false;
  uint8_t who_ = 0;
  float gravX_ = 0, gravY_ = 0, gravZ_ = 1;  // low-passed accel = gravity estimate
  float energy_ = 0;
  int backoff_ = 0;
  int badData_ = 0;
  float health_ = 1.0f;
  FlickDetector flickDet_;
  ShakeDetector shakeDet_;
  Motion shared_;
  volatile uint32_t flickCount_ = 0, shakeCount_ = 0;
  uint32_t flickSeen_ = 0, shakeSeen_ = 0;
  static void taskFn(void *arg);
};
