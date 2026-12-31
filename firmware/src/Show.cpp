#include "Show.h"

#include <math.h>

// Note: the ESP32-C3 has no FPU. A float multiply costs ~1 us and expf/sinf 17-200 us,
// so everything per-pixel here uses lookup tables and plain arithmetic only.

namespace {

inline float clamp01(float v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }

inline float smoothstep(float a, float b, float x) {
  float t = clamp01((x - a) / (b - a));
  return t * t * (3 - 2 * t);
}

// exp(-x) for x in [0, 8), 256 steps.
float gExpNeg[256];
bool gTables = false;
void initTables() {
  if (gTables) return;
  for (int i = 0; i < 256; i++) gExpNeg[i] = expf(-i * (8.0f / 256));
  gTables = true;
}
inline float expNeg(float x) {
  int i = (int)(x * 32.0f);
  return i >= 256 ? 0.0f : (i < 0 ? 1.0f : gExpNeg[i]);
}

// Cheap sine: 0..1 phase -> -1..1, parabola approximation (fine for a breathing glow).
inline float sinTurn(float ph) {
  ph -= floorf(ph);
  float x = ph < 0.5f ? ph * 4 - 1 : 3 - ph * 4;  // triangle -1..1
  return x * (1.5f - 0.5f * x * x);               // soften the corners
}

// h, s, v in 0..1 -> linear RGB 0..1
void hsv(float h, float s, float v, float &r, float &g, float &b) {
  h -= floorf(h);
  float h6 = h * 6;
  int i = (int)h6;
  float f = h6 - i;
  float p = v * (1 - s), q = v * (1 - s * f), t = v * (1 - s * (1 - f));
  switch (i) {
    case 0: r = v; g = t; b = p; break;
    case 1: r = q; g = v; b = p; break;
    case 2: r = p; g = v; b = t; break;
    case 3: r = p; g = q; b = v; break;
    case 4: r = t; g = p; b = v; break;
    default: r = v; g = p; b = q; break;
  }
}

// Perceptual -> PWM. LEDs are linear; eyes aren't, so fades need gamma to look smooth.
// Output is PWM x 256 (see RGB16).
inline uint16_t toPwm(float v, float scale255) {
  v = clamp01(v);
  float g = v * v * (0.6f + 0.4f * v);  // ~gamma 2.3
  return (uint16_t)(g * scale255 * 256.0f + 0.5f);
}

const float kDt = 1.0f / beat::kFps;

}  // namespace

float Show::rand01() {
  rng_ ^= rng_ << 13;
  rng_ ^= rng_ >> 17;
  rng_ ^= rng_ << 5;
  return (rng_ & 0xFFFFFF) / 16777216.0f;
}

const char *Show::modeName(int m) {
  static const char *const names[kNumModes] = {"ripple", "orb", "penlight", "club"};
  return m >= 0 && m < kNumModes ? names[m] : "?";
}

const char *Show::patternName(int p) {
  static const char *const names[kNumPatterns] = {"ring", "in-ring", "sweep", "quad", "spin", "flash", "wash"};
  return p >= 0 && p < kNumPatterns ? names[p] : "?";
}

// The director. A show that does the same thing on every beat is boring inside a minute, so
// while the beat is locked the music look is re-rolled every phrase (8 or 16 beats):
//   pattern   what a beat looks like: ring out, ring in, a bar sweeping across (direction turns
//             each beat), diagonal quadrants trading places, a rotating wedge, a plain flash,
//             or "wash": eight beats of slow colour with no pulsing at all, as a breather
//   palette   mostly one colour across the whole matrix (mono, 45 %) or a smooth gradient
//             across it (40 %); sometimes the hue stepping every 4 beats (flow, 10 %); rarely
//             two opposite colours alternating (duo, 5 %). White accents in all of them.
//   half-time every other beat only hinted at; more likely the faster the track
// and, less often, a surprise: the last beat of a phrase goes dark and the next one hits harder.
// Separately, update() watches for the big moments:
//   breakdown  the kick drum has been gone for a couple of seconds: the look calms down
//   hush       the music was turned right down (a DJ talking, a pause before the drop): dim,
//              waiting; when the level comes back there is a white blink straight away
//   the drop   the kick returns after either: white flash, the colours scramble for half a
//              beat (the only time they do), and a new phrase starts on that beat.
// Nothing here flashes faster than the beat itself (no strobing).
void Show::newPhrase(bool afterDrop) {
  phraseBeat_ = 0;
  int p;
  do {
    float r = rand01();
    p = r < 0.07f ? kWash : (int)(rand01() * kWash);  // wash 7 %, the rest share equally
    if (p >= kNumPatterns) p = kRing;
  } while (p == pattern_ || (afterDrop && p == kWash));
  pattern_ = p;
  phraseLen_ = (p == kWash || rand01() < 0.25f) ? 8 : 16;
  float r = rand01();
  palette_ = r < 0.45f ? kMono : (r < 0.85f ? kGradient : (r < 0.95f ? kFlow : kDuo));
  dir_ = (int)(rand01() * 8) & 7;
  gradDir_ = (int)(rand01() * 8) & 7;
  // 0.33 s per beat = 180 BPM: often half-time. 0.6 s = 100 BPM: never.
  float pHalf = 0.30f * clamp01((0.6f - periodSec_) / 0.27f);
  half_ = !afterDrop && rand01() < pHalf;
}

