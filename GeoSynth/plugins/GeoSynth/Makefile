#!/usr/bin/make -f
NAME = GeoSynth
FILES_DSP = PluginGeoSynth.cpp
FILES_UI = UIGeoSynth.cpp
CXXFLAGS += -std=c++17 -fno-fast-math
LINK_FLAGS += -pthread
include ../../dpf/Makefile.plugins.mk
TARGETS += vst3 clap
all: $(TARGETS)
