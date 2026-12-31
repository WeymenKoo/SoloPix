// Real-time onset + beat detector for SoloPix.
//
// Portable C++ (no Arduino deps) so the same code runs on the ESP32-C3 and on a PC
// test harness fed with recorded audio.
//
// Pipeline, once per 8 ms hop (16 kHz, 128 samples):
//   1. 512-point real FFT in fixed point (block floating point; the C3 has no FPU).
//   2. 24 log-spaced bands, 40 Hz - 7.5 kHz, in dB (so everything is volume-invariant).
//   3. SuperFlux onset strength: rise in each band vs. the max of its neighbours two
//      frames ago. Vocals, vibrato and synth pitch glides don't register as hits.
//   4. Adaptive peak picking -> onsets (full band, plus low/mid/high groups).
//   5. Tempo: autocorrelation of the onset envelope (~4 s), comb over beat multiples,
//      smoothed by an HMM over tempo so it doesn't jump around.
//   6. Beat phase: cumulative-score tracker (BTrack-style) predicts the next beat one
//      period ahead, so beats fire on time with zero detection latency.
//   7. Confidence: how well recent beats coincided with real hits. Visuals lean on the
//      predicted beat when it's high and on raw hits when it's low.
//   8. Flywheel: when the kick and bass that were there go away (a breakdown, a verse that is
//      mostly vocals, a synth section with no thump, a build-up), hold the beat grid that was
//      established instead of letting the remaining sounds pull it around, the way a listener
//      keeps the beat in their head. Released as soon as the low end comes back.
#pragma once
#include <stdint.h>

namespace beat {

constexpr int kSampleRate = 16000;
constexpr int kFftSize = 512;
constexpr int kHop = 128;
constexpr float kFps = float(kSampleRate) / kHop;  // 125 frames/s
constexpr int kBands = 24;
constexpr int kHist = 512;   // onset history for tempo, ~4.1 s
constexpr int kMinLag = 37;  // ~203 BPM
constexpr int kMaxLag = 136; // ~55 BPM
constexpr int kTempoStates = kMaxLag - kMinLag + 1;
constexpr int kTempoEvery = 16;  // re-estimate tempo every 128 ms

// Tuning knobs. Defaults were tuned with CMA-ES on ~1000 clips (GTZAN + Free Music Archive
// electronic/pop/hip-hop) passed through a mic/room/crowd simulation; see README.md section 10.
struct Params {
  float alpha = 0.808f;           // cumulative-score memory (higher = steadier, slower to re-lock)
  float eta = 4.55f;             // how strictly beats must be one period apart
  float tempoCenter = 123.6f;   // tempo prior centre, BPM
  float tempoWidth = 1.054f;      // tempo prior width, octaves
  float tempoDrift = 0.016f;     // allowed tempo change per update, octaves
  float wLow = 0.343f, wMid = 1.0f, wHigh = 0.772f;  // band-group weights in the onset envelope
  float gateDb = 60.0f;         // bands this far below the loudest are ignored
  float pickK = 1.5f;           // onset threshold, in mean-abs-deviations
  int leadFrames = 2;           // fire visual beats this many 8 ms frames early
  float confTau = 6.79f;         // confidence EMA, in beats
  float confScale = 2.0f;       // a hit of this many x the typical onset counts as full confidence
  // Flywheel (not tuned by CMA-ES; set from tools/sim/kickless_test.py, 2026-12-09).
  float flyDropDb = 12.0f;      // low end this many dB under its groove level -> hold the grid (0 = off)
  float flyHold = 0.7f;         // 0..1: how much the held grid replaces the live onsets while holding
  float flyMinConf = 0.0f;      // only start holding a grid this trusted (confidence 0..1)
};

struct Frame {
  float onset = 0;            // full-band onset strength
  float low = 0, mid = 0, high = 0;  // per-group onset strength
  bool isOnset = false;       // peak-picked hit, full band (reported 1 frame late)
  bool lowHit = false, midHit = false, highHit = false;
  float onsetNorm = 0;        // strength of this onset relative to recent typical, ~1 = normal hit
  bool beat = false;          // predicted beat (fired Params::leadFrames early for the lights)
  float bpm = 120;
  float periodFrames = 62.5f;
  float confidence = 0;       // 0..1
  float beatPhase = 0;        // 0 at beat, rises to ~1 before the next
  float flywheel = 0;         // 0..1: the kick has gone and the beat grid is being held
  float levelDb = -120;       // RMS dBFS of this hop
  uint32_t beatCount = 0;
};

class PeakPicker {
 public:
  PeakPicker(float k, float minGapFrames) : k_(k), minGap_(minGapFrames) {}
  // Feed value for frame t; returns true if frame t-1 was a peak (strength in *peak).
  bool push(float v, float *peak, float *norm);