void Show::setMode(int m) {
  mode_ = ((m % kNumModes) + kNumModes) % kNumModes;
  hit_ = fmaxf(hit_, 0.5f);  // a blip so the button press is visible even in silence
  sinceOnset_ = 0;
}

void Show::begin(const PixelPos *layout, int n, int gridW, int gridH) {
  initTables();
  n_ = n > kMax ? kMax : n;
  gridW_ = gridW;
  gridH_ = gridH;
  float cx = 0, cy = 0;
  for (int i = 0; i < n_; i++) { cx += layout[i].x; cy += layout[i].y; }
  cx /= n_; cy /= n_;
  float rmax = 1e-6f;
  for (int i = 0; i < n_; i++) {
    float dx = layout[i].x - cx, dy = layout[i].y - cy;
    r_[i] = sqrtf(dx * dx + dy * dy);
    if (r_[i] > rmax) rmax = r_[i];
  }
  float half = 1e-6f;  // half-extent of the longer axis
  for (int i = 0; i < n_; i++) {
    half = fmaxf(half, fmaxf(fabsf(layout[i].x - cx), fabsf(layout[i].y - cy)));
  }
  for (int i = 0; i < n_; i++) {
    r_[i] /= rmax;
    x_[i] = (layout[i].x - cx) / half;
    y_[i] = (layout[i].y - cy) / half;
    ang_[i] = atan2f(y_[i], x_[i]) * 0.1591549f + 0.5f;
    float xy = x_[i] * y_[i];
    quad_[i] = fabsf(xy) < 1e-4f ? 2 : (xy > 0 ? 0 : 1);
  }
}

void Show::motion(const Motion &m) {
  energy_ = m.healthy ? m.energy : 0.0f;
  tilt_ = m.healthy ? m.tiltX : 0.0f;
  tiltY_ = m.healthy ? m.tiltY : 0.0f;
  flick_ = m.healthy && m.flick;
}

