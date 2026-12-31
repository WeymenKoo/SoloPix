#include "BeatDetector.h"

#include <math.h>
#include <string.h>

#if defined(ESP_PLATFORM)
#include <esp_timer.h>
#define PROF_NOW() ((uint32_t)esp_timer_get_time())
#else
#define PROF_NOW() 0u
#endif

namespace beat {
uint32_t gProf[6];
}
#define PROF(i, t0)                                      \
  do {                                                   \
    uint32_t _n = PROF_NOW();                            \
    if (_n - (t0) > gProf[i]) gProf[i] = _n - (t0);      \
    (t0) = _n;                                           \
  } while (0)

namespace beat {

namespace {

constexpr int kCsShift = 10;  // cumulative score is Q10

// ---- fixed-point FFT ----
// Block floating point: data is kept under 2^28 before each stage, twiddles are Q31
// and products use the high half of a 32x32 multiply (one `mulh` on RISC-V).
constexpr int kTwN = 1024;  // twiddle resolution = largest FFT we run
int32_t gTwCos[kTwN / 2], gTwSin[kTwN / 2];
uint16_t gBitrev256[256], gBitrev1024[1024];
int16_t gHann[kFftSize];  // Q15
bool gTablesReady = false;

void makeBitrev(uint16_t *t, int n) {
  int bits = 0;
  while ((1 << bits) < n) bits++;
  for (int i = 0; i < n; i++) {
    int r = 0;
    for (int b = 0; b < bits; b++)
      if (i & (1 << b)) r |= 1 << (bits - 1 - b);
    t[i] = r;
  }
}

void initTables() {
  if (gTablesReady) return;
  for (int k = 0; k < kTwN / 2; k++) {
    double a = 2.0 * 3.14159265358979323846 * k / kTwN;
    double c = cos(a) * 2147483648.0, s = sin(a) * 2147483648.0;
    gTwCos[k] = c >= 2147483647.0 ? 2147483647 : (int32_t)llround(c);
    gTwSin[k] = s >= 2147483647.0 ? 2147483647 : (int32_t)llround(s);
  }
  makeBitrev(gBitrev256, 256);
  makeBitrev(gBitrev1024, 1024);
  for (int i = 0; i < kFftSize; i++) {
    double w = 0.5 - 0.5 * cos(2.0 * 3.14159265358979323846 * i / (kFftSize - 1));
    gHann[i] = (int16_t)lround(w * 32767);
  }
  gTablesReady = true;
}

// 10*log10(p) for p > 0 without soft-float maths functions (~0.02 dB error).
float fastDb(uint64_t p) {
  if (!p) return -300.0f;
  int msb = 63 - __builtin_clzll(p);
  uint32_t f = msb >= 16 ? (uint32_t)(p >> (msb - 16)) & 0xFFFF : (uint32_t)(p << (16 - msb)) & 0xFFFF;
  // log2(1+f) ~= f*(1.3466 - 0.3466 f), in Q16
  uint32_t corr = (uint32_t)((88252u - ((22714ull * f) >> 16)) * (uint64_t)f >> 16);
  int32_t log2q16 = (msb << 16) + (int32_t)corr;
  return log2q16 * (3.0103f / 65536.0f);
}

// Natural log of 1..kLnN, and exp(-x) on a grid, for the beat-tracker weight table.
constexpr int kLnN = 2 * kMaxLag + 8;
float gLn[kLnN];
constexpr int kExpN = 1024;
constexpr float kExpStep = 8.0f / kExpN;  // exp(-x) for x in [0, 8)
uint16_t gExpNeg[kExpN];
void initLnExp() {
  for (int d = 1; d < kLnN; d++) gLn[d] = logf((float)d);
  for (int i = 0; i < kExpN; i++) gExpNeg[i] = (uint16_t)(expf(-i * kExpStep) * 32767.0f);
}

inline int32_t mulq31(int32_t a, int32_t b) { return (int32_t)(((int64_t)a * b) >> 32); }
inline uint32_t iabs(int32_t v) { return v < 0 ? (uint32_t)(-v) : (uint32_t)v; }

uint32_t maxAbs(const int32_t *re, const int32_t *im, int n) {
  uint32_t mx = 0;
  for (int i = 0; i < n; i++) mx |= iabs(re[i]) | iabs(im[i]);  // OR: cheap upper bound
  return mx;
}

// In-place complex FFT, n = 256 or 1024. True spectrum = output * 2^return.
int fftFixed(int32_t *re, int32_t *im, int n, const uint16_t *bitrev) {
  for (int i = 0; i < n; i++) {
    int j = bitrev[i];
    if (j > i) {
      int32_t t = re[i]; re[i] = re[j]; re[j] = t;
      t = im[i]; im[i] = im[j]; im[j] = t;
    }
  }
  int exp = 0;
  for (int len = 2; len <= n; len <<= 1) {
    uint32_t mx = maxAbs(re, im, n);
    int sh = mx >= (1u << 28) ? 2 : (mx >= (1u << 27) ? 1 : 0);
    if (sh) {
      for (int i = 0; i < n; i++) { re[i] >>= sh; im[i] >>= sh; }
      exp += sh;
    }
    int half = len >> 1, step = kTwN / len;
    for (int i = 0; i < n; i += len) {
      for (int j = 0; j < half; j++) {
        int32_t wr = gTwCos[j * step], wi = -gTwSin[j * step];
        int a = i + j, b = a + half;
        int32_t tr = (mulq31(re[b], wr) - mulq31(im[b], wi)) << 1;
        int32_t ti = (mulq31(re[b], wi) + mulq31(im[b], wr)) << 1;
        re[b] = re[a] - tr; im[b] = im[a] - ti;
        re[a] += tr; im[a] += ti;
      }
    }
  }
  return exp;
}

// Shift left so the largest magnitude sits just under 2^27. Returns the shift.
int normalizeUp(int32_t *re, int32_t *im, int n) {
  uint32_t mx = maxAbs(re, im, n);
  if (!mx) return 0;
  int pre = 0;
  while ((mx << (pre + 1)) < (1u << 27) && pre < 30) pre++;
  if (pre)
    for (int i = 0; i < n; i++) { re[i] <<= pre; im[i] <<= pre; }
  return pre;
}

// exp(-0.5 z^2) for |z| in steps of 0.05, for the beat-prediction window.
float gGauss[101];
void initGauss() {
  for (int i = 0; i <= 100; i++) {
    float z = i * 0.05f;
    gGauss[i] = expf(-0.5f * z * z);
  }
}
inline float gauss(float z) {
  int i = (int)(fabsf(z) * 20.0f + 0.5f);
  return i > 100 ? 0.0f : gGauss[i];
}

}  // namespace

// ---------------------------------------------------------------------------

bool PeakPicker::push(float v, float *peak, float *norm) {
  // Decide whether the previous frame (prev1_) was a peak, using stats up to before it.
  bool hit = false;
  sinceLast_++;
  if (n_ >= 2) {
    float thr = mean_ + k_ * dev_ + 0.05f;
    float c = prev1_;
    if (c > thr && c >= prev2_ && c > v && sinceLast_ >= minGap_) {
      hit = true;
      sinceLast_ = 0;
      if (peak) *peak = c;
      if (norm) *norm = c / thr;
    }
    const float a = 1.0f / (0.5f * kFps);
    mean_ += a * (c - mean_);
    dev_ += a * (fabsf(c - mean_) - dev_);
  } else if (n_ == 1) {
    mean_ = prev1_;
  }
  prev2_ = prev1_;
  prev1_ = v;
  n_++;
  return hit;
}

// ---------------------------------------------------------------------------

BeatDetector::BeatDetector(const Params &p) : p_(p), pickFull_(p.pickK, 0.09f * kFps) {
  alphaQ16_ = (uint32_t)(p_.alpha * 65536.0f + 0.5f);
  if (alphaQ16_ > 65535) alphaQ16_ = 65535;
  oneMinusAlphaQ16_ = 65536 - alphaQ16_;
  initTables();
  initGauss();
  initLnExp();
  // Log-spaced band edges, 40 Hz .. 7.5 kHz, each at least one bin wide.
  const float binHz = float(kSampleRate) / kFftSize;
  float edges[kBands + 1];
  for (int i = 0; i <= kBands; i++) {
    edges[i] = 40.0f * powf(7500.0f / 40.0f, float(i) / kBands);
    bandLo_[i] = (int)lroundf(edges[i] / binHz);
    if (i > 0 && bandLo_[i] <= bandLo_[i - 1]) bandLo_[i] = bandLo_[i - 1] + 1;
  }
  for (int b = 0; b < kBands; b++) {
    isLow_[b] = edges[b + 1] <= 180.0f;
    kickBand_[b] = bandLo_[b + 1] * binHz <= 126.0f;  // bins up to 125 Hz
    isHigh_[b] = edges[b] >= 3000.0f;
    if (isLow_[b]) nLow_++;
    else if (isHigh_[b]) nHigh_++;
    else nMid_++;
  }
  // Tempo prior: log-gaussian around 125 BPM, wide (0.8 octave) so 70-200 BPM all work.
  for (int j = 0; j < kTempoStates; j++) {
    float bpm = 60.0f * kFps / (kMinLag + j);
    float z = log2f(bpm / p_.tempoCenter) / p_.tempoWidth;
    tempoPrior_[j] = expf(-0.5f * z * z);
    tempoProb_[j] = 1.0f / kTempoStates;
  }
  // Tempo HMM transition: tempo drifts slowly (gaussian in log-tempo, sigma 0.04 octave).
  float colSum[kTempoStates] = {};
  for (int i = 0; i < kTempoStates; i++)
    for (int k = 0; k < kTransBand; k++) {
      int j = i + k - kTransBand / 2;
      if (j < 0 || j >= kTempoStates) { trans_[i][k] = 0; continue; }
      float d = (log2f(float(kMinLag + j)) - log2f(float(kMinLag + i))) / p_.tempoDrift;
      trans_[i][k] = expf(-0.5f * d * d);
      colSum[j] += trans_[i][k];
    }
  for (int i = 0; i < kTempoStates; i++)
    for (int k = 0; k < kTransBand; k++) {
      int j = i + k - kTransBand / 2;
      if (j >= 0 && j < kTempoStates) trans_[i][k] /= colSum[j];
    }
  setPeriod(60.0f * kFps / 120.0f);
}

void BeatDetector::setPeriod(float p) {
  if (fabsf(p - period_) < 1e-3f) return;
  period_ = p;
  int n = sizeof(w_) / sizeof(w_[0]);
  const float lnP = logf(p);
  const float invStep = 1.0f / kExpStep;
  for (int d = 0; d < n; d++) {
    if (d == 0) { w_[d] = 0; continue; }
    float z = p_.eta * (gLn[d] - lnP);
    int idx = (int)(0.5f * z * z * invStep);
    w_[d] = idx >= kExpN ? 0 : gExpNeg[idx];  // Q15 exp(-z^2/2)
  }
}

void BeatDetector::spectrum(float *bandDb) {
  // A 512-point real FFT done as a 256-point complex FFT (even samples -> real,
  // odd -> imaginary), then split. Half the work of a full complex FFT.
  constexpr int M = kFftSize / 2;
  for (int n = 0; n < M; n++) {
    int32_t s0 = ring_[(ringPos_ + 2 * n) & (kFftSize - 1)];
    int32_t s1 = ring_[(ringPos_ + 2 * n + 1) & (kFftSize - 1)];
    re_[n] = (int32_t)(((int64_t)s0 * gHann[2 * n]) >> 15);
    im_[n] = (int32_t)(((int64_t)s1 * gHann[2 * n + 1]) >> 15);
  }
  int pre = normalizeUp(re_, im_, M);
  int exp = fftFixed(re_, im_, M, gBitrev256);

  // Split into X[k] for the bins we use.
  const int kMaxBin = bandLo_[kBands];
  static int32_t xr[kFftSize / 2], xi[kFftSize / 2];
  uint32_t mx = 0;
  for (int k = 1; k < kMaxBin; k++) {
    int32_t ar = re_[k], ai = im_[k];
    int32_t br = re_[M - k], bi = -im_[M - k];
    int32_t er = (ar >> 1) + (br >> 1), ei = (ai >> 1) + (bi >> 1);
    int32_t orr = (ai >> 1) - (bi >> 1), oi = (br >> 1) - (ar >> 1);
    int32_t c = gTwCos[2 * k], s = gTwSin[2 * k];  // angle 2*pi*k/512
    int32_t Xr = er + ((mulq31(orr, c) + mulq31(oi, s)) << 1);
    int32_t Xi = ei + ((mulq31(oi, c) - mulq31(orr, s)) << 1);
    xr[k] = Xr; xi[k] = Xi;
    mx |= iabs(Xr) | iabs(Xi);
  }
  // Power in integer maths: bring magnitudes under 2^15 so squares fit in 32 bits.
  int sh = 0;
  while ((mx >> sh) >= (1u << 15)) sh++;
  const float offsetDb = 6.0206f * (exp - pre + sh);
  for (int b = 0; b < kBands; b++) {
    uint64_t p = 0;
    for (int k = bandLo_[b]; k < bandLo_[b + 1]; k++) {
      int32_t r = xr[k] >> sh, i = xi[k] >> sh;
      p += (uint32_t)(r * r) + (uint32_t)(i * i);
    }
    float db = fastDb(p) + offsetDb;
    // Floor ~= 1e-12 in the prototype's [-1,1] units (2^46 scale).
    bandDb[b] = db < 18.4f ? 18.4f : db;
  }
}

void BeatDetector::process(const int32_t *samples, Frame &out) {
  // ---- audio in + level ----
  int64_t sum = 0;
  for (int i = 0; i < kHop; i++) {
    // Clamp to 24 bits: the maths below assumes it, and a glitching mic interface must not
    // be able to overflow it.
    int32_t s = samples[i];
    s = s > 8388607 ? 8388607 : (s < -8388608 ? -8388608 : s);
    ring_[ringPos_] = s;
    ringPos_ = (ringPos_ + 1) & (kFftSize - 1);
    sum += s;
  }
  int32_t mean = (int32_t)(sum / kHop);
  uint64_t sumSq = 0;
  for (int i = 0; i < kHop; i++) {
    int32_t d = (ring_[(ringPos_ - kHop + i) & (kFftSize - 1)] - mean) >> 4;  // 20-bit, square fits 40 bits
    sumSq += (uint64_t)((int64_t)d * d);
  }
  float rms = sqrtf((float)sumSq / kHop) * 16.0f / 8388608.0f;
  out.levelDb = 20.0f * log10f(rms + 1e-9f);

  uint32_t pt = PROF_NOW();
  // ---- spectral flux ----
  float L[kBands];
  spectrum(L);
  PROF(0, pt);
  float lmax = L[0];
  for (int b = 1; b < kBands; b++)
    if (L[b] > lmax) lmax = L[b];
  const float *ref = prevDb_[1];  // two frames ago (prevDb_[2] is the last frame)
  float fl = 0, fm = 0, fh = 0;
  if (t_ >= 2) {
    for (int b = 0; b < kBands; b++) {
      float r = ref[b];
      if (b > 0 && ref[b - 1] > r) r = ref[b - 1];
      if (b < kBands - 1 && ref[b + 1] > r) r = ref[b + 1];
      float d = L[b] - r;
      if (d < 0 || L[b] <= lmax - p_.gateDb) d = 0;  // ignore near-silent bands
      if (isLow_[b]) fl += d;
      else if (isHigh_[b]) fh += d;
      else fm += d;
    }
    fl /= nLow_; fm /= nMid_; fh /= nHigh_;
  }
  // ---- flywheel: has the low end (kick, bass) dropped well under its level in the groove? ----
  // Loudest band under ~125 Hz relative to the loudest band, in dB: near 0 with a kick and
  // bass playing, far below when only chords, vocals, hats or a riser are left. (The "low"
  // onset group reaches ~220 Hz because bins are 31 Hz wide, which takes in the chords.) The
  // reference is the track's own groove level, so a small speaker with no bass never triggers it.
  {
    float lowMax = -1000.0f;
    for (int b = 0; b < kBands; b++)
      if (kickBand_[b] && L[b] > lowMax) lowMax = L[b];
    const float share = lowMax - lmax;
    lowShare_ += (share - lowShare_) * 0.008f;  // ~1 s
    if (t_ < 2 * (int64_t)kFps) shareRef_ = lowShare_;
    else if (lowShare_ > shareRef_) shareRef_ += (lowShare_ - shareRef_) * 0.004f;   // up in ~2 s
    else shareRef_ += (lowShare_ - shareRef_) * (flyOn_ ? 0.000133f : 0.0004f);       // down in 60 s holding, else 20 s
    const float drop = shareRef_ - lowShare_;
    if (p_.flyDropDb <= 0) flyOn_ = false;
    else if (drop > p_.flyDropDb && (flyOn_ || conf_ >= p_.flyMinConf)) flyOn_ = true;
    else if (drop < p_.flyDropDb - 4.0f) flyOn_ = false;
    fly_ += ((flyOn_ ? 1.0f : 0.0f) - fly_) * (flyOn_ ? 0.01f : 0.1f);  // in over ~1 s, out in ~0.1 s
    // The held grid's clock, fractional so it doesn't drift by whole frames: restarted from
    // the last real beat while not holding, free-running at the last tempo while holding.
    if (fly_ < 0.05f) flyPhase_ = (lastBeat_ >= 0 && period_ > 0) ? (float)(t_ - lastBeat_) / period_ : 0.0f;
    else flyPhase_ += 1.0f / period_;
  }
  memmove(prevDb_[0], prevDb_[1], sizeof(prevDb_[0]) * 2);
  memcpy(prevDb_[2], L, sizeof(L));
  float o = (p_.wLow * fl + p_.wMid * fm + p_.wHigh * fh) / (p_.wLow + p_.wMid + p_.wHigh);
  out.onset = o; out.low = fl; out.mid = fm; out.high = fh;

  // ---- onsets ----
  float pk = 0, nrm = 0;
  out.isOnset = pickFull_.push(o, &pk, &nrm);
  out.onsetNorm = out.isOnset ? nrm : 0;
  out.lowHit = pickLow_.push(fl, nullptr, nullptr);
  out.midHit = pickMid_.push(fm, nullptr, nullptr);
  out.highHit = pickHigh_.push(fh, nullptr, nullptr);
  PROF(1, pt);

  // ---- tempo ----
  env_[t_ & (kHist - 1)] = o;
  {
    int32_t q = (int32_t)(o * 64.0f);
    envQ_[t_ & (kHist - 1)] = (int16_t)(q > 32767 ? 32767 : q);
  }
  // The tempo estimate costs ~12 ms on the C3, more than one 8 ms frame, so it is done in
  // four slices on consecutive frames. The answer arrives 24 ms later, which tempo doesn't notice.
  // Holding the grid: the tempo is frozen too (a breakdown doesn't change it, and the chords or
  // vocals left in it would pull the tempo model somewhere else by the time the kick returns).
  if (t_ >= 250 && (t_ - 250) % kTempoEvery == 0 && fly_ < 0.5f) tempoStage_ = 1;
  // A slice waits a frame if this frame will also run the beat prediction (2.4 ms), so the
  // two never land in the same frame.
  if (tempoStage_ && (havePrediction_ || t_ < (int64_t)(1.5f * kFps))) updateTempo();
  PROF(2, pt);

  // ---- cumulative score (fixed point, Q10) ----
  const int64_t t = t_;
  const float P = period_;
  // While holding, the score is fed the held grid (one strong hit per beat) in place of the
  // live onsets, so vocals or a riser can't drag the phase and the timing stays exact.
  float oc = o;
  if (fly_ > 0.05f) {
    float grid = 0;
    if (flyPhase_ >= 1.0f) { flyPhase_ -= 1.0f; grid = 4.0f * emaOnset_; }
    const float h = fly_ * p_.flyHold;
    oc = (1.0f - h) * o + h * grid;
  }
  uint32_t oq = (uint32_t)((oc > 60.0f ? 60.0f : oc) * (1 << kCsShift));
  int64_t lo = (int64_t)floorf(t - 2 * P), hi = (int64_t)floorf(t - P / 2);
  uint32_t c;
  if (lo >= 0) {
    uint32_t best = 0;
    for (int64_t v = lo; v < hi; v++) {
      uint32_t s = (csAt(v) * w_[t - v]) >> 15;
      if (s > best) best = s;
    }
    c = (uint32_t)(((uint64_t)oq * oneMinusAlphaQ16_ + (uint64_t)best * alphaQ16_) >> 16);
  } else {
    c = oq;
  }
  cs_[t & (kHist - 1)] = c;
  PROF(3, pt);

  // ---- beat prediction + confidence ----
  emaOnset_ = 0.999f * emaOnset_ + 0.001f * o;
  out.beat = false;
  const int lead = p_.leadFrames;
  if (t >= (int64_t)(1.5f * kFps)) {
    if (!havePrediction_) {
      predictNextBeat();
      emitAt_ = nextBeat_ - lead;  // flash early to cancel the analysis window's delay
      if (emitAt_ <= t) emitAt_ = t + 1;
    }
    if (havePrediction_ && t == nextBeat_) {
      lastBeat_ = t;
      havePrediction_ = false;
      beatCount_++;
    }
  }
  if (emitAt_ >= 0 && t >= emitAt_) {
    out.beat = true;
    lastEmit_ = t;
    confCheckAt_ = t + lead + 3;
    emitAt_ = -1;
  }
  // Confidence: EMA over beats of "was there a strong hit within +-3 frames of the flash
  // target?" Evaluated 3 frames late so hits landing just after it count too.
  if (t == confCheckAt_) {
    float hit = 0;
    for (int64_t k = t - 6; k <= t; k++) {
      float e = env_[k & (kHist - 1)];
      if (e > hit) hit = e;
    }
    hit /= (emaOnset_ * p_.confScale + 1e-6f);
    if (hit > 1) hit = 1;
    if (fly_ < 0.5f) conf_ += (hit - conf_) / p_.confTau;  // holding: no kick to check against
  }
  PROF(4, pt);

  out.bpm = bpm_;
  out.periodFrames = period_;
  out.confidence = conf_;
  out.flywheel = fly_;
  out.beatCount = beatCount_;
  out.beatPhase = lastEmit_ < 0 ? 0 : fminf((t - lastEmit_) / period_, 1.5f);
  t_++;
}

void BeatDetector::nudgeHalfBeat() {
  if (lastBeat_ < 0) return;
  // The score's memory of where beats fall is what holds the phase, so move that memory too.
  const int half = (int)(period_ * 0.5f + 0.5f);
  for (int64_t v = t_ - 1; v > t_ - (kHist - half) && v - half >= 0; v--) cs_[v & (kHist - 1)] = csAt(v - half);
  lastBeat_ += lastBeat_ + half < t_ ? half : half - (int64_t)(period_ + 0.5f);
  havePrediction_ = false;
  emitAt_ = -1;
  confCheckAt_ = -1;
}

void BeatDetector::predictNextBeat() {
  // Simulate the cumulative score forward with no new onsets; the next beat is where
  // that projected score, weighted by a window around "last beat + one period", peaks.
  const int64_t t = t_;
  const float P = period_;
  const int L = (int)(P * 1.5f);
  static uint32_t fut[3 * kMaxLag];  // index k = u - t
  const int64_t base = lastBeat_ >= 0 ? lastBeat_ : t;
  const float invSig = 3.0f / P;
  float bestScore = 0;
  int bestK = -1;
  for (int k = 1; k < L; k++) {
    int64_t u = t + k;
    int64_t lo = (int64_t)floorf(u - 2 * P), hi = (int64_t)floorf(u - P / 2);
    uint32_t best = 0;
    if (lo >= 0) {
      for (int64_t v = lo; v < hi; v++) {
        uint32_t cv = v <= t ? csAt(v) : fut[v - t];
        uint32_t s = (cv * w_[u - v]) >> 15;
        if (s > best) best = s;
      }
    }
    fut[k] = (uint32_t)(((uint64_t)best * alphaQ16_) >> 16);
    float sc = (float)fut[k] * gauss(((float)(u - base) - P) * invSig);
    if (sc > bestScore) { bestScore = sc; bestK = k; }
  }
  nextBeat_ = bestK > 0 ? t + bestK : (int64_t)(base + P);
  if (nextBeat_ < t + 1) nextBeat_ = t + 1;
  havePrediction_ = true;
}

void BeatDetector::updateTempo() {
  // Autocorrelation of the last ~4 s of onset envelope, via FFT -> |X|^2 -> FFT.
  constexpr int N = 1024;
  static int32_t re[N], im[N];
  static float sc[kTempoStates];
  static float total;
  const int n = tempoN_;
  const int stage = tempoStage_;
  tempoStage_ = stage < 4 ? stage + 1 : 0;
  if (stage == 1) {
  tempoN_ = t_ + 1 < kHist ? (int)(t_ + 1) : kHist;
  const int n = tempoN_;
  int32_t sum = 0;
  for (int i = 0; i < n; i++) sum += envQ_[(t_ - n + 1 + i) & (kHist - 1)];
  const int32_t mean = sum / n;
  for (int i = 0; i < N; i++) {
    if (i < n) {
      int32_t v = envQ_[(t_ - n + 1 + i) & (kHist - 1)] - mean;
      re[i] = v > 1023 ? 1023 : (v < -1023 ? -1023 : v);
    } else {
      re[i] = 0;  // zero-pad: makes lags 0..511 a linear (not circular) autocorrelation
    }
    im[i] = 0;
  }
  normalizeUp(re, im, N);
  fftFixed(re, im, N, gBitrev1024);
  return;
  }
  if (stage == 2) {
  uint32_t mx = maxAbs(re, im, N);
  int sh = 0;
  while ((mx >> sh) >= (1u << 13)) sh++;
  for (int i = 0; i < N; i++) {
    int32_t r = re[i] >> sh, q = im[i] >> sh;
    re[i] = r * r + q * q;
    im[i] = 0;
  }
  normalizeUp(re, im, N);
  fftFixed(re, im, N, gBitrev1024);  // real & even input: forward FFT == inverse up to scale
  return;
  }
  if (stage == 3) {
  const int32_t *ac = re;
  float ac0 = (float)ac[0] + 1e-9f;
  total = 0;
  static const float wts[4] = {1.0f, 0.5f, 0.33f, 0.25f};
  for (int j = 0; j < kTempoStates; j++) {
    int l = kMinLag + j;
    float s = 0;
    for (int m = 1; m <= 4; m++) {
      int cidx = m * l;
      if (cidx + 1 < n) {
        int32_t a = ac[cidx - 1];
        if (ac[cidx] > a) a = ac[cidx];
        if (ac[cidx + 1] > a) a = ac[cidx + 1];
        s += wts[m - 1] * (float)a;
      }
    }
    s /= ac0;
    if (s < 0) s = 0;
    sc[j] = s * tempoPrior_[j];
    total += sc[j];
  }
  return;
  }

  float np[kTempoStates];
  float norm = 0;
  int best = 0;
  for (int i = 0; i < kTempoStates; i++) {
    float p = 0;
    for (int k = 0; k < kTransBand; k++) {
      int j = i + k - kTransBand / 2;
      if (j >= 0 && j < kTempoStates) p += trans_[i][k] * tempoProb_[j];
    }
    p *= (total > 0 ? sc[i] / total : 0) + 1e-3f;
    np[i] = p;
    norm += p;
  }
  for (int i = 0; i < kTempoStates; i++) {
    tempoProb_[i] = np[i] / norm;
    if (tempoProb_[i] > tempoProb_[best]) best = i;
  }
  // Sub-frame period: fit a parabola through the comb scores around the winner.
  float lag = (float)(kMinLag + best);
  if (best > 0 && best < kTempoStates - 1) {
    float a = sc[best - 1] / (tempoPrior_[best - 1] + 1e-9f);
    float b = sc[best] / (tempoPrior_[best] + 1e-9f);
    float c = sc[best + 1] / (tempoPrior_[best + 1] + 1e-9f);
    float den = a - 2 * b + c;
    if (den < -1e-6f) {
      float d = 0.5f * (a - c) / den;
      if (d > 0.5f) d = 0.5f;
      if (d < -0.5f) d = -0.5f;
      lag += d;
    }
  }
  // Only re-tune when it moves meaningfully, so the weight table isn't rebuilt constantly.
  if (fabsf(lag - period_) > 0.1f) setPeriod(lag);
  bpm_ = 60.0f * kFps / period_;
}

}  // namespace beat
