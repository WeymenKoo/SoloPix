#include "Imu.h"

#include <Arduino.h>
#include <driver/i2c.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "Board.h"

namespace {

const uint8_t kAddr = 0x68;
const int kSda = board::kPinSda, kScl = board::kPinScl;
const uint32_t kHz = 400000;

// ICM-42670-P registers (bank 0)
const uint8_t REG_MCLK_RDY = 0x00;       // bit3: internal clock running (needed for MREG access)
const uint8_t REG_SIGNAL_PATH_RESET = 0x02;
const uint8_t REG_INT_CONFIG = 0x06;     // INT1: bit2 latched, bit1 push-pull, bit0 active-high. INT2: bits 5:3
const uint8_t REG_ACCEL_DATA_X1 = 0x0B;  // accel X/Y/Z then gyro X/Y/Z, big-endian int16
const uint8_t REG_PWR_MGMT0 = 0x1F;      // bit7 LP clock, bit4 idle, 3:2 gyro mode, 1:0 accel mode
const uint8_t REG_GYRO_CONFIG0 = 0x20;
const uint8_t REG_ACCEL_CONFIG0 = 0x21;
const uint8_t REG_ACCEL_CONFIG1 = 0x24;  // bits 6:4 low-power averaging
const uint8_t REG_WOM_CONFIG = 0x27;     // bit1 compare with previous sample, bit0 enable
const uint8_t REG_INT_SOURCE0 = 0x2B, REG_INT_SOURCE1 = 0x2C;  // routed to INT1 (SOURCE1 bits 2:0 = WoM Z/Y/X)
const uint8_t REG_INT_SOURCE3 = 0x2D, REG_INT_SOURCE4 = 0x2E;  // routed to INT2
const uint8_t REG_INTF_CONFIG1 = 0x36;   // bit3 I3C_SDR_EN, bit2 I3C_DDR_EN, bits1:0 CLKSEL
const uint8_t REG_INT_STATUS2 = 0x3B;    // bits 2:0 = WoM X/Y/Z seen (cleared by reading)
const uint8_t REG_WHO_AM_I = 0x75;
const uint8_t REG_BLK_SEL_W = 0x79, REG_MADDR_W = 0x7A, REG_M_W = 0x7B;  // window into bank MREG1
const uint8_t MREG1_ACCEL_WOM_X_THR = 0x4B;  // then Y, Z. 1 LSB = 1/256 g
const uint8_t WHO_AM_I_ICM42670P = 0x67;

const uint8_t kOdr200 = 0x08, kOdr25 = 0x0B;
const uint8_t kWomThreshold = 128;  // 0.5 g change between two samples 40 ms apart: a shake or a knock, not a walk

const float kAccelLsbPerG = 2048.0f;    // +-16 g
const float kGyroLsbPerDps = 16.4f;     // +-2000 dps

const i2c_port_t kPort = I2C_NUM_0;
bool gBusUp = false;

bool writeReg(uint8_t reg, uint8_t val) {
  uint8_t b[2] = {reg, val};
  return i2c_master_write_to_device(kPort, kAddr, b, 2, pdMS_TO_TICKS(5)) == ESP_OK;
}

bool readRegs(uint8_t reg, uint8_t *buf, int n) {
  return i2c_master_write_read_device(kPort, kAddr, &reg, 1, buf, n, pdMS_TO_TICKS(3)) == ESP_OK;
}

// With retries. Until I3C is switched off the chip drops about half of all transfers.
bool retryW(uint8_t reg, uint8_t v) {
  for (int i = 0; i < 50; i++) {
    if (writeReg(reg, v)) return true;
    delay(2);
  }
  return false;
}
bool retryR(uint8_t reg, uint8_t *v) {
  for (int i = 0; i < 50; i++) {
    if (readRegs(reg, v, 1)) return true;
    delay(2);
  }
  return false;
}
// Write, then read back and compare. A setting that silently didn't stick is how an IMU
// ends up "present but dead", so every configuration write goes through this.
bool setReg(uint8_t reg, uint8_t v) {
  for (int i = 0; i < 5; i++) {
    uint8_t r = ~v;
    if (retryW(reg, v) && retryR(reg, &r) && r == v) return true;
    delay(2);
  }
  return false;
}
bool writeMreg1(uint8_t reg, uint8_t v) {
  bool ok = retryW(REG_BLK_SEL_W, 0x00) && retryW(REG_MADDR_W, reg) && retryW(REG_M_W, v);
  delayMicroseconds(20);
  return ok;
}

// Returns its error count; an SDA line that the IMU is still holding low is released first.
void busInit(int *sclIdle = nullptr, int *sdaIdle = nullptr, int *sdaAfter = nullptr) {
  if (gBusUp || !board::kHasImu) return;  // no IMU: every caller sees "bus not up"
  // Bus recovery: the IMU isn't reset with the ESP, so a transfer cut off by a reset can
  // leave it holding SDA low. Clock SCL until it lets go, then send a STOP.
  pinMode(kSda, INPUT_PULLUP);
  pinMode(kScl, INPUT_PULLUP);
  delayMicroseconds(10);
  if (sclIdle) *sclIdle = digitalRead(kScl);
  if (sdaIdle) *sdaIdle = digitalRead(kSda);
  pinMode(kScl, OUTPUT_OPEN_DRAIN);
  for (int i = 0; i < 9 && !digitalRead(kSda); i++) {
    digitalWrite(kScl, LOW); delayMicroseconds(5);
    digitalWrite(kScl, HIGH); delayMicroseconds(5);
  }
  pinMode(kSda, OUTPUT_OPEN_DRAIN);
  digitalWrite(kSda, LOW); delayMicroseconds(5);
  digitalWrite(kScl, HIGH); delayMicroseconds(5);
  digitalWrite(kSda, HIGH); delayMicroseconds(5);  // STOP
  if (sdaAfter) *sdaAfter = digitalRead(kSda);
  i2c_config_t cfg = {};
  cfg.mode = I2C_MODE_MASTER;
  cfg.sda_io_num = kSda;
  cfg.scl_io_num = kScl;
  cfg.sda_pullup_en = GPIO_PULLUP_ENABLE;
  cfg.scl_pullup_en = GPIO_PULLUP_ENABLE;
  cfg.master.clk_speed = kHz;
  gBusUp = i2c_param_config(kPort, &cfg) == ESP_OK && i2c_driver_install(kPort, I2C_MODE_MASTER, 0, 0, 0) == ESP_OK;
}

inline float clamp01(float v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }

}  // namespace