void Show::update(const beat::Frame &f, float dt) {
  (void)dt;  // fixed frame rate; decay factors below assume kDt
  // Everything that counts time is kept small: a float that only ever grows stops moving
  // after a day or two (8 ms no longer registers against a large number), which would
  // freeze the idle breathing on a band left plugged in. 400 s is a whole number of cycles
  // of everything that reads time_.
  time_ += kDt;
  if (time_ >= 400.0f) time_ -= 400.0f;
  if (sinceBeat_ < 1000.0f) sinceBeat_ += kDt;
  if (sinceOnset_ < 1000.0f) sinceOnset_ += kDt;
  periodSec_ = f.periodFrames / beat::kFps;

  // Is there anything to react to? The detector is deliberately volume-independent, so on
  // steady noise (a silent room's mic hiss, a fan) it still reports ~6 "hits" a second and a
  // confident "beat". Two tests, either one opens the gate:
  //   - it is loud (above about 75 dB SPL): any venue, always open;
  //   - the onset envelope has spikes well above its own average (music at room volume is
  //     10x or more) AND it is at least audible, above about 57 dB SPL. The level floor is
  //     needed because a real quiet room measured 2026-12-09 (-75 to -80 dBFS) is as spiky
  //     as music, 5-20x: small clicks and creaks stand out against near-silence.
  onsetMean_ += (f.onset - onsetMean_) * 0.002f;                         // ~4 s
  onsetPeak_ = f.onset > onsetPeak_ ? f.onset : onsetPeak_ * 0.996f;    // ~2 s release
  levelPeak_ = f.levelDb > levelPeak_ ? f.levelDb : levelPeak_ - 0.1f;  // 12 dB/s release
  levelAvg_ += (fmaxf(f.levelDb, -120.0f) - levelAvg_) * 0.08f;        // ~0.1 s average
  if (onsetPeak_ > 5.0f * onsetMean_) crest_ = true;
  else if (onsetPeak_ < 3.8f * onsetMean_) crest_ = false;
  listening_ = levelPeak_ > -45.0f || (crest_ && levelPeak_ > kGateFloorDb);
  const bool beat = f.beat && listening_, isOnset = f.isOnset && listening_;
  const bool lowHit = f.lowHit && listening_, highHit = f.highHit && listening_;

  // Trust the beat grid only once beats have been landing on real hits.
  float target = listening_ ? smoothstep(0.45f, 0.75f, f.confidence) : 0.0f;
  beatWeight_ += (target - beatWeight_) * 0.016f;  // ~0.5 s

  frame_++;
  if (sinceLow_ < 1000.0f) sinceLow_ += kDt;
  if (sinceDrop_ < 1000.0f) sinceDrop_ += kDt;
  // Hush: after at least 8 s of music, the level falls 18 dB or the gate closes for 0.6 s.
  // The music level is remembered (and not updated while quiet) so the return is recognised.
  const bool quiet = !listening_ || levelPeak_ < musicLevel_ - 18.0f;
  if (listening_ && !quiet) {
    if (musicSecs_ < 60.0f) musicSecs_ += kDt;
    musicLevel_ = musicSecs_ < 1.0f ? levelPeak_ : musicLevel_ + (levelPeak_ - musicLevel_) * 0.002f;
  }
  if (!hush_) {
    quietFor_ = (variety_ && musicSecs_ > 8.0f && quiet) ? quietFor_ + kDt : 0.0f;
    if (quietFor_ > 0.6f) {
      hush_ = true;
      hushFor_ = 0;
      hushFloor_ = levelAvg_;
      returnFor_ = openFor_ = 0;
    }
    if (!listening_ && quietFor_ == 0) musicSecs_ = 0;  // silence without music before it: nothing to wait for
  } else {
    hushFor_ += kDt;
    // The music is back only if it is clearly louder than the hush was: the 0.1 s average at
    // least 6 dB over the quietest moment of the hush, for 0.12 s, near the music's old level.
    // In a quiet room the gate opens for a moment on a click or on fan noise (measured
    // 2026-12-09: about 3 % of the time), and before this rule every such moment counted as
    // the music returning: a white blink and a drop with the colour scramble, every ~15 s.
    hushFloor_ = fminf(hushFloor_, levelAvg_);
    const bool rising = listening_ && levelPeak_ > musicLevel_ - 10.0f && levelAvg_ > hushFloor_ + 6.0f;
    returnFor_ = rising ? returnFor_ + kDt : 0.0f;
    openFor_ = listening_ ? openFor_ + kDt : 0.0f;
    if (hushFor_ > 60.0f || !variety_) {  // it isn't coming back: forget it
      hush_ = false;
      musicSecs_ = 0;
    } else if (returnFor_ < 0.12f && openFor_ > 4.0f) {
      // Something has been playing for 4 s but never got clearly louder (music barely above
      // the room noise): leave the hush quietly, with no blink and no drop.
      hush_ = false;
      musicSecs_ = 0;
    } else if (returnFor_ >= 0.12f) {
      // It's back. Blink now, and prime the drop so the first kick sets it off, whether
      // that is this instant or after an eight-bar build-up. The next hush needs 8 s of
      // music again, so the room's noise can't cycle hush -> return -> hush.
      hush_ = false;
      musicSecs_ = 0;
      returns_++;
      hitWhite_ = fmaxf(hitWhite_, 0.8f);
      hit_ = 1.0f;
      bloom_ = 1.0f;
      primed_ = 30.0f;
      sinceDrop_ = 100.0f;
    }
  }
  if (!listening_ && !hush_) sinceLow_ = 0;  // music starting from nothing is not a drop
  // Kick history (~6 s memory): a breakdown is a kick that was there and went away. Music that
  // never had one (or a small speaker that can't reproduce it) must not sit in "calm" forever,
  // which is what halved the beat pulses before 2026-12-09.
  kicks_ *= 0.99867f;  // exp(-dt/6)
  if (primed_ > 0) primed_ -= kDt;
  if (lowHit && kicks_ < 30.0f) kicks_ += 1.0f;
  if (lowHit) {
    // The drop: the kick is back after a breakdown or a hush.
    // Not during a hush: a faint kick heard through the turned-down music isn't the moment.
    if (variety_ && !hush_ && (calm_ > 0.6f || primed_ > 0) && sinceDrop_ > 8.0f) {
      drops_++;
      primed_ = 0;
      dropFlash_ = 1.0f;
      glitch_ = 0.5f * periodSec_;
      sinceDrop_ = 0;
      hue_ += 0.33f;
      newPhrase(true);
    }
    sinceLow_ = 0;
  }
  float calmTarget = (variety_ && (listening_ || hush_)) ? fmaxf(hush_ ? 1.0f : 0.0f, smoothstep(1.5f, 3.5f, sinceLow_) * clamp01((kicks_ - 1.5f) * 0.67f)) : 0.0f;
  calm_ += (calmTarget - calm_) * (calmTarget > calm_ ? 0.02f : 0.2f);  // eases in, snaps out

  if (beat) {
    beats_++;
    sinceBeat_ = 0;
    const bool locked = beatWeight_ > 0.5f;
    float amp = beatWeight_;
    if (variety_ && locked && mode_ != kClub) {  // Club treats every beat the same: no director
      const bool wasBlack = blackBeat_;
      blackBeat_ = false;
      if (++phraseBeat_ >= phraseLen_) {
        newPhrase(false);
        if (wasBlack) {  // the beat after a dark one hits harder
          hitWhite_ = fmaxf(hitWhite_, 0.7f);
          bloom_ = 1.0f;
        }
      } else if (phraseBeat_ == phraseLen_ - 1 && pattern_ != kWash && rand01() < 0.12f + 0.10f * energy_) {
        blackBeat_ = true;  // sometimes: the last beat of the phrase goes dark
      }
      if (half_ && (phraseBeat_ & 1)) amp *= 0.45f;
      if (pattern_ == kWash) amp *= 0.15f;
      if (blackBeat_) amp = 0;
      if (pattern_ == kSweep || pattern_ == kSpin) dir_ = (dir_ + (pattern_ == kSpin ? 1 : 3)) & 7;
      switch (palette_) {
        case kDuo: hue_ += 0.5f; break;
        case kFlow: if (beats_ % 4 == 0) hue_ += 0.13f; break;
        default: break;  // mono, gradient: the colour holds for the phrase
      }
    } else {
      blackBeat_ = false;
      // Colour steps every 4 beats when locked: gives the show a sense of bars/phrases.
      if (locked && beats_ % 4 == 0) hue_ += 0.13f;
    }
    // Breakdown: calmer, but the beat keeps pulsing (the detector holds the grid while the kick
    // is gone, so these beats are still where a listener feels them).
    amp *= 1.0f - 0.2f * calm_;
    beatAmp_ = amp;
    pulse_ = fmaxf(pulse_, amp);
  }
  if (!variety_ || beatWeight_ < 0.3f) blackBeat_ = false;  // lock lost: never stay dark
  black_ += ((blackBeat_ ? 1.0f : 0.0f) - black_) * 0.25f;
  if (isOnset) {
    const float gap = sinceOnset_;
    sinceOnset_ = 0;
    float strength = clamp01(0.25f + 0.35f * f.onsetNorm);
    // When locked, raw hits are small accents; when not, they *are* the show.
    float amt = strength * (1.0f - 0.75f * beatWeight_);
    // No kick (vocal verse, synth section, breakdown, build-up): whatever is leading becomes
    // the show. Its notes and syllables drive the light at full strength on top of the held
    // beat, at most one accent per 0.2 s so a fast arpeggio reads as a pulse, not a flicker.
    const float lead = fmaxf(f.flywheel, calm_);
    if (lead > 0.01f) {
      const float leadAmt = gap >= 0.2f ? strength : 0.3f * strength;
      amt += lead * (leadAmt - amt);
    }
    hit_ = fmaxf(hit_, amt);
    if (f.onsetNorm > 2.0f) hitWhite_ = fmaxf(hitWhite_, clamp01((f.onsetNorm - 2.0f) * 0.5f));
  }
  // Every kick lights the whole matrix, locked or not. The kick is the one thing nearby
  // talking can't imitate (speech has almost nothing below 150 Hz), so this keeps the light
  // visibly tied to the music even while the beat grid is being pulled around by voices:
  // with talking as loud as the music, beats that got a visible jump went from 68 % to 74 %
  // (tools/sim/react_report.py).
  if (lowHit) bloom_ = fmaxf(bloom_, 0.8f + 0.2f * (1 - beatWeight_));
  // Your own moves: a punch/flick fires a white burst and kicks the colour round.
  if (flick_) {
    // A white blink in every look. It no longer changes the colour or outshines the beat.
    hit_ = fmaxf(hit_, 0.8f);
    if (mode_ != kPenlight) {
      hitWhite_ = fmaxf(hitWhite_, 0.8f);
      bloom_ = fmaxf(bloom_, 0.7f);
    }
    flick_ = false;
  }
  if (highHit) {
    int nSpark = 1 + (int)(1.5f * energy_);  // dance harder -> a little more glitter
    for (int k = 0; k < nSpark; k++) {
      int i = (int)(rand01() * n_);
      if (i < n_) sparkle_[i] = fmaxf(sparkle_[i], 0.5f + 0.5f * rand01());
    }
  }

  // Club look. Its swell follows the beat grid once locked, kicks before that, with a soft attack.
  {
    const float ph = sinceBeat_ / periodSec_;
    if (highHit && !lowHit && (beatWeight_ < 0.5f || (ph > 0.25f && ph < 0.85f))) {
      // A hat between beats: the two outer pixels nearest this direction and its opposite.
      static const float kX[6] = {1, 0.866f, 0.5f, 0, -0.5f, -0.866f}, kY[6] = {0, 0.5f, 0.866f, 1, 0.866f, 0.5f};
      hatStep_ = (hatStep_ + 1) % 6;
      int a = 0, b = 0;
      float hi = -10, lo = 10;
      for (int i = 0; i < n_; i++) {
        const float c = x_[i] * kX[hatStep_] + y_[i] * kY[hatStep_];
        if (c > hi) { hi = c; a = i; }
        if (c < lo) { lo = c; b = i; }
      }
      glint_[a] = glint_[b] = 0.5f;
    }
    for (int i = 0; i < n_; i++) glint_[i] = glint_[i] > 0.01f ? glint_[i] * 0.905f : 0;  // exp(-dt/0.08)
    const float want = fmaxf(pulse_, (1.0f - beatWeight_) * 0.7f * bloom_);
    swell_ += (want - swell_) * (want > swell_ ? 0.40f : 0.16f);
    barPos_ += kDt / (4.0f * periodSec_);
    if (barPos_ >= 1) barPos_ -= 1;
    updatePalette(beat);
  }

  // Decays. The beat flash scales with tempo so it always "breathes" with the track.
  pulse_ *= expNeg(kDt / (0.28f * periodSec_));
  hit_ *= 0.9231f;       // exp(-dt/0.10)
  hitWhite_ *= 0.8752f;  // exp(-dt/0.06)
  bloom_ *= 0.9355f;     // exp(-dt/0.12)
  dropFlash_ *= 0.9481f; // exp(-dt/0.15)
  if (glitch_ > 0) glitch_ -= kDt;
  for (int i = 0; i < n_; i++)
    if (sparkle_[i] > 0.004f) sparkle_[i] *= 0.8521f;  // exp(-dt/0.05)
    else sparkle_[i] = 0;

  // Slow drift so nothing ever looks static; faster when there's no beat to step on.
  hue_ += kDt * (0.004f + 0.02f * (1 - beatWeight_));
  if (hue_ > 1) hue_ -= 1;

  // Orb: rolls "downhill" as you tilt your wrist. Accelerometers read +1 g on the axis
  // pointing up, so downhill is the negative of the reading. ~0.15 s smoothing.
  float tx = fmaxf(-1.0f, fminf(1.0f, -1.6f * tilt_)), ty = fmaxf(-1.0f, fminf(1.0f, -1.6f * tiltY_));
  orbX_ += (0.8f * tx - orbX_) * 0.05f;
  orbY_ += (0.8f * ty - orbY_) * 0.05f;
}