 private:
  float k_, minGap_;
  float prev1_ = 0, prev2_ = 0;
  float mean_ = 0, dev_ = 0.1f;
  int n_ = 0;
  int sinceLast_ = 100000;
};

class BeatDetector {
 public:
  explicit BeatDetector(const Params &p = Params());
  // samples: kHop mono samples, 24-bit signed audio in int32.
  void process(const int32_t *samples, Frame &out);
  // Move the beat grid by half a beat: for a listener to correct an off-beat lock by hand.
  void nudgeHalfBeat();

 private:
  void spectrum(float *bandDb);
  void updateTempo();
  void setPeriod(float p);
  uint32_t csAt(int64_t t) const { return cs_[t & (kHist - 1)]; }
  void predictNextBeat();

  // audio
  int32_t ring_[kFftSize] = {};
  int ringPos_ = 0;
  int32_t re_[kFftSize / 2], im_[kFftSize / 2];
  int bandLo_[kBands + 1];
  bool isLow_[kBands], isHigh_[kBands];
  int nLow_ = 0, nMid_ = 0, nHigh_ = 0;
  float prevDb_[3][kBands] = {};

  int64_t t_ = 0;  // frame counter

  // onsets
  Params p_;
  uint32_t alphaQ16_, oneMinusAlphaQ16_;
  PeakPicker pickFull_{1.5f, 0.09f * kFps};
  PeakPicker pickLow_{1.8f, 0.07f * kFps};
  PeakPicker pickMid_{1.8f, 0.07f * kFps};
  PeakPicker pickHigh_{1.8f, 0.05f * kFps};

  // tempo
  float env_[kHist] = {};  // onset envelope ring
  int16_t envQ_[kHist] = {};  // same, x64 as integers, for the tempo autocorrelation
  float tempoProb_[kTempoStates];
  float tempoPrior_[kTempoStates];
  static constexpr int kTransBand = 17;  // tempo can move +-8 lag steps per update
  float trans_[kTempoStates][kTransBand];
  float bpm_ = 120;
  int tempoStage_ = 0, tempoN_ = 0;  // updateTempo() runs in 4 slices, one per frame

  // beat tracking
  float period_ = 0;
  uint32_t w_[2 * kMaxLag + 8];  // log-gaussian transition weight by distance, Q15
  uint32_t cs_[kHist] = {};      // cumulative score ring, Q10
  int64_t nextBeat_ = -1;
  int64_t lastBeat_ = -1;
  bool havePrediction_ = false;
  int64_t emitAt_ = -1, lastEmit_ = -1;
  int64_t confCheckAt_ = -1;
  float conf_ = 0;
  float emaOnset_ = 1.0f;
  // flywheel
  float lowShare_ = 0, shareRef_ = 0, fly_ = 0;
  bool flyOn_ = false;
  float flyPhase_ = 0;     // held grid: beats since the last held beat (fractional clock)
  bool kickBand_[kBands];  // bands under ~125 Hz: kick and bass fundamentals only
  uint32_t beatCount_ = 0;
};

}  // namespace beat
