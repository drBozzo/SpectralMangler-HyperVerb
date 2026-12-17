#pragma once
#include <array>
#include <algorithm>
#include <string>

namespace sm {

constexpr int kBypass = 0, kMix = 1, kOut = 2;
constexpr int kNumFuncs = 4;                       // Glitch, Blender, Poisson, Repeat
inline constexpr int kFuncStart[kNumFuncs] = {3, 16, 29, 42};
inline constexpr int kFuncSize[kNumFuncs]  = {13, 13, 13, 15};

// stereo
constexpr int kSpreadMin = 57, kSpreadMax = 58, kCrossMin = 59, kCrossMax = 60;
// Transform: energia
constexpr int kEInv = 61, kEDice = 62, kERecip = 63, kEMin = 64, kEMax = 65;
// Transform: finestra e bitcrush (freq/tempo)
constexpr int kWindow = 66, kPxMin = 67, kPxMax = 68, kShMin = 69, kShMax = 70;
// Transform: fase
constexpr int kPRobot = 71, kPWhisper = 72, kPQuant = 73, kPFreeze = 74, kPMin = 75, kPMax = 76;
// Transform: saturazione
constexpr int kSTanh = 77, kSGamma = 78, kSQuant = 79, kSMin = 80, kSMax = 81;
// feedback spettrale e blur
constexpr int kFbMin = 82, kFbMax = 83, kBlurOn = 84, kBlurMin = 85, kBlurMax = 86;
constexpr int kNumParams = 87;

constexpr int kNumWindows = 5;   // Hann, Hamming, Blackman, Triangle, Rect

// offset dentro ogni blocco funzione (oSMin/oSMax solo per Repeat)
enum FuncOff { oOn = 0, oWMin, oWMax, oDMin, oDMax, oHMin, oHMax,
               oFMin, oFMax, oFLo, oFHi, oXMin, oXMax, oSMin, oSMax };

struct ParamDef {
    std::string name, symbol, unit;
    float min, max, def;
    bool log, toggle, integer;
};

inline std::array<ParamDef, kNumParams> buildTable() {
    std::array<ParamDef, kNumParams> t;
    auto TG = [&](int id, const char* n, const char* s) { t[id] = {n, s, "", 0, 1, 0, false, true, true}; };
    auto PC = [&](int id, const char* n, const char* s, float def) { t[id] = {n, s, "%", 0, 100, def, false, false, false}; };

    t[kBypass] = {"Bypass", "bypass", "", 0, 1, 0, false, true, true};
    t[kMix]    = {"Mix", "mix", "%", 0, 100, 100, false, false, false};
    t[kOut]    = {"Output", "output", "dB", -24, 12, 0, false, false, false};

    const char* fn[4] = {"Glitch", "Blender", "Poisson", "Repeat"};
    const char* fs[4] = {"glitch", "blender", "poisson", "repeat"};
    const char* xn[4] = {"Amount", "Shift", "Depth", "Loop"};
    const char* xs[4] = {"amount", "shift", "depth", "loop"};
    const char* xu[4] = {"%", "bins", "%", "ms"};
    const float xmin[4] = {0, 1, 0, 12};
    const float xmax[4] = {100, 1024, 100, 700};
    const bool  xlog[4] = {false, true, false, true};
    // wmin wmax dmin dmax hmin hmax fmin fmax xmin xmax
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
        if (kFuncSize[f] == 15) {
            t[b + oSMin] = {P + " Speed Min", S + "_smin", "x", 0.25f, 4, 1, true, false, false};
            t[b + oSMax] = {P + " Speed Max", S + "_smax", "x", 0.25f, 4, 1, true, false, false};
        }
    }

    PC(kSpreadMin, "Spread Min", "spread_min", 100);  PC(kSpreadMax, "Spread Max", "spread_max", 100);
    PC(kCrossMin, "Cross-talk Min", "cross_min", 0);  PC(kCrossMax, "Cross-talk Max", "cross_max", 0);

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

    PC(kFbMin, "Feedback Min", "fb_min", 0); PC(kFbMax, "Feedback Max", "fb_max", 0);
    TG(kBlurOn, "Blur On", "blur_on");
    PC(kBlurMin, "Blur Min", "blur_min", 20); PC(kBlurMax, "Blur Max", "blur_max", 60);
    return t;
}

inline const ParamDef& def(int id) {
    static const std::array<ParamDef, kNumParams> t = buildTable();
    return t[id];
}

} // namespace sm