void Show::render(RGB16 *out, float maxBrightness) {
  const float scale = maxBrightness * 255.0f;
  switch (mode_) {
    case kOrb: renderOrb(out, scale); break;
    case kPenlight: renderPenlight(out, scale); break;
    case kClub: renderClub(out, scale); break;
    default: renderRipple(out, scale); break;
  }
}

// A glowing ball you steer by tilting; it swells on the beat and blooms on kicks.
void Show::renderOrb(RGB16 *out, float scale) {
  float idle = smoothstep(0.6f, 2.5f, sinceOnset_);
  float floorV = 0.02f + idle * 0.05f * (0.5f + 0.5f * sinTurn(time_ * 0.25f));
  float size = 0.30f + 0.30f * pulse_ + 0.25f * bloom_ + 0.15f * energy_;  // radius, in half-widths
  float inv = 1.0f / (size * size);
  float core = clamp01(0.55f + 0.45f * fmaxf(pulse_, hit_));
  float sat = (1.0f - 0.7f * hitWhite_) * (1.0f - dropFlash_);
  floorV += 0.6f * dropFlash_;
  for (int i = 0; i < n_; i++) {
    float dx = x_[i] - orbX_, dy = y_[i] - orbY_;
    float d2 = dx * dx + dy * dy;
    float v = floorV + core * expNeg(d2 * inv);
    float R, G, B;
    hsv(hue_ + 0.12f * d2, sat, clamp01(v), R, G, B);
    float s = sparkle_[i];
    if (s > 0) { R += s * (1 - R); G += s * (1 - G); B += s * (1 - B); }
    out[i] = {toPwm(R, scale), toPwm(G, scale), toPwm(B, scale)};
  }
}

