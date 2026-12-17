#ifndef DISTRHO_PLUGIN_INFO_H_INCLUDED
#define DISTRHO_PLUGIN_INFO_H_INCLUDED

#define DISTRHO_PLUGIN_BRAND   "gabbriellini"
#define DISTRHO_PLUGIN_NAME    "Reverb4D"
#define DISTRHO_PLUGIN_URI     "https://github.com/gabbriellinimattia/Reverb4D"
#define DISTRHO_PLUGIN_CLAP_ID "gabbriellini.reverb4d"

#define DISTRHO_PLUGIN_HAS_UI          1
#define DISTRHO_UI_USE_NANOVG          1
#define DISTRHO_UI_DEFAULT_WIDTH       1180
#define DISTRHO_UI_DEFAULT_HEIGHT      640
#define DISTRHO_UI_USER_RESIZABLE      1
#define DISTRHO_PLUGIN_IS_RT_SAFE      1
#define DISTRHO_PLUGIN_NUM_INPUTS      64
#define DISTRHO_PLUGIN_NUM_OUTPUTS     64
#define DISTRHO_PLUGIN_WANT_PROGRAMS   1
#define DISTRHO_PLUGIN_WANT_DIRECT_ACCESS 1
#define DISTRHO_PLUGIN_VST3_CATEGORIES "Fx|Reverb|Spatial"
#define DISTRHO_PLUGIN_CLAP_FEATURES   "audio-effect", "reverb", "ambisonic"

// HyperVerb engine without spectral explosion; output format = input format
#define HV_REVERB_ONLY 1
#define HV_IO_LINKED   1

#endif
