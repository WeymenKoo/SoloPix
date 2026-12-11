// Checks the show's "big moments" on a recording: prints when it sees a hush (music turned
// down), the music's return, and drops. Input: raw int32 mono 16 kHz (24-bit values).
// Build: c++ -O2 -std=c++17 -I../../lib/beat -I../../src moments_test.cpp ../../src/Show.cpp ../../lib/beat/BeatDetector.cpp -o /tmp/moments
#include <cstdio>
#include <cstdlib>
#include <vector>
#include "BeatDetector.h"
#include "Show.h"

int main(int argc, char **argv) {
  if (argc < 2) return 1;
  FILE *f = fopen(argv[1], "rb");
  if (!f) return 1;
  std::vector<int32_t> x;
  int32_t buf[4096];
  size_t n;
  while ((n = fread(buf, 4, 4096, f)) > 0) x.insert(x.end(), buf, buf + n);
  fclose(f);
  beat::BeatDetector det;
  Show show;
  PixelPos lay[25];
  for (int i = 0; i < 25; i++) lay[i] = {(float)(i % 5), (float)(i / 5)};
  show.begin(lay, 25, 5, 5);
  if (argc > 2) show.seed((uint32_t)atoi(argv[2]));
  beat::Frame fr;
  bool hush = false, calm = false;
  uint32_t drops = 0, rets = 0;
  size_t k = 0;
  for (size_t i = 0; i + beat::kHop <= x.size(); i += beat::kHop, k++) {
    det.process(&x[i], fr);
    Motion m; m.healthy = true; m.energy = 0.3f;
    show.motion(m);
    show.update(fr, 1.0f / beat::kFps);
    float t = k / beat::kFps;
    if (show.hush() != hush) { hush = show.hush(); printf("%6.2f  hush %s\n", t, hush ? "begins" : "ends"); }
    if (show.calm() != calm) { calm = show.calm(); printf("%6.2f  calm %s\n", t, calm ? "begins" : "ends"); }
    if (show.returns() != rets) { rets = show.returns(); printf("%6.2f  RETURN (white blink)\n", t); }
    if (show.drops() != drops) { drops = show.drops(); printf("%6.2f  DROP (flash + scramble + new phrase: %s)\n", t, Show::patternName(show.pattern())); }
  }
  printf("total: %u returns, %u drops\n", rets, drops);
}