// Three-colour palettes for the penlight and club looks: main, second, accent. Each is one of the
// classic harmony schemes, saturated, shown roughly 60 / 30 / 10 around the ring. The colours sit in
// separate zones because overlapping complementary light washes out to white. Green is held a little
// lower than the rest: at equal drive it looks by far the brightest of the three LED colours.
namespace {
struct Palette3 { float c[3][3]; };
const Palette3 kPalettes[] = {
    {{{1.00f, 0.00f, 0.65f}, {0.00f, 0.75f, 1.00f}, {1.00f, 0.70f, 0.00f}}},  // triadic: magenta, cyan, yellow
    {{{1.00f, 0.12f, 0.00f}, {1.00f, 0.00f, 0.45f}, {1.00f, 0.60f, 0.00f}}},  // analogous, warm: red-orange, rose, amber
    {{{0.00f, 0.30f, 1.00f}, {0.00f, 0.80f, 0.75f}, {0.45f, 0.00f, 1.00f}}},  // analogous, cool: blue, teal, violet
    {{{0.55f, 0.00f, 1.00f}, {1.00f, 0.60f, 0.00f}, {0.45f, 0.80f, 0.00f}}},  // split-complementary: violet, amber, lime
    {{{0.00f, 0.15f, 1.00f}, {1.00f, 0.40f, 0.00f}, {0.00f, 0.75f, 1.00f}}},  // complementary: blue, orange, + cyan
    {{{1.00f, 0.00f, 0.08f}, {1.00f, 0.55f, 0.00f}, {1.00f, 0.00f, 0.60f}}},  // analogous: red, gold, magenta
    {{{0.00f, 0.80f, 0.40f}, {0.00f, 0.45f, 1.00f}, {0.75f, 0.00f, 1.00f}}},  // aurora: sea green, blue, purple
    {{{0.60f, 0.00f, 1.00f}, {1.00f, 0.00f, 0.55f}, {0.00f, 0.75f, 1.00f}}},  // analogous + cool accent: violet, pink, cyan
    {{{0.00f, 0.75f, 0.90f}, {1.00f, 0.00f, 0.30f}, {1.00f, 0.50f, 0.00f}}},  // split-complementary: cyan, crimson, orange
};
constexpr int kNumPalettes = sizeof(kPalettes) / sizeof(kPalettes[0]);
static_assert(kNumPalettes <= 16, "paletteBag_ is 16 bits");
}  // namespace

