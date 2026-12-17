#pragma once
#include <array>
#include <algorithm>
#include <string>
#include <vector>

#ifndef SM_ONLY
#define SM_ONLY -1      // -1 = tutte le funzioni; 0..4 = Glitch, Blender, Poisson, Repeat, Transform
#endif

namespace sm {

// ---- globali ----
constexpr int kBypass = 0, kMix = 1, kOut = 2, kInFmt = 3, kOutFmt = 4;
constexpr int kBaseAz = 5, kBaseEl = 6, kBaseWidth = 7;
constexpr int kNumFormats = 9;          // Mono, Stereo, ordine 1..7
inline int fmtChannels(int f) { return f <= 0 ? 1 : f == 1 ? 2 : f * f; }   // ordine N = f-1 -> (N+1)^2
inline int fmtOrder(int f) { return f >= 2 ? f - 1 : -1; }

// ---- funzioni a eventi ----
constexpr int kNumFuncs = 4;            // Glitch, Blender, Poisson, Repeat
inline constexpr int kFuncStart[kNumFuncs] = {8, 29, 50, 71};
inline constexpr int kFuncSize[kNumFuncs]  = {21, 21, 21, 23};
enum FuncOff { oOn = 0, oWMin, oWMax, oDMin, oDMax, oHMin, oHMax,
               oFMin, oFMax, oFLo, oFHi, oXMin, oXMax,
               oSpat,                    // 8 parametri spaziali (SpOff)
               oSMin = oSpat + 8, oSMax }; // Speed (solo Repeat)
enum SpOff { pAzMin = 0, pAzMax, pElMin, pElMax, pSzMin, pSzMax, pDfMin, pDfMax };

// ---- Transform ----
constexpr int kTStart = 94;
constexpr int kEInv = 94, kEDice = 95, kERecip = 96, kEMin = 97, kEMax = 98;
constexpr int kWindow = 99, kPxMin = 100, kPxMax = 101, kShMin = 102, kShMax = 103;
constexpr int kPRobot = 104, kPWhisper = 105, kPQuant = 106, kPFreeze = 107, kPMin = 108, kPMax = 109;
constexpr int kSTanh = 110, kSGamma = 111, kSQuant = 112, kSMin = 113, kSMax = 114;
constexpr int kTSpat = 115;             // 8 parametri spaziali
constexpr int kTHoldMin = 123, kTHoldMax = 124;
constexpr int kTEnd = 125;
// ---- feedback / blur ----
constexpr int kFbMin = 125, kFbMax = 126, kBlurOn = 127, kBlurMin = 128, kBlurMax = 129;
constexpr int kTOn = 130;             // Transform on/off
constexpr int kLatMode = 131;         // 0: M=128, 1: M=256, 2: M=512, 3: HQ
constexpr int kThreads = 132;         // 0: Auto, 1: 1, 2: 2, 3: 4
constexpr int kNumParams = 133;
constexpr int kNumLatModes = 4, kNumThreadModes = 4;
inline int latHop(int mode) { return mode == 0 ? 128 : mode == 1 ? 256 : 512; }
inline int latSamples(int mode) { return mode >= 3 ? 2048 : 2 * latHop(mode); }   // = K - inizio del segmento d'uscita

constexpr int kNumWindows = 5;          // Hann, Hamming, Blackman, Triangle, Rect

inline int spatStart(int f) { return f < kNumFuncs ? kFuncStart[f] + oSpat : kTSpat; }

struct ParamDef {
    std::string name, symbol, unit;
    float min, max, def;
    bool log, toggle, integer;
};

inline void addSpatial(std::array<ParamDef, kNumParams>& t, int b, const std::string& P, const std::string& S) {
    t[b + pAzMin] = {P + " Azimuth Min", S + "_azmin", "deg", -180, 180, -180, false, false, false};
    t[b + pAzMax] = {P + " Azimuth Max", S + "_azmax", "deg", -180, 180, 180, false, false, false};
    t[b + pElMin] = {P + " Elevation Min", S + "_elmin", "deg", -90, 90, -30, false, false, false};
    t[b + pElMax] = {P + " Elevation Max", S + "_elmax", "deg", -90, 90, 60, false, false, false};
    t[b + pSzMin] = {P + " Size Min", S + "_szmin", "deg", 0, 180, 0, false, false, false};
    t[b + pSzMax] = {P + " Size Max", S + "_szmax", "deg", 0, 180, 30, false, false, false};
    t[b + pDfMin] = {P + " Diffuse Min", S + "_dfmin", "%", 0, 100, 0, false, false, false};
    t[b + pDfMax] = {P + " Diffuse Max", S + "_dfmax", "%", 0, 100, 0, false, false, false};
}

inline std::array<ParamDef, kNumParams> buildTable() {
    std::array<ParamDef, kNumParams> t;
    auto TG = [&](int id, const char* n, const char* s) { t[id] = {n, s, "", 0, 1, 0, false, true, true}; };
    auto PC = [&](int id, const char* n, const char* s, float def) { t[id] = {n, s, "%", 0, 100, def, false, false, false}; };

    t[kBypass]    = {"Bypass", "bypass", "", 0, 1, 0, false, true, true};
    t[kMix]       = {"Mix", "mix", "%", 0, 100, 100, false, false, false};
    t[kOut]       = {"Output", "output", "dB", -24, 12, 0, false, false, false};
    t[kInFmt]     = {"Input", "in_fmt", "", 0, kNumFormats - 1, 1, false, false, true};
    t[kOutFmt]    = {"Output Format", "out_fmt", "", 0, kNumFormats - 1, 8, false, false, true};
    t[kBaseAz]    = {"Base Azimuth", "base_az", "deg", -180, 180, 0, false, false, false};
    t[kBaseEl]    = {"Base Elevation", "base_el", "deg", -90, 90, 0, false, false, false};
    t[kBaseWidth] = {"Base Width", "base_width", "deg", 0, 180, 60, false, false, false};

    const char* fn[4] = {"Glitch", "Blender", "Poisson", "Repeat"};
    const char* fs[4] = {"glitch", "blender", "poisson", "repeat"};
    const char* xn[4] = {"Amount", "Shift", "Depth", "Loop"};
    const char* xs[4] = {"amount", "shift", "depth", "loop"};
    const char* xu[4] = {"%", "bins", "%", "ms"};
    const float xmin[4] = {0, 1, 0, 12};
    const float xmax[4] = {100, 1024, 100, 700};
    const bool  xlog[4] = {false, true, false, true};
    const float d[4][10] = {
        {1, 8,   5,  20, 200, 2000, 20,  100, 100, 100},
        {1, 32,  2,  10, 100, 1000, 10,   50,   1,  64},
        {1, 4, 100, 400,  10,   80, 0.1f, 10, 100, 100},
        {1, 16,  2,  10, 200, 1000, 1,    10,  50, 200}};

    for (int f = 0; f < kNumFuncs; ++f) {
        const int b = kFuncStart[f];
        const std::string P = fn[f], S = fs[f];
        t[b + oOn]   = {P + " On", S + "_on", "", 0, 1, 1, false, true, true};
        t[b + oWMin] = {P + " Width Min", S + "_wmin", "bins", 1, 1025, d[f][0], true, false, true};
        t[b + oWMax] = {P + " Width Max", S + "_wmax", "bins", 1, 1025, d[f][1], true, false, true};
        t[b + oDMin] = {P + " Density Min", S + "_dmin", "ev/s", 0.1f, 2000, d[f][2], true, false, false};
        t[b + oDMax] = {P + " Density Max", S + "_dmax", "ev/s", 0.1f, 2000, d[f][3], true, false, false};
        t[b + oHMin] = {P + " Hold Min", S + "_hmin", "ms", 10, 10000, d[f][4], true, false, false};
        t[b + oHMax] = {P + " Hold Max", S + "_hmax", "ms", 10, 10000, d[f][5], true, false, false};
        t[b + oFMin] = {P + " Fade Min", S + "_fmin", "ms", 0.1f, 2000, d[f][6], true, false, false};
        t[b + oFMax] = {P + " Fade Max", S + "_fmax", "ms", 0.1f, 2000, d[f][7], true, false, false};
        t[b + oFLo]  = {P + " Freq Lo", S + "_flo", "Hz", 20, 20000, 20, true, false, false};
        t[b + oFHi]  = {P + " Freq Hi", S + "_fhi", "Hz", 20, 20000, 20000, true, false, false};
        t[b + oXMin] = {P + " " + xn[f] + " Min", S + "_" + xs[f] + "min", xu[f], xmin[f], xmax[f],
                        std::max(d[f][8], xmin[f]), xlog[f], false, f == 1};
        t[b + oXMax] = {P + " " + xn[f] + " Max", S + "_" + xs[f] + "max", xu[f], xmin[f], xmax[f],
                        d[f][9], xlog[f], false, f == 1};
        addSpatial(t, b + oSpat, P, S);
        if (kFuncSize[f] > oSMax) {
            t[b + oSMin] = {P + " Speed Min", S + "_smin", "x", 0.25f, 4, 1, true, false, false};
            t[b + oSMax] = {P + " Speed Max", S + "_smax", "x", 0.25f, 4, 1, true, false, false};
        }
    }

    TG(kEInv, "Energy Invert", "e_inv"); TG(kEDice, "Energy Dice", "e_dice"); TG(kERecip, "Energy Reciprocal", "e_recip");
    PC(kEMin, "Energy Min", "e_min", 20); PC(kEMax, "Energy Max", "e_max", 60);
    t[kWindow] = {"Window", "window", "", 0, kNumWindows - 1, 0, false, false, true};
    PC(kPxMin, "Pixel Min", "px_min", 0); PC(kPxMax, "Pixel Max", "px_max", 0);
    PC(kShMin, "S&H Min", "sh_min", 0);   PC(kShMax, "S&H Max", "sh_max", 0);
    TG(kPRobot, "Phase Robot", "p_robot"); TG(kPWhisper, "Phase Whisper", "p_whisper");
    TG(kPQuant, "Phase Quantize", "p_quant"); TG(kPFreeze, "Phase Freeze", "p_freeze");
    PC(kPMin, "Phase Min", "p_min", 20); PC(kPMax, "Phase Max", "p_max", 60);
    TG(kSTanh, "Sat Tanh", "s_tanh"); TG(kSGamma, "Sat Gamma", "s_gamma"); TG(kSQuant, "Sat Quantize", "s_quant");
    PC(kSMin, "Sat Min", "s_min", 20); PC(kSMax, "Sat Max", "s_max", 60);
    addSpatial(t, kTSpat, "Transform", "transform");
    t[kTHoldMin] = {"Transform Hold Min", "t_hmin", "ms", 10, 10000, 200, true, false, false};
    t[kTHoldMax] = {"Transform Hold Max", "t_hmax", "ms", 10, 10000, 2000, true, false, false};

    t[kLatMode] = {"Latency", "latency", "", 0, kNumLatModes - 1, 1, false, false, true};
    t[kThreads] = {"Threads", "threads", "", 0, kNumThreadModes - 1, 0, false, false, true};
    t[kTOn] = {"Transform On", "transform_on", "", 0, 1, 1, false, true, true};
    PC(kFbMin, "Feedback Min", "fb_min", 0); PC(kFbMax, "Feedback Max", "fb_max", 0);
    TG(kBlurOn, "Blur On", "blur_on");
    PC(kBlurMin, "Blur Min", "blur_min", 20); PC(kBlurMax, "Blur Max", "blur_max", 60);
    return t;
}

inline const ParamDef& def(int id) {
    static const std::array<ParamDef, kNumParams> t = buildTable();
    return t[id];
}

// ---- parametri esposti all'host (dipende dalla build) ----
inline bool funcEnabled(int f) { return SM_ONLY < 0 || SM_ONLY == f; }   // f = 0..4

inline const std::vector<int>& exposed() {
    static const std::vector<int> v = [] {
        std::vector<int> r;
        auto add = [&](int a, int b) { for (int i = a; i < b; ++i) r.push_back(i); };
        add(0, kFuncStart[0]);
        for (int f = 0; f < kNumFuncs; ++f)
            if (funcEnabled(f)) add(kFuncStart[f], kFuncStart[f] + kFuncSize[f]);
        if (funcEnabled(4)) add(kTStart, kTEnd);
        add(kFbMin, kTOn);
        if (funcEnabled(4)) r.push_back(kTOn);
        r.push_back(kLatMode);
        r.push_back(kThreads);
        return r;
    }();
    return v;
}

inline int hostIndex(int id) {   // -1 se non esposto
    static const std::vector<int> inv = [] {
        std::vector<int> r(kNumParams, -1);
        const auto& e = exposed();
        for (size_t i = 0; i < e.size(); ++i) r[e[i]] = (int)i;
        return r;
    }();
    return inv[id];
}

} // namespace sm