bool Imu::begin() {
  busInit(&sclIdle_, &sdaIdle_, &sdaAfter_);
  if (!gBusUp) return ok_ = false;
  // The chip powers up with I3C enabled, and in that mode it NACKs or garbles roughly half of
  // plain I2C transfers (worse when they come back-to-back). Until I3C is off, every access
  // needs retries: soft-reset, then clear I3C_SDR_EN/I3C_DDR_EN in INTF_CONFIG1.
  // Measured on the dev kit: ~50 % failures before, 0 / 600 after, at 100 and 400 kHz.
  uint8_t w = 0;
  if (!retryR(REG_WHO_AM_I, &w)) return ok_ = false;
  who_ = w;
  if (w != WHO_AM_I_ICM42670P) return ok_ = false;
  retryW(REG_SIGNAL_PATH_RESET, 0x10);  // SOFT_RESET_DEVICE_CONFIG (also undoes any wake-on-motion setup)
  delay(5);
  return ok_ = configure();
}

// Everything the running show needs. Also used to recover a chip that lost its settings.
bool Imu::configure() {
  uint8_t ic = 0;
  if (!retryR(REG_INTF_CONFIG1, &ic) || !setReg(REG_INTF_CONFIG1, ic & ~0x0C)) return false;
  // +-2000 dps @ 200 Hz, +-16 g @ 200 Hz, both in low-noise mode.
  bool cfg = setReg(REG_WOM_CONFIG, 0x00) && setReg(REG_GYRO_CONFIG0, kOdr200) && setReg(REG_ACCEL_CONFIG0, kOdr200) &&
             setReg(REG_PWR_MGMT0, 0x0F);
  delay(50);  // gyro start-up
  return cfg;
}