// Shuffled like a deck: every palette comes up once before any repeats.
void Show::nextPalette() {
  const uint16_t all = (1u << kNumPalettes) - 1;
  if ((paletteBag_ & all) == 0) paletteBag_ = all & ~(1u << paletteNow_);
  // Its own random sequence, so palettes never change what the ripple look's director picks.
  palRng_ = palRng_ * 1664525u + 1013904223u;
  int k = (int)((palRng_ >> 16) % kNumPalettes);
  while (!(paletteBag_ & (1u << k))) k = (k + 1) % kNumPalettes;
  paletteBag_ &= ~(1u << k);
  paletteNow_ = k;
  paletteBeats_ = 0;
  paletteSecs_ = 0;
}

// Once per frame: when to change, the fade, and the slow turn of the zones.
void Show::updatePalette(bool beat) {
  if (beat && beatWeight_ > 0.5f) paletteBeats_++;
  paletteSecs_ += kDt;
  // On a bar line with music (32 beats, 12-15 s at club tempo), every 15 s without.
  if (paletteBeats_ >= 32 || (beatWeight_ <= 0.5f && paletteSecs_ > 15.0f)) nextPalette();
  const Palette3 &p = kPalettes[paletteNow_];
  for (int k = 0; k < 3; k++)
    for (int j = 0; j < 3; j++) pal3_[k][j] += (p.c[k][j] - pal3_[k][j]) * 0.010f;  // ~0.8 s
  palTurn_ += kDt * 0.05f;  // once round in 20 s
  if (palTurn_ >= 1) palTurn_ -= 1;
}

void Show::paletteAt(int i, float &r, float &g, float &b) const {
  float u = ang_[i] - palTurn_;
  u -= floorf(u);
  // Zones, in turns: main to 0.58, second to 0.88, accent to 1. Edges ~1 LED wide on the 12-ring.
  const float a = clamp01((u - 0.54f) * 12.5f), c = clamp01((u - 0.84f) * 12.5f), d = clamp01((u - 0.96f) * 25.0f);
  const float w0 = 1 - a + d, w1 = a - c, w2 = c - d;
  r = w0 * pal3_[0][0] + w1 * pal3_[1][0] + w2 * pal3_[2][0];
  g = w0 * pal3_[0][1] + w1 * pal3_[1][1] + w2 * pal3_[2][1];
  b = w0 * pal3_[0][2] + w1 * pal3_[1][2] + w2 * pal3_[2][2];
}

