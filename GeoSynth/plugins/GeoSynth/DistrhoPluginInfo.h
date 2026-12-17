#ifndef DISTRHO_PLUGIN_INFO_H_INCLUDED
#define DISTRHO_PLUGIN_INFO_H_INCLUDED

#define DISTRHO_PLUGIN_BRAND   "gabbriellini"
#define DISTRHO_PLUGIN_NAME    "GeoSynth"
#define DISTRHO_PLUGIN_URI     "https://github.com/gabbriellinimattia/GeoSynth"
#define DISTRHO_PLUGIN_CLAP_ID "gabbriellini.geosynth"

#define DISTRHO_PLUGIN_HAS_UI          1
#define DISTRHO_UI_USE_NANOVG          1
#define DISTRHO_PLUGIN_WANT_DIRECT_ACCESS 1
#define DISTRHO_UI_DEFAULT_WIDTH       1500
#define DISTRHO_UI_DEFAULT_HEIGHT      1000
#define DISTRHO_UI_USER_RESIZABLE      1
#define DPF_VST3_HIDE_MIDI_CC_PARAMS   1   // patch locale in dpf/distrho/src/DistrhoPluginVST3.cpp
#define DISTRHO_PLUGIN_IS_SYNTH        1
#define DISTRHO_PLUGIN_IS_RT_SAFE      1
#define DISTRHO_PLUGIN_NUM_INPUTS      0
#define DISTRHO_PLUGIN_NUM_OUTPUTS     64
#define DISTRHO_PLUGIN_WANT_MIDI_INPUT 1
#define DISTRHO_PLUGIN_WANT_PROGRAMS   0
#define DISTRHO_PLUGIN_WANT_STATE      1
#define DISTRHO_PLUGIN_WANT_TIMEPOS    1
#define DISTRHO_PLUGIN_VST3_CATEGORIES "Instrument|Synth|Spatial"
#define DISTRHO_PLUGIN_CLAP_FEATURES   "instrument", "synthesizer", "ambisonic"

#endif