void Imu::update(Motion &m) {
  m.flick = false;
  m.flickStrength = 0;
  m.shake = false;
  if (!ok_ || paused_) return;
  if (backoff_ > 0) { backoff_--; return; }
  uint8_t b[12];
  bool good = readRegs(REG_ACCEL_DATA_X1, b, 12);
  int16_t v[6] = {};
  if (good) {
    for (int i = 0; i < 6; i++) v[i] = (int16_t)((b[2 * i] << 8) | b[2 * i + 1]);
    // A sensor that is switched off reports -32768 (or all zeros): the bus works but the
    // data is garbage. Treat as a failed read, and after 0.3 s of it put the settings back.
    bool dead = (v[0] == 0 && v[1] == 0 && v[2] == 0) || v[0] == -32768 || v[1] == -32768 || v[2] == -32768;
    if (dead) {
      good = false;
      if (++badData_ >= 3) {  // each bad read is followed by a 100 ms back-off
        badData_ = 0;
        reinits_++;
        configure();
      }
    } else {
      badData_ = 0;
    }
  }
  // Health: EMA of the failure rate. Above ~10% the readings can't be trusted (the
  // breadboard rig shows corrupted bits alongside NACKs), so motion effects switch off.
  health_ += ((good ? 1.0f : 0.0f) - health_) * 0.02f;
  m.healthy = health_ > 0.9f;
  if (!good) {
    errors_++;
    backoff_ = 10;  // skip ~100 ms, then retry
    return;
  }
  reads_++;
  m.ax = v[0] / kAccelLsbPerG; m.ay = v[1] / kAccelLsbPerG; m.az = v[2] / kAccelLsbPerG;
  m.gx = v[3] / kGyroLsbPerDps; m.gy = v[4] / kGyroLsbPerDps; m.gz = v[5] / kGyroLsbPerDps;

  // Gravity = slow low-pass of acceleration (~0.3 s); the rest is your movement.
  gravX_ += (m.ax - gravX_) * 0.03f;
  gravY_ += (m.ay - gravY_) * 0.03f;
  gravZ_ += (m.az - gravZ_) * 0.03f;
  float lx = m.ax - gravX_, ly = m.ay - gravY_, lz = m.az - gravZ_;
  float lin2 = lx * lx + ly * ly + lz * lz;  // g^2
  // Tilt in the LED matrix's frame (the IMU may be mounted rotated on the PCB).
  switch (board::kImuQuarterTurns & 3) {
    case 1: m.tiltX = -gravY_; m.tiltY = gravX_; break;
    case 2: m.tiltX = -gravX_; m.tiltY = -gravY_; break;
    case 3: m.tiltX = gravY_; m.tiltY = -gravX_; break;
    default: m.tiltX = gravX_; m.tiltY = gravY_; break;
  }

  // Dance energy: blend of linear acceleration and rotation, smoothed over ~1 s.
  float rot = (fabsf(m.gx) + fabsf(m.gy) + fabsf(m.gz)) / 600.0f;  // ~1 at vigorous waving
  float inst = clamp01(0.5f * sqrtf(lin2) + 0.5f * rot);
  energy_ += (inst - energy_) * 0.01f;
  m.energy = clamp01(energy_ * 2.0f);

  // Flick: a deliberate quick shake (see FlickDetector in Imu.h).
  const float lin = sqrtf(lin2);
  const bool flick = flickDet_.feed(lin);
  if (!m.healthy) { m.energy = 0; return; }
  if (flick) {
    m.flick = true;
    m.flickStrength = lin - kFlickG;
  }
  m.shake = shakeDet_.feed(sqrtf(m.ax * m.ax + m.ay * m.ay + m.az * m.az), millis());
}

Imu::SelfTest Imu::selfTest() {
  SelfTest r = {false, 0, 0, 0, "not found"};
  if (!ok_) return r;
  uint32_t e0 = errors_, n0 = reads_;
  float sumG = 0, maxGyro = 0;
  int n = 0;
  for (int i = 0; i < 30; i++) {
    delay(10);
    Motion m;
    latest(m);
    sumG += sqrtf(m.ax * m.ax + m.ay * m.ay + m.az * m.az);
    maxGyro = fmaxf(maxGyro, fmaxf(fabsf(m.gx), fmaxf(fabsf(m.gy), fabsf(m.gz))));
    n++;
  }
  r.accelG = sumG / n;
  r.gyroDps = maxGyro;
  r.errors = errors_ - e0;
  bool fresh = reads_ - n0 >= 20;  // the task really is delivering ~100 samples/s
  if (!fresh || r.errors) r.verdict = "FAULT: reads failing";
  else if (r.accelG < 0.85f || r.accelG > 1.15f || r.gyroDps > 20.0f) r.verdict = "moving, or FAULT if it was lying still";
  else { r.pass = true; r.verdict = "PASS"; }
  return r;
}

// ---- power-off support ----

void Imu::sleep() {
  if (!ok_) return;
  paused_ = true;  // the task stops touching the bus on its next pass
  delay(25);
  setReg(REG_WOM_CONFIG, 0x00);
  setReg(REG_PWR_MGMT0, 0x00);  // accel + gyro off
}

