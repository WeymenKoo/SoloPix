// Turns detector output into light. Effects work on pixel positions (x, y), not a
// specific grid, so the same show can drive a 5x5 matrix, a bracelet strip or glasses.
#pragma once
#include <stdint.h>
#include "BeatDetector.h"
#include "Imu.h"

struct PixelPos {
  float x, y;  // any units; the show normalises to the layout's extent
};

struct RGB8 {
  uint8_t r, g, b;
};

// What the show draws: PWM value x 256. The extra 8 bits are what lets fades stay smooth
// at low brightness; Power.h turns them into 8-bit frames by dithering over time.
struct RGB16 {
  uint16_t r, g, b;
};

class Show {
 public:
  // gridW/gridH are only needed by the debug view (0 = not a grid).
  void begin(const PixelPos *layout, int n, int gridW = 0, int gridH = 0);

  // Looks. The button cycles through these; the choice is saved by main.cpp.
  enum Mode { kRipple = 0, kOrb, kPenlight, kClub, kNumModes };  // append only: the index is saved in flash
  void setMode(int m);
  int mode() const { return mode_; }
  static const char *modeName(int m);
  // Penlight colour (double-click the button, or 'c' on serial).
  // 0-8 fixed colours, 9 = shuffling three-colour palettes. Append only: the index is saved in flash.
  static const int kShuffle = 9, kNumColours = 10;
  void setColour(int c) { colour_ = ((c % kNumColours) + kNumColours) % kNumColours; }
  int colour() const { return colour_; }
  void nextPalette();  // fade to another three-colour palette now
  // False while there is nothing but steady background noise to react to (see update()).
  bool listening() const { return listening_; }
  // The gate's two inputs, for the stats line: onset spikiness (peak / average) and recent peak level, dBFS.
  float gateCrest() const { return onsetPeak_ / (onsetMean_ + 1e-6f); }
  float gateLevelDb() const { return levelPeak_; }
  static constexpr float kGateFloorDb = -63.0f;  // below this peak level nothing opens the gate
  // Variety ("the director"): while the beat is locked the ripple look changes its beat
  // pattern, colour scheme and feel every 8 or 16 beats, calms down when the kick drops out,
  // flashes when it returns, and now and then throws in a surprise. Off = the plain ring on
  // every beat. See the comment above Show::newPhrase().
  void setVariety(bool on) { variety_ = on; }
  bool variety() const { return variety_; }
  // Different on every band unless you give them the same seed (future group sync does that).
  void seed(uint32_t s) { rng_ = s ? s : 0x12345678; palRng_ = s ^ 0x9E3779B9u; }
  enum Pattern { kRing = 0, kInRing, kSweep, kQuad, kSpin, kFlash, kWash, kNumPatterns };
  int pattern() const { return pattern_; }
  static const char *patternName(int p);
  bool calm() const { return calm_ > 0.5f; }
  bool hush() const { return hush_; }           // music was turned right down; waiting for it to come back
  uint32_t drops() const { return drops_; }     // counters for the stats line and tests
  uint32_t returns() const { return returns_; }
  // Call once per detector frame. dt in seconds.
  void update(const beat::Frame &f, float dt);
  void motion(const Motion &m);  // call before update() each frame
  void render(RGB16 *out, float maxBrightness);
  void renderDebug(RGB16 *out, const beat::Frame &f, float maxBrightness);

 private:
  void renderRipple(RGB16 *out, float scale);
  void renderOrb(RGB16 *out, float scale);
  void renderPenlight(RGB16 *out, float scale);
  void renderClub(RGB16 *out, float scale);

  static const int kMax = 144;
  int n_ = 0, gridW_ = 0, gridH_ = 0;
  float r_[kMax];          // normalised distance from centre, 0..1
  float x_[kMax], y_[kMax];  // position, -1..1 on the longer axis
  int mode_ = kRipple;
  int colour_ = kShuffle;
  float orbX_ = 0, orbY_ = 0;
  // "is there anything to react to?" gate
  float onsetMean_ = 0.4f, onsetPeak_ = 0, levelPeak_ = -120;
  bool crest_ = false, listening_ = false;

  float time_ = 0;
  float hue_ = 0.0f;        // 0..1
  float beatWeight_ = 0;    // 0 = follow raw hits, 1 = follow the beat grid
  float pulse_ = 0;         // beat flash
  float sinceBeat_ = 10;    // seconds
  float periodSec_ = 0.5f;
  float hit_ = 0;           // raw-onset flash
  float hitWhite_ = 0;
  float bloom_ = 0;         // low-end (kick) centre bloom
  float sparkle_[kMax] = {};
  float sinceOnset_ = 10;
  float energy_ = 0;     // dance energy from the IMU, 0..1
  float tilt_ = 0, tiltY_ = 0;
  bool flick_ = false;
  uint32_t beats_ = 0;

  // the director
  void newPhrase(bool afterDrop);
  enum Palette { kMono = 0, kGradient, kFlow, kDuo };
  bool variety_ = true;
  int pattern_ = kRing, palette_ = kGradient;
  int phraseLen_ = 16, phraseBeat_ = 0;
  int dir_ = 0;             // 0..7, x45 degrees: sweep direction / spin arm
  int gradDir_ = 0;         // same, for the gradient palette; fixed for the phrase
  bool half_ = false;       // half-time feel: every other beat is only hinted at
  float beatAmp_ = 0;       // strength of the current beat's pattern, 0..1
  float sinceLow_ = 0;      // seconds since the last kick
  float kicks_ = 0;         // kicks heard recently (decays over ~6 s)
  float sinceDrop_ = 100;
  float calm_ = 0;          // 0..1, rises when the kick has been gone for a couple of seconds
  float dropFlash_ = 0;     // white flash when the kick comes back
  float black_ = 0;         // 0..1 blackout (the beat before a new phrase, sometimes)
  bool blackBeat_ = false;
  float glitch_ = 0;        // seconds of scrambled colours left (drops only)
  // "the DJ turned it down": music level remembered, so its return can be celebrated
  float musicLevel_ = -120, musicSecs_ = 0, quietFor_ = 0, hushFor_ = 0;
  bool hush_ = false;
  // The return must be a real rise in loudness, not the gate flickering on room noise:
  // ~0.1 s average level, the quietest it got during the hush, and how long each test has held.
  float levelAvg_ = -120, hushFloor_ = 0, returnFor_ = 0, openFor_ = 0;
  float primed_ = 0;        // seconds left in which the next kick counts as the drop (after a hush)
  uint32_t drops_ = 0, returns_ = 0;
  uint32_t frame_ = 0;
  uint8_t quad_[kMax];      // 0 / 1 = which diagonal pair of quadrants, 2 = on an axis
  // the club look
  float ang_[kMax];         // position around the centre, turns 0..1
  float glint_[kMax] = {};  // white hi-hat glints
  float swell_ = 0, barPos_ = 0;
  int hatStep_ = 0;
  // three-colour palettes (penlight and club looks)
  void updatePalette(bool beat);
  void paletteAt(int i, float &r, float &g, float &b) const;
  float pal3_[3][3] = {};   // the colours being shown, fading towards palette paletteNow_
  float palTurn_ = 0, paletteSecs_ = 0;
  int paletteNow_ = 0, paletteBeats_ = 0;
  uint32_t palRng_ = 0x9E3779B9u;
  uint16_t paletteBag_ = 0;  // palettes not used yet in this shuffle
  uint32_t rng_ = 0x12345678;
  float rand01();
};
