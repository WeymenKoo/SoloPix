// C ABI wrapper so Python (tools/tuning/tune.py) can run the exact firmware detector on audio.
// Build: c++ -O2 -std=c++17 -shared -fPIC -Ilib/beat tools/beatlib.cpp lib/beat/BeatDetector.cpp -o beatlib.so
#include <cstdio>
#include <cstdlib>
#include "BeatDetector.h"

extern "C" {

// Flywheel settings for the next runs (tools/sim/kickless_test.py); negative = keep the default.
static float gFlyDropDb = -1, gFlyHold = -1;
void set_flywheel(float dropDb, float hold) { gFlyDropDb = dropDb; gFlyHold = hold; }

// params (in order): alpha, eta, tempoCenter, tempoWidth, tempoDrift, wLow, wMid, wHigh,
//                    gateDb, pickK, leadFrames, confTau, confScale
// Writes the times (s) at which the lights would flash a beat, and the confidence at
// each of them. Returns the number of beats.
int run_detector(const int32_t *x, int n, const float *prm, float *beatTimes, float *beatConf,
                 int maxBeats, float *finalBpm) {
  beat::Params p;
  p.alpha = prm[0]; p.eta = prm[1]; p.tempoCenter = prm[2]; p.tempoWidth = prm[3];
  p.tempoDrift = prm[4]; p.wLow = prm[5]; p.wMid = prm[6]; p.wHigh = prm[7];
  p.gateDb = prm[8]; p.pickK = prm[9]; p.leadFrames = (int)(prm[10] + 0.5f);
  p.confTau = prm[11]; p.confScale = prm[12];
  // GLOW_FLY="dropDb,hold[,minConf]" in the environment overrides too (tune.py report workers).
  static bool envRead = false;
  static float eDrop = -1, eHold = -1, eConf = -1;
  if (!envRead) { envRead = true; if (const char *e = getenv("GLOW_FLY")) sscanf(e, "%f,%f,%f", &eDrop, &eHold, &eConf); }
  if (eDrop >= 0) p.flyDropDb = eDrop;
  if (eHold >= 0) p.flyHold = eHold;
  if (eConf >= 0) p.flyMinConf = eConf;
  if (gFlyDropDb >= 0) p.flyDropDb = gFlyDropDb;
  if (gFlyHold >= 0) p.flyHold = gFlyHold;
  static beat::BeatDetector *det = nullptr;
  delete det;
  det = new beat::BeatDetector(p);
  beat::Frame f;
  int nb = 0, frame = 0;
  for (int i = 0; i + beat::kHop <= n; i += beat::kHop, frame++) {
    det->process(&x[i], f);
    if (f.beat && nb < maxBeats) {
      // The frame's audio ends at sample i + kHop: that is when the LEDs update.
      beatTimes[nb] = (float)(i + beat::kHop) / beat::kSampleRate;
      beatConf[nb] = f.confidence;
      nb++;
    }
  }
  *finalBpm = f.bpm;
  return nb;
}
}