bool Imu::armWake(uint8_t *womConfig) {
  if (womConfig) *womConfig = 0;
  busInit();
  if (!gBusUp) return false;
  if (!ok_) {  // not initialised in this boot (we were woken, decided it wasn't a shake, going back to sleep)
    uint8_t w = 0;
    if (!retryR(REG_WHO_AM_I, &w) || w != WHO_AM_I_ICM42670P) return false;
  }
  paused_ = true;
  delay(25);
  uint8_t r = 0;
  bool good = setReg(REG_WOM_CONFIG, 0x00);
  // Thresholds live in bank MREG1, reachable only while the chip's clock runs: idle bit on, sensors off.
  good = good && setReg(REG_PWR_MGMT0, 0x10);
  for (int i = 0; i < 20; i++) {
    delay(1);
    if (retryR(REG_MCLK_RDY, &r) && (r & 0x08)) break;
  }
  for (int a = 0; a < 3; a++) good = good && writeMreg1(MREG1_ACCEL_WOM_X_THR + a, kWomThreshold);
  // Interrupt pin (if the board has one): latched, push-pull, active LOW, so one "wake on low"
  // setting on the ESP covers the buttons and the IMU alike. Only wake-on-motion drives it.
  uint8_t intCfg = 0b110;
  if (board::kImuIntOutput == 2) {
    good = good && setReg(REG_INT_CONFIG, intCfg << 3) && setReg(REG_INT_SOURCE3, 0) && setReg(REG_INT_SOURCE4, 0x07) &&
           setReg(REG_INT_SOURCE0, 0) && setReg(REG_INT_SOURCE1, 0);
  } else {
    good = good && setReg(REG_INT_CONFIG, intCfg) && setReg(REG_INT_SOURCE0, 0) && setReg(REG_INT_SOURCE1, 0x07) &&
           setReg(REG_INT_SOURCE3, 0) && setReg(REG_INT_SOURCE4, 0);
  }
  // Accelerometer alone at 25 Hz in low-power mode (2x averaging), gyro off.
  uint8_t c1 = 0;
  good = good && setReg(REG_ACCEL_CONFIG0, kOdr25) && retryR(REG_ACCEL_CONFIG1, &c1) && setReg(REG_ACCEL_CONFIG1, c1 & ~0x70);
  good = good && setReg(REG_PWR_MGMT0, 0x02);
  delay(90);                     // two samples, so "previous sample" exists
  retryR(REG_INT_STATUS2, &r);   // clear anything already latched
  retryW(REG_WOM_CONFIG, 0x03);  // compare with previous sample + enable, in one write
  r = 0;
  retryR(REG_WOM_CONFIG, &r);
  if (womConfig) *womConfig = r;
  return good && (r & 0x01);
}

bool Imu::motionFlagged() {
  busInit();
  uint8_t r = 0;
  for (int i = 0; i < 3; i++)
    if (readRegs(REG_INT_STATUS2, &r, 1)) return r & 0x07;
  return false;
}

bool Imu::confirmShake(uint32_t quietMs, uint32_t maxMs) {
  busInit();
  if (!gBusUp) return false;
  // Full-rate accelerometer for the check (it starts within ~10 ms).
  if (!setReg(REG_WOM_CONFIG, 0x00) || !setReg(REG_ACCEL_CONFIG0, kOdr200) || !setReg(REG_PWR_MGMT0, 0x03)) return false;
  delay(15);
  ShakeDetector det;
  uint32_t t0 = millis(), lastSwing = t0;
  int seen = 0;
  while (millis() - t0 < maxMs && millis() - lastSwing < quietMs) {
    uint8_t b[6];
    if (readRegs(REG_ACCEL_DATA_X1, b, 6)) {
      float a[3];
      for (int i = 0; i < 3; i++) a[i] = (int16_t)((b[2 * i] << 8) | b[2 * i + 1]) / kAccelLsbPerG;
      if (det.feed(sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]), millis())) return true;
      if (det.swings() != seen) { seen = det.swings(); lastSwing = millis(); }
    }
    delay(10);
  }
  return false;
}

// ---- background task ----
namespace {
portMUX_TYPE gImuMux = portMUX_INITIALIZER_UNLOCKED;
}

void Imu::taskFn(void *arg) {
  Imu *self = (Imu *)arg;
  TickType_t last = xTaskGetTickCount();
  for (;;) {
    Motion m;
    taskENTER_CRITICAL(&gImuMux);
    m = self->shared_;
    taskEXIT_CRITICAL(&gImuMux);
    self->update(m);
    taskENTER_CRITICAL(&gImuMux);
    bool f = m.flick, s = m.shake;
    m.flick = false;
    m.shake = false;
    self->shared_ = m;
    if (f) self->flickCount_++;
    if (s) self->shakeCount_++;
    taskEXIT_CRITICAL(&gImuMux);
    vTaskDelayUntil(&last, pdMS_TO_TICKS(10));
  }
}

void Imu::startTask() {
  if (!ok_) return;
  xTaskCreate(taskFn, "imu", 3072, this, 1, nullptr);  // below the Arduino loop (prio 1 too, but it yields)
}

void Imu::latest(Motion &m) {
  taskENTER_CRITICAL(&gImuMux);
  m = shared_;
  uint32_t fc = flickCount_, sc = shakeCount_;
  taskEXIT_CRITICAL(&gImuMux);
  m.flick = fc != flickSeen_;
  flickSeen_ = fc;
  m.shake = sc != shakeSeen_;
  shakeSeen_ = sc;
}
