#!/usr/bin/make -f
NAME = SpectralMangler

FILES_DSP = \
	PluginSpectralMangler.cpp \
	spectral.cpp

FILES_UI = UISpectralMangler.cpp

CXXFLAGS += -std=c++17 -fno-fast-math

include ../../dpf/Makefile.plugins.mk

TARGETS += vst3

all: $(TARGETS)