// Concert penlight: steady colour, breathing gently with the beat. Works with no music at all.
// Either a shuffling three-colour palette (the default) or one fixed colour: double-click the
// button (or 'c' on serial) for the next.
void Show::renderPenlight(RGB16 *out, float scale) {
  static const float hues[kShuffle] = {0.00f, 0.07f, 0.15f, 0.33f, 0.50f, 0.62f, 0.76f, 0.90f, 0.0f};
  const float v = clamp01(0.70f + 0.30f * fmaxf(pulse_, hit_));
  if (colour_ == kShuffle) {
    for (int i = 0; i < n_; i++) {
      float R, G, B;
      paletteAt(i, R, G, B);
      out[i] = {toPwm(R * v, scale), toPwm(G * v, scale), toPwm(B * v, scale)};
    }
    return;
  }
  float sat = colour_ == kShuffle - 1 ? 0.0f : 1.0f;  // last fixed colour = white
  float R, G, B;
  hsv(hues[colour_], sat, v, R, G, B);
  RGB16 c = {toPwm(R, scale), toPwm(G, scale), toPwm(B, scale)};
  for (int i = 0; i < n_; i++) out[i] = c;
}

// Club: for four-on-the-floor club music (Vinahouse, manyao, hard techno: 125-160 BPM, open hat and
// bass on the off-beat). One soft event per beat on top of a glow that never goes dark, because
// answering every kick, bass note, clap and hat separately looks like flicker at these tempos.
//   glow     a three-colour palette around the ring, fading to the next one every 32 beats
//   orbit    a light with a tail circling the ring once per bar (4 beats)
//   beat     a swell and a ripple from the centre outwards
//   hats     white glints on two opposite outer LEDs, stepping round (see update())
//   drop     one white bloom when the kick comes back after a break
void Show::renderClub(RGB16 *out, float scale) {
  const float idle = smoothstep(0.6f, 2.5f, sinceOnset_) * (1.0f - beatWeight_);
  const float floorV = 0.32f - 0.16f * idle * (0.5f + 0.5f * sinTurn(time_ * 0.25f));
  const float front = sinceBeat_ / (0.5f * periodSec_);
  const float ripAmp = 0.26f * beatAmp_ * beatWeight_ * expNeg(sinceBeat_ / (0.5f * periodSec_));
  for (int i = 0; i < n_; i++) {
    float tail = barPos_ - ang_[i];  // turns behind the head of the orbit
    tail -= floorf(tail);
    const float orbit = (1.0f - tail) * (1.0f - tail) * (r_[i] > 0.6f ? 0.24f : 0.08f);
    float v = floorV + 0.40f * swell_ + orbit;
    if (ripAmp > 0.01f) {
      const float d = (r_[i] - front) * 2.2f;
      v += ripAmp * expNeg(d * d);
    }
    v += 0.8f * dropFlash_;
    float R, G, B;
    paletteAt(i, R, G, B);
    v = clamp01(v);
    const float w = 0.8f * clamp01(dropFlash_);  // the drop blooms towards white
    R = v * (R + w * (1 - R)); G = v * (G + w * (1 - G)); B = v * (B + w * (1 - B));
    const float g = glint_[i];
    if (g > 0) { R += g * (1 - R); G += g * (1 - G); B += g * (1 - B); }
    out[i] = {toPwm(R, scale), toPwm(G, scale), toPwm(B, scale)};
  }
}

