// Runs BeatDetector on a recording, on the Mac, and prints per-frame results as CSV.
// Input: raw little-endian int32 mono samples at 16 kHz (24-bit values), e.g. from
// tools/wav16.py. Build: c++ -O2 -std=c++17 -Ilib/beat tools/host_test.cpp lib/beat/BeatDetector.cpp
#include <chrono>
#include <cstdio>
#include <vector>
#include "BeatDetector.h"

int main(int argc, char **argv) {
  if (argc < 2) { fprintf(stderr, "usage: %s in.i32 > out.csv\n", argv[0]); return 1; }
  FILE *f = fopen(argv[1], "rb");
  if (!f) { perror(argv[1]); return 1; }
  std::vector<int32_t> x;
  int32_t buf[4096];
  size_t n;
  while ((n = fread(buf, 4, 4096, f)) > 0) x.insert(x.end(), buf, buf + n);
  fclose(f);

  beat::BeatDetector det;
  beat::Frame fr;
  printf("t,onset,low,mid,high,isOnset,beat,bpm,conf,levelDb,fly\n");
  auto t0 = std::chrono::steady_clock::now();
  size_t frames = 0;
  for (size_t i = 0; i + beat::kHop <= x.size(); i += beat::kHop, frames++) {
    det.process(&x[i], fr);
    printf("%.3f,%.4f,%.4f,%.4f,%.4f,%d,%d,%.1f,%.3f,%.1f,%.2f\n", frames / beat::kFps, fr.onset,
           fr.low, fr.mid, fr.high, fr.isOnset, fr.beat, fr.bpm, fr.confidence, fr.levelDb, fr.flywheel);
  }
  double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
  fprintf(stderr, "%zu frames, %.1f us/frame on host\n", frames, us / frames);
}
