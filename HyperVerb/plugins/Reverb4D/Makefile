#!/usr/bin/make -f
NAME = Reverb4D
FILES_DSP = PluginReverb4D.cpp
FILES_UI = UIReverb4D.cpp
CXXFLAGS += -std=c++17 -fno-fast-math
include ../../dpf/Makefile.plugins.mk
TARGETS += vst3 clap
all: $(TARGETS)
