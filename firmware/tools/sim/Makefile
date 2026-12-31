# Host (PC) build and test of the firmware's portable code: detector, light show, limiter, shake logic.
#
#   make            build the host libraries and test programs into ./build
#   make test       build, then run every gate (tools/sim/gates.py); exits non-zero on any failure
#   make sanitize   the ASan/UBSan torture test (about 2-3 minutes)
#   make check      test + sanitize: what CI runs
#   make clean
#
# Needs a C++17 compiler and Python 3 with numpy, scipy, pillow (requirements.txt).
# Windows (Git Bash + llvm-mingw): works as is; the libraries become .dll.

CXX     ?= c++
PYTHON  ?= python3
BUILD   ?= build
FW      := ../..
BEAT    := $(FW)/lib/beat
SRC     := $(FW)/src
CXXSTD  := -O2 -std=c++17

ifeq ($(OS),Windows_NT)
  LIBEXT   := dll
  EXE      := .exe
  SHARED   := -shared -static
else
  LIBEXT   := so
  EXE      :=
  SHARED   := -shared -fPIC
endif

DETECTOR := $(BEAT)/BeatDetector.cpp $(BEAT)/BeatDetector.h
SHOW     := $(SRC)/Show.cpp $(SRC)/Show.h $(SRC)/Power.h $(SRC)/Imu.h $(SRC)/LayoutRevA.h

BEATLIB  := $(BUILD)/beatlib.$(LIBEXT)
SHOWLIB  := $(BUILD)/showlib.$(LIBEXT)
MOMENTS  := $(BUILD)/moments$(EXE)
SHAKE    := $(BUILD)/shake_test$(EXE)
TORTURE  := $(BUILD)/torture$(EXE)

.PHONY: all test sanitize check clean
all: $(BEATLIB) $(SHOWLIB) $(MOMENTS) $(SHAKE)

$(BUILD):
	mkdir -p $(BUILD)

$(BEATLIB): ../beatlib.cpp $(DETECTOR) | $(BUILD)
	$(CXX) $(CXXSTD) $(SHARED) -I$(BEAT) ../beatlib.cpp $(BEAT)/BeatDetector.cpp -o $@

$(SHOWLIB): showlib.cpp $(SHOW) $(DETECTOR) | $(BUILD)
	$(CXX) $(CXXSTD) $(SHARED) -I$(BEAT) -I$(SRC) showlib.cpp $(SRC)/Show.cpp $(BEAT)/BeatDetector.cpp -o $@

$(MOMENTS): moments_test.cpp $(SHOW) $(DETECTOR) | $(BUILD)
	$(CXX) $(CXXSTD) -I$(BEAT) -I$(SRC) moments_test.cpp $(SRC)/Show.cpp $(BEAT)/BeatDetector.cpp -o $@

$(SHAKE): shake_test.cpp $(SRC)/Imu.h | $(BUILD)
	$(CXX) $(CXXSTD) -I$(SRC) shake_test.cpp -o $@

$(TORTURE): torture_test.cpp $(SHOW) $(DETECTOR) | $(BUILD)
	$(CXX) -O1 -g -std=c++17 -fsanitize=address,undefined -fno-sanitize=shift-base -fno-sanitize-recover=all \
	    -I$(BEAT) -I$(SRC) torture_test.cpp $(SRC)/Show.cpp $(BEAT)/BeatDetector.cpp -o $@

test: all
	$(PYTHON) gates.py $(BUILD)

sanitize: $(TORTURE)
	$(TORTURE)

check: test sanitize

clean:
	rm -rf $(BUILD)