void Show::renderRipple(RGB16 *out, float scale) {
  // Which beat pattern (see newPhrase()). Unlocked, or with variety off, it is always the ring.
  const int pat = (variety_ && beatWeight_ > 0.5f) ? pattern_ : kRing;
  const float amp = (variety_ ? beatAmp_ : beatWeight_) * (1.0f + 0.15f * energy_);
  // Ring: expands from the centre over ~half a beat (or collapses into it).
  float ph = sinceBeat_ / (0.45f * periodSec_);
  float ringR = pat == kInRing ? 1.15f - ph : ph;
  float ringAmp = (pat == kRing || pat == kInRing) ? amp * expNeg(sinceBeat_ / (0.35f * periodSec_)) : 0.0f;
  // Sweep: a soft bar crossing the matrix in direction dir_. Spin: a wedge pointing along dir_.
  static const float kDirX[8] = {1, 0.7071f, 0, -0.7071f, -1, -0.7071f, 0, 0.7071f};
  static const float kDirY[8] = {0, 0.7071f, 1, 0.7071f, 0, -0.7071f, -1, -0.7071f};
  const float dx = kDirX[dir_ & 7], dy = kDirY[dir_ & 7];
  const float sweepPos = -1.3f + 1.6f * ph;
  const float sweepAmp = pat == kSweep ? amp * expNeg(sinceBeat_ / (0.6f * periodSec_)) : 0.0f;
  const float spinAmp = pat == kSpin ? 0.9f * pulse_ : 0.0f;
  const float quadAmp = pat == kQuad ? 0.85f * pulse_ : 0.0f;
  const int quadOn = (int)(beats_ & 1);
  // Quiet passages: gentle breathing glow instead of black.
  float idle = smoothstep(0.6f, 2.5f, sinceOnset_);
  // Strong enough to survive the gamma curve on the lowest brightness step, so a band in a
  // silent room visibly breathes instead of looking dead.
  float floorV = 0.03f + idle * (0.12f + 0.16f * (0.5f + 0.5f * sinTurn(time_ * 0.25f)));
  // Wash phrases and breakdowns: a slow colour gradient drifting across instead of pulses.
  const float wash = fmaxf(pat == kWash ? 1.0f : 0.0f, calm_ * 0.7f);
  floorV += 0.16f * wash;
  const float washHue = 0.22f * wash, washT = time_ * 0.11f;
  // Colour across the matrix: uniform (mono, duo), a gradient along dir_, or slightly radial.
  const int pal = (variety_ && beatWeight_ > 0.5f) ? palette_ : kFlow;
  const float hueR = pal == kFlow ? 0.10f : 0.0f;
  const float hueX = pal == kGradient ? 0.11f * kDirX[gradDir_ & 7] : 0.0f, hueY = pal == kGradient ? 0.11f * kDirY[gradDir_ & 7] : 0.0f;
  const float sat = (1.0f - 0.7f * hitWhite_) * (1.0f - dropFlash_);
  // Whole-matrix pulse under every pattern, so the beat always reads even from a pattern
  // that only lights part of the matrix.
  const float pulseV = (pat == kFlash ? 0.9f : (pat == kQuad || pat == kSpin || pat == kSweep) ? 0.30f : 0.45f) * pulse_;
  const float keep = 1.0f - black_;
  const bool glitch = glitch_ > 0;
  const uint32_t gseed = (frame_ >> 2) * 40503u;  // new scramble every 4 frames (32 ms)

  for (int i = 0; i < n_; i++) {
    float r = r_[i];
    float c = x_[i] * dx + y_[i] * dy;  // position along dir_
    float v = pulseV + floorV + hit_ * (1.0f - 0.5f * r);
    if (ringAmp > 0.01f) {
      float dr = (r - ringR) * 2.857f;  // / 0.35
      v += 0.8f * ringAmp * expNeg(dr * dr);
    }
    if (sweepAmp > 0.01f) {
      float d = (c - sweepPos) * 2.2f;
      v += 0.9f * sweepAmp * expNeg(d * d);
    }
    if (spinAmp > 0.01f) {
      float w = clamp01(0.35f + 0.9f * c);
      v += spinAmp * w * w;
    }
    if (quadAmp > 0.01f) v += quadAmp * (quad_[i] == 2 ? 0.4f : (quad_[i] == quadOn ? 1.0f : 0.0f));
    if (bloom_ > 0.01f) v += bloom_ * (0.35f + expNeg(r * r * 4.94f));  // whole matrix + a hot centre, (r/0.45)^2
    v = v * keep + dropFlash_;
    float h = hue_ + hueR * r + hueX * x_[i] + hueY * y_[i] + 0.05f * pulse_ + 0.03f * tilt_;
    if (wash > 0.01f) h += washHue * sinTurn(washT + 0.35f * c);
    if (glitch) {
      uint32_t g = ((uint32_t)i * 2654435761u) ^ gseed;
      g ^= g >> 15; g *= 2246822519u; g ^= g >> 13;
      h += (g & 0xFF) * (1.0f / 256);
      v = fmaxf(v, 0.25f + ((g >> 8) & 0xFF) * (0.5f / 256));
    }
    float R, G, B;
    hsv(h, sat, clamp01(v), R, G, B);
    float s = sparkle_[i];  // white-ish glints on hi-hats
    if (s > 0) { R += s * (1 - R); G += s * (1 - G); B += s * (1 - B); }
    out[i] = {toPwm(R, scale), toPwm(G, scale), toPwm(B, scale)};
  }
}

void Show::renderDebug(RGB16 *out, const beat::Frame &f, float maxBrightness) {
  // Grid only: top row = beat flash, middle row = low / mid / high hits (red / green / blue
  // at left / centre / right), bottom row = confidence bar.
  for (int i = 0; i < n_; i++) out[i] = {0, 0, 0};
  const int w = gridW_, h = gridH_;
  if (w < 3 || h < 3 || w * h > n_) return;
  // At least 6/255 so the view is readable on the lowest brightness step.
  uint16_t full = (uint16_t)(fmaxf(6.0f, 255 * maxBrightness) * 256.0f);
  uint16_t beatV = (uint16_t)(full * clamp01(1.0f - sinceBeat_ / 0.12f));
  for (int c = 0; c < w; c++) out[c] = {beatV, beatV, beatV};
  const int mid = (h / 2) * w;
  if (f.lowHit) out[mid] = {full, 0, 0};
  if (f.midHit) out[mid + w / 2] = {0, full, 0};
  if (f.highHit) out[mid + w - 1] = {0, 0, full};
  int bars = (int)(f.confidence * w + 0.5f);
  for (int c = 0; c < bars && c < w; c++) out[(h - 1) * w + c] = {0, full, (uint16_t)(full / 3)};
}
