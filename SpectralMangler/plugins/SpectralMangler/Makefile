#!/usr/bin/make -f
NAME = SpectralMangler
FILES_DSP = dsp.cpp
FILES_UI = ui.cpp
CXXFLAGS += -std=c++17 -fno-fast-math
include ../../dpf/Makefile.plugins.mk
TARGETS += vst3 clap
all: $(TARGETS)
