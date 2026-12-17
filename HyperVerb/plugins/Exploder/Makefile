#!/usr/bin/make -f
NAME = Exploder
FILES_DSP = PluginExploder.cpp
FILES_UI = UIExploder.cpp
CXXFLAGS += -std=c++17 -fno-fast-math
include ../../dpf/Makefile.plugins.mk
TARGETS += vst3 clap
all: $(TARGETS)
