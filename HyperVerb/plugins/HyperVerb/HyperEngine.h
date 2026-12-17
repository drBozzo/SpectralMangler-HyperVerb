// HyperVerb – 4D FDN reverb engine (stereo stage)
// 16 delay lines = 16 points of a 4D shape. W axis = silence.
// Spectral explosion: input split into harmonic / percussive / noise / formant; each stream
// is injected into its own cell of lines and displaced in 4D (exploded view).
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>
#include "Spectral.h"

// Build variants: HV_REVERB_ONLY -> no spectral split/explosion (no latency).
//                 HV_IO_LINKED   -> output format follows the input format selector (mono/stereo/ambi).
#ifndef HV_REVERB_ONLY
#define HV_REVERB_ONLY 0
#endif
#ifndef HV_IO_LINKED
#define HV_IO_LINKED 0
#endif

namespace hv {

static constexpr bool kSpectral = !HV_REVERB_ONLY;
static constexpr bool kIOLinked = HV_IO_LINKED;

enum Param {
    kShape, kSizeX, kSizeY, kSizeZ, kSizeW, kRT60, kDamp, kDiffusion,
    kSilence, kSoft, kAbsorb,
    kSpdXW, kSpdYW, kSpdZW, kSpdXY, kSpdXZ, kSpdYZ,
    kExplode, kSeparation, kLvlHarm, kLvlPerc, kLvlNoise, kLvlForm,
    kPredelay, kWidth, kMix, kOrder, kWetGain, kInMode, kOutMode, kLatMode,
    kDir,                                   // 4 x (Azimuth, Elevation, W): explosion direction of H, T, N, F
    // output parameters (live data for the UI, host-agnostic)
    kOutAngle = kDir + 12, kOutStream = kOutAngle + 6, kOutLine = kOutStream + 4, kNumParams = kOutLine + 16 };
static const int kNumInParams = kOutAngle;

enum Shape { kTesseract, kOrthoplex, k24Cell, kCliffordTorus, kGlome, kSimplex, kNumShapes };
static const char* const kShapeNames[kNumShapes] = {
    "Tesseract (8-cell)", "16-cell", "24-cell", "Clifford torus", "Glome (3-sphere)", "5-cell (simplex)" };

struct ParamDef { const char* name; const char* symbol; const char* unit; float min, max, def; bool log, integer; bool output = false; };

static const ParamDef kDefs[kNumParams] = {
    {"Shape",          "shape",     "",   0.f,   5.f,     0.f,   false, true},
    {"Size X",         "size_x",    "m",  1.f,   60.f,    12.f,  true,  false},
    {"Size Y",         "size_y",    "m",  1.f,   60.f,    9.f,   true,  false},
    {"Size Z",         "size_z",    "m",  1.f,   60.f,    6.f,   true,  false},
    {"Size W",         "size_w",    "m",  1.f,   60.f,    15.f,  true,  false},
    {"RT60",           "rt60",      "s",  0.1f,  30.f,    3.f,   true,  false},
    {"Damping",        "damp",      "Hz", 500.f, 20000.f, 8000.f,true,  false},
    {"Diffusion",      "diffusion", "",   0.f,   1.f,     0.6f,  false, false},
    {"Silence W",      "silence",   "",   -2.f,  2.f,     2.f,   false, false},
    {"Silence Soft",   "soft",      "",   0.01f, 1.f,     0.2f,  true,  false},
    {"Absorb W",       "absorb",    "",   0.f,   1.f,     0.f,   false, false},
    {"Speed XW",       "rot_xw",    "Hz", -2.f,  2.f,     0.f,   false, false},
    {"Speed YW",       "rot_yw",    "Hz", -2.f,  2.f,     0.f,   false, false},
    {"Speed ZW",       "rot_zw",    "Hz", -2.f,  2.f,     0.f,   false, false},
    {"Speed XY",       "rot_xy",    "Hz", -2.f,  2.f,     0.f,   false, false},
    {"Speed XZ",       "rot_xz",    "Hz", -2.f,  2.f,     0.f,   false, false},
    {"Speed YZ",       "rot_yz",    "Hz", -2.f,  2.f,     0.f,   false, false},
    {"Explode",        "explode",   "",   0.f,   1.f,     0.f,   false, false},
    {"Separation",     "separation","",   1.f,   4.f,     2.f,   false, false},
    {"Harmonic Level", "lvl_harm",  "",   0.f,   2.f,     1.f,   false, false},
    {"Transient Level","lvl_perc",  "",   0.f,   2.f,     1.f,   false, false},
    {"Noise Level",    "lvl_noise", "",   0.f,   2.f,     1.f,   false, false},
    {"Formant Level",  "lvl_form",  "",   0.f,   2.f,     1.f,   false, false},
    {"Predelay",       "predelay",  "ms", 0.f,   500.f,   10.f,  false, false},
    {"Width",          "width",     "",   0.f,   1.f,     1.f,   false, false},
    {"Mix",            "mix",       "",   0.f,   1.f,     0.35f, false, false},
    {"Ambi Order",     "order",     "",   1.f,   7.f,     3.f,   false, true},
    {"Wet Gain",       "wet_gain",  "dB", -24.f, 24.f,    0.f,   false, false},
    {"Input",          "in_mode",   "",   0.f,   2.f,     1.f,   false, true},
    {"Output",         "out_mode",  "",   0.f,   2.f,     1.f,   false, true},
    {"Latency",        "latency",   "",   0.f,   3.f,     1.f,   false, true},     // 0: 5 ms, 1: 11 ms, 2: 21 ms, 3: 43 ms (HQ)
    // explosion directions (defaults = the original fixed cells: H front, T left/up, N right/toward silence, F back/down)
    {"H Azimuth",  "h_az", "deg", -180.f, 180.f, 0.00f, false, false},
    {"H Elevation","h_el", "deg", -90.f,  90.f,  0.00f, false, false},
    {"H W",        "h_w",  "",    -1.f,   1.f,   -0.60f, false, false},
    {"T Azimuth",  "t_az", "deg", -180.f, 180.f, 90.00f, false, false},
    {"T Elevation","t_el", "deg", -90.f,  90.f,  36.87f, false, false},
    {"T W",        "t_w",  "",    -1.f,   1.f,   0.00f, false, false},
    {"N Azimuth",  "n_az", "deg", -180.f, 180.f, -90.00f, false, false},
    {"N Elevation","n_el", "deg", -90.f,  90.f,  0.00f, false, false},
    {"N W",        "n_w",  "",    -1.f,   1.f,   0.60f, false, false},
    {"F Azimuth",  "f_az", "deg", -180.f, 180.f, 180.00f, false, false},
    {"F Elevation","f_el", "deg", -90.f,  90.f,  -26.57f, false, false},
    {"F W",        "f_w",  "",    -1.f,   1.f,   -0.45f, false, false},
    {"~Angle XW","o_ang_xw","rad",0,6.2832f,0,false,false,true}, {"~Angle YW","o_ang_yw","rad",0,6.2832f,0,false,false,true},
    {"~Angle ZW","o_ang_zw","rad",0,6.2832f,0,false,false,true}, {"~Angle XY","o_ang_xy","rad",0,6.2832f,0,false,false,true},
    {"~Angle XZ","o_ang_xz","rad",0,6.2832f,0,false,false,true}, {"~Angle YZ","o_ang_yz","rad",0,6.2832f,0,false,false,true},
    {"~Level H","o_lvl_h","",0,1,0,false,false,true}, {"~Level T","o_lvl_t","",0,1,0,false,false,true},
    {"~Level N","o_lvl_n","",0,1,0,false,false,true}, {"~Level F","o_lvl_f","",0,1,0,false,false,true},
    {"~Line 1","o_line1","",0,1,0,false,false,true},   {"~Line 2","o_line2","",0,1,0,false,false,true},
    {"~Line 3","o_line3","",0,1,0,false,false,true},   {"~Line 4","o_line4","",0,1,0,false,false,true},
    {"~Line 5","o_line5","",0,1,0,false,false,true},   {"~Line 6","o_line6","",0,1,0,false,false,true},
    {"~Line 7","o_line7","",0,1,0,false,false,true},   {"~Line 8","o_line8","",0,1,0,false,false,true},
    {"~Line 9","o_line9","",0,1,0,false,false,true},   {"~Line 10","o_line10","",0,1,0,false,false,true},
    {"~Line 11","o_line11","",0,1,0,false,false,true}, {"~Line 12","o_line12","",0,1,0,false,false,true},
    {"~Line 13","o_line13","",0,1,0,false,false,true}, {"~Line 14","o_line14","",0,1,0,false,false,true},
    {"~Line 15","o_line15","",0,1,0,false,false,true}, {"~Line 16","o_line16","",0,1,0,false,false,true},
};

struct Preset { const char* name; float v[kNumParams]; };
static const int kNumPresets = 8;
static const Preset kPresets[kNumPresets] = {
 // Shape, X,Y,Z,W, RT60, Damp, Diff, Sil, Soft, Abs | XW,YW,ZW,XY,XZ,YZ | Expl, Sep, H, P, N, F | Pre, Wid, Mix, Order
 {"Tesseract Room",       {0, 8, 6, 4, 5, 1.2f, 9000, 0.8f, 2, 0.2f, 0, 0, 0, 0, 0, 0, 0, 0, 2, 1, 1, 1, 1, 5, 1, 0.3f, 3}},
 {"Hyper Hall",           {0, 30, 22, 15, 40, 4, 7000, 0.8f, 2, 0.2f, 0, 0, 0, 0, 0, 0, 0, 0, 2, 1, 1, 1, 1, 20, 1, 0.35f, 3}},
 {"Folding Into Silence", {0, 20, 14, 10, 25, 10, 6000, 0.15f, 0, 0.08f, 0, 0.31f, 0.19f, 0.11f, -0.13f, 0, 0.05f, 0, 2, 1, 1, 1, 1, 15, 1, 0.5f, 3}},
 {"W Corridor",           {0, 4, 4, 4, 60, 6, 10000, 0.3f, 0.3f, 0.3f, 0.5f, 0, 0.6f, 0, 0.25f, 0, 0, 0, 2, 1, 1, 1, 1, 0, 0.8f, 0.4f, 3}},
 {"Exploded Glome",       {4, 18, 18, 18, 18, 7, 8000, 0.2f, 1, 0.25f, 0.3f, 0.05f, 0, 0.09f, 0.12f, 0, 0, 0.8f, 2.5f, 1, 1, 1.2f, 1, 10, 1, 0.5f, 3}},
 {"Torus Spin",           {3, 12, 12, 10, 10, 5, 9000, 0.4f, 2, 0.2f, 0, 0, 0, 0, 0.4f, 0, -0.15f, 0.4f, 2, 1, 0.8f, 1, 1, 10, 1, 0.45f, 3}},
 {"24-cell Crystal",      {2, 15, 15, 15, 15, 6, 12000, 0.5f, 0.6f, 0.3f, 0.2f, 0.1f, -0.07f, 0, 0, 0.05f, 0, 0.6f, 3, 1.2f, 0.7f, 0.8f, 1, 10, 1, 0.45f, 3}},
 {"Simplex Shards",       {5, 25, 10, 15, 30, 9, 5000, 0.1f, 0.8f, 0.15f, 0.4f, 0.2f, 0.13f, -0.17f, 0, 0, 0, 1, 3, 1, 1.3f, 1, 1, 30, 1, 0.5f, 3}},
};

class Engine {
public:
    static constexpr int N = 16, NS = 4, kMaxOrder = 7, kMaxCh = 64;

    Engine() { for (int i = 0; i < kNumParams; ++i) p[i] = kDefs[i].def; fft.init(Splitter::N); }

    void setParam(int i, float v) { p[i] = v; dirty = true; }

    // Shape proportions from Size X/Y/Z/W, normalised to their mean (equal sizes -> 1).
    static void shapeScale(const float* prm, float* sc4) {
        const float m = 0.25f * (prm[kSizeX] + prm[kSizeY] + prm[kSizeZ] + prm[kSizeW]);
        for (int k = 0; k < 4; ++k) sc4[k] = std::min(std::max(prm[kSizeX + k] / m, 0.25f), 2.5f);
    }

    // Explosion direction of stream s (0 H, 1 T, 2 N, 3 F) from its Azimuth / Elevation / W parameters.
    // Unit 4D vector: the 3D part points to (az, el), W > 0 pushes the cell toward silence.
    static void dirFromParams(const float* prm, int s, float* d) {
        const float az = prm[kDir + 3 * s] * (float)(M_PI / 180.0), el = prm[kDir + 3 * s + 1] * (float)(M_PI / 180.0);
        const float w = std::min(std::max(prm[kDir + 3 * s + 2], -1.f), 1.f), r = std::sqrt(1.f - w * w);
        d[0] = r * std::cos(el) * std::cos(az); d[1] = r * std::cos(el) * std::sin(az); d[2] = r * std::sin(el); d[3] = w;
    }

    // --- read-only access for the UI ---
    void buildGeometryOnly(int sh) { shape = sh; buildShape(sh); }
    const float* point(int i) const { return P[i]; }
    int groupOf(int i) const { return group[i]; }
    const float* direction(int s) const { return dir[s]; }
    double angle(int k) const { double a = std::fmod(ang[k], 2.0 * M_PI); return a < 0 ? a + 2.0 * M_PI : a; }
    float lineLevel(int i) const { return lineLvl[i]; }
    float streamLevel(int s) const { return strLvl[s]; }
    float silenceGain(int i) const { return sil[i]; }
    float delayMs(int i) const { return dCur[i] * 1000.f / (float)fs; }
    const Splitter& splitter(int c) const { return split[c]; }

    void prepare(double sampleRate) {
        fs = sampleRate;
        const int need = nextPow2((int)(0.8 * fs) + 8);
        mask = need - 1;
        for (auto& b : line) b.assign(need, 0.f);
        const int pneed = nextPow2((int)(0.55 * fs) + 8);
        pmask = pneed - 1;
        for (auto& b : pre) b.assign(pneed, 0.f);
        for (auto& sp : split) sp.prepare(&fft);
        wpos = ppos = 0;
        for (double& a : ang) a = 0.0;
        for (int i = 0; i < N; ++i) lp[i] = 0.f;
        smooth = 1.f - std::exp(-1.f / (0.02f * (float)fs));
        slew   = 1.f - std::exp(-1.f / (0.05f * (float)fs));
        shape = -1;
        updateGeometry();
        dirty = false;
        for (int i = 0; i < N; ++i) dCur[i] = dTgt[i];
        updateRotation(0);
        for (int i = 0; i < N; ++i) { sil[i] = silT[i]; gl[i] = glT[i]; gr[i] = grT[i]; }
        updateSH(kMaxOrder);
        for (int i = 0; i < N; ++i) for (int ch = 0; ch < kMaxCh; ++ch) yPrev[i][ch] = yTgt[i][ch];
        shSN3D(kMaxOrder, (float)M_PI / 6.f, 0.f, yDry[0]);     // dry L at +30 deg
        shSN3D(kMaxOrder, -(float)M_PI / 6.f, 0.f, yDry[1]);    // dry R at -30 deg
        shSN3D(kMaxOrder, 0.f, 0.f, yDry[2]);                   // dry mono at front
    }

    // Latency of the wet (spectral) path, informative only (dry is not delayed).
    static constexpr int kWetLatency = Splitter::N;

    // in: nIn channels (2 = stereo build, 64 = ambi build). Input mode: 0 mono, 1 stereo, 2 ambisonic (FOA used
    // for injection, all channels passed as dry). out: nOut == 2 -> stereo, else ambisonic ACN/SN3D (kOrder).
    void process(const float* const* in, int nIn, float** out, int nOut, int n) {
        if (dirty) { updateGeometry(); dirty = false; }
        updateRotation(n);
        int order = (int)std::lround(p[kOrder]);
        order = order < 1 ? 1 : (order > kMaxOrder ? kMaxOrder : order);
        nCh = (order + 1) * (order + 1);
        if (nCh > nOut) nCh = nOut;
        if (nOut > 2) updateSH(order);   // cheap enough to keep SH current in every mode

        int mode = (int)std::lround(p[kInMode]);
        if (mode == 2 && nIn < 4) mode = 1;
        // output format: linked build follows the input selector, otherwise fixed by the channel count
        int omode = kIOLinked ? (int)std::lround(p[kOutMode]) : (nOut == 2 ? 1 : 2);
        if (omode == 2 && nOut < 4) omode = 1;
        omode = omode < 0 ? 0 : (omode > 2 ? 2 : omode);
        const int nSplit = nIn >= 4 ? 4 : 2;
        int preDeff = preD;              // the spectral latency is taken out of the predelay (wet path only)
        for (int c = 0; c < nSplit; ++c) {
            split[c].setBeta(p[kSeparation]);
            split[c].setMaskSource(mode == 2 && c > 0 ? &split[0] : nullptr);   // FOA: masks from W
            split[c].setMode((int)std::lround(p[kLatMode]));                     // low-latency FIR or STFT/OLA
        }

        if (kSpectral) preDeff = std::max(0, preD - split[0].latency());
        const float width = p[kWidth], a = dampA;
        // equal-power dry/wet; wet normalised for RT60 (wetComp) + user Wet Gain
        const float dryG = std::cos(p[kMix] * (float)M_PI * 0.5f);
        const float wetG = std::sin(p[kMix] * (float)M_PI * 0.5f) * std::pow(10.f, p[kWetGain] / 20.f);
        const float absorb = p[kAbsorb], e = kSpectral ? p[kExplode] : 0.f;
        const float th = p[kDiffusion] * (float)M_PI * 0.5f, dc = std::cos(th), ds = std::sin(th);
        float lvl[NS] = {p[kLvlHarm], p[kLvlPerc], p[kLvlNoise], p[kLvlForm]};
        if (!kSpectral) { lvl[0] = 1.f; lvl[1] = lvl[2] = lvl[3] = 0.f; }
        float injW[N][NS];
        for (int i = 0; i < N; ++i)
            for (int s = 0; s < NS; ++s)
                injW[i][s] = lvl[s] * ((1.f - e) + (group[i] == s ? 2.f * e : 0.f)) * inSign[i] * 0.25f;   // 2e: same energy when a stream feeds only its 4 lines

        // FOA beam per line: cardioid toward the (rotated, exploded) line direction, ACN: W Y Z X
        float beam[N][3];
        for (int i = 0; i < N; ++i) {
            const float r = std::sqrt(vr[i][0] * vr[i][0] + vr[i][1] * vr[i][1] + vr[i][2] * vr[i][2]) + 1e-6f;
            beam[i][0] = vr[i][1] / r; beam[i][1] = vr[i][2] / r; beam[i][2] = vr[i][0] / r;   // weights for Y, Z, X
        }

        float x[N], xs[N], st[4][NS] = {}, tap[N], lacc[N] = {}, sacc[NS] = {};
        for (int t = 0; t < n; ++t) {
            float l, r;
            if (mode == 0)      { l = r = 0.5f * (in[0][t] + (nIn > 1 ? in[1][t] : in[0][t])); }
            else                { l = in[0][t]; r = nIn > 1 ? in[1][t] : l; }

            if (!kSpectral) {                                                            // raw input in stream 0
                if (mode == 2) for (int c = 0; c < 4; ++c) st[c][0] = in[c][t];
                else { st[0][0] = l; st[1][0] = r; }
            } else if (mode == 2) {
                for (int c = 0; c < 4; ++c) split[c].process(in[c][t], st[c]);          // W first: masks for Y Z X
            } else {
                split[0].process(mode == 0 ? l : l, st[0]);
                split[1].process(mode == 0 ? l : r, st[1]);
                for (int c = 2; c < nSplit; ++c) { float z[NS]; split[c].process(0.f, z); }
            }

            for (int c = 0; c < 4; ++c)
                for (int s = 0; s < NS; ++s) pre[c * NS + s][ppos] = st[c][s];
            const int rp = (ppos - preDeff) & pmask;
            for (int c = 0; c < 4; ++c)
                for (int s = 0; s < NS; ++s) st[c][s] = pre[c * NS + s][rp];
            for (int s = 0; s < NS; ++s) sacc[s] += mode == 2 ? 2.f * st[0][s] * st[0][s] : st[0][s] * st[0][s] + st[1][s] * st[1][s];
            ppos = (ppos + 1) & pmask;

            float wl = 0.f, wr = 0.f;
            for (int i = 0; i < N; ++i) {
                dCur[i] += (dTgt[i] - dCur[i]) * slew;
                const double rpos = (double)wpos - dCur[i];
                const int i0 = (int)std::floor(rpos);
                const float fr = (float)(rpos - i0);
                const float* b = line[i].data();
                const float y0 = b[i0 & mask], y1 = b[(i0 + 1) & mask];
                const float y = (y0 + fr * (y1 - y0)) * g[i];
                lp[i] = y + a * (lp[i] - y);
                x[i] = lp[i];
                sil[i] += (silT[i] - sil[i]) * smooth;
                gl[i]  += (glT[i]  - gl[i])  * smooth;
                gr[i]  += (grT[i]  - gr[i])  * smooth;
                tap[i] = x[i] * sil[i] * wetComp;
                lacc[i] += x[i] * x[i];
                wl += tap[i] * gl[i];
                wr += tap[i] * gr[i];
            }
            for (int i = 0; i < N; ++i) { x[i] *= 1.f - absorb * (1.f - sil[i]); xs[i] = x[i]; }
            // diffusion: A = cos(th) I + sin(th) K, K = [[0,-H8],[H8,0]] skew-orthogonal -> A orthogonal (lossless)
            skewMix(x);
            for (int i = 0; i < N; ++i) {
                float in4[NS];
                if (mode == 2) {                                   // source direction decides which lines are fed
                    for (int s = 0; s < NS; ++s)
                        in4[s] = 0.5f * (st[0][s] + beam[i][0] * st[1][s] + beam[i][1] * st[2][s] + beam[i][2] * st[3][s]) * 1.41f;
                } else {
                    for (int s = 0; s < NS; ++s) in4[s] = st[mode == 0 ? 0 : chan[i]][s];
                }
                const float inj = injW[i][0] * in4[0] + injW[i][1] * in4[1] + injW[i][2] * in4[2] + injW[i][3] * in4[3];
                line[i][wpos] = dc * xs[i] + ds * x[i] + inj;
            }
            wpos = (wpos + 1) & mask;

            if (omode == 0) {                          // mono out: W, or L+R average
                const float dry = mode == 2 ? l : 0.5f * (l + r);
                out[0][t] = dry * dryG + 0.70710678f * (wl + wr) * wetG;
            } else if (omode == 1) {
                // ambi in -> stereo: two cardioids at +-90 deg from W and Y
                const float dL = mode == 2 ? 0.70710678f * (l + r) : l;
                const float dR = mode == 2 ? 0.70710678f * (l - r) : r;
                const float m = 0.5f * (wl + wr), sd = 0.5f * (wl - wr) * width;
                out[0][t] = dL * dryG + (m + sd) * wetG;
                out[1][t] = dR * dryG + (m - sd) * wetG;
            } else {                                   // ambisonic ACN / SN3D
                const float f = (float)(t + 1) / (float)n;
                for (int ch = 0; ch < nCh; ++ch) {
                    float dry;
                    if (mode == 2)      dry = ch < nIn ? in[ch][t] : 0.f;                 // pass-through
                    else if (mode == 0) dry = l * yDry[2][ch];                             // mono: front
                    else                dry = l * yDry[0][ch] + r * yDry[1][ch];           // stereo: +-30 deg
                    float w = 0.f;
                    for (int i = 0; i < N; ++i) w += tap[i] * (yPrev[i][ch] + f * (yTgt[i][ch] - yPrev[i][ch]));
                    out[ch][t] = dry * dryG + w * wetG;
                }
            }
        }
        // meters for the UI (peak-hold with release)
        const float inv = n > 0 ? 1.f / n : 0.f;
        for (int i = 0; i < N; ++i) lineLvl[i] = std::max(std::sqrt(lacc[i] * inv), lineLvl[i] * 0.85f);
        for (int s = 0; s < NS; ++s) strLvl[s] = std::max(std::sqrt(0.5f * sacc[s] * inv), strLvl[s] * 0.85f);
        if (omode == 2) for (int i = 0; i < N; ++i) for (int ch = 0; ch < nCh; ++ch) yPrev[i][ch] = yTgt[i][ch];
        const int used = omode == 2 ? nCh : (omode == 1 ? 2 : 1);
        for (int ch = used; ch < nOut; ++ch) std::fill(out[ch], out[ch] + n, 0.f);
    }

private:
    static int nextPow2(int v) { int p2 = 1; while (p2 < v) p2 <<= 1; return p2; }

    static void hadamard8(float* x) {
        for (int h = 1; h < 8; h <<= 1)
            for (int i = 0; i < 8; i += h << 1)
                for (int j = i; j < i + h; ++j) {
                    const float a = x[j], b = x[j + h];
                    x[j] = a + b; x[j + h] = a - b;
                }
        for (int i = 0; i < 8; ++i) x[i] *= 0.35355339f;
    }

    static void skewMix(float* x) {           // x <- K x
        float a[8], b[8];
        for (int i = 0; i < 8; ++i) { a[i] = x[i]; b[i] = x[i + 8]; }
        hadamard8(a); hadamard8(b);
        for (int i = 0; i < 8; ++i) { x[i] = -b[i]; x[i + 8] = a[i]; }
    }

    // Real spherical harmonics, ACN order, SN3D normalisation, no Condon-Shortley phase (AmbiX).
    static void shSN3D(int order, float az, float el, float* Y) {
        const double x = std::sin(el), c = std::cos(el);
        double P[kMaxOrder + 1][kMaxOrder + 1] = {};
        for (int m = 0; m <= order; ++m) {
            double pmm = 1.0;
            for (int k = 1; k <= m; ++k) pmm *= (2.0 * k - 1.0) * c;
            P[m][m] = pmm;
            if (m + 1 <= order) P[m + 1][m] = x * (2.0 * m + 1.0) * pmm;
            for (int l = m + 2; l <= order; ++l)
                P[l][m] = ((2.0 * l - 1.0) * x * P[l - 1][m] - (l + m - 1.0) * P[l - 2][m]) / (l - m);
        }
        for (int l = 0; l <= order; ++l)
            for (int m = -l; m <= l; ++m) {
                const int am = m < 0 ? -m : m;
                double fr = 1.0;
                for (int k = l - am + 1; k <= l + am; ++k) fr *= k;
                const double nrm = std::sqrt((am == 0 ? 1.0 : 2.0) / fr);
                const double trig = m < 0 ? std::sin(am * az) : std::cos(am * az);
                Y[l * l + l + m] = (float)(nrm * P[l][am] * trig);
            }
    }

    void updateSH(int order) {
        for (int i = 0; i < N; ++i) {
            const float az = std::atan2(vr[i][1], vr[i][0]);
            const float el = std::atan2(vr[i][2], std::sqrt(vr[i][0] * vr[i][0] + vr[i][1] * vr[i][1]));
            shSN3D(order, az, el, yTgt[i]);
        }
    }

    static void normalize(float* v) {
        const float r = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2] + v[3] * v[3]) + 1e-9f;
        for (int k = 0; k < 4; ++k) v[k] /= r;
    }

    // 16 points on the chosen 4D shape (unit radius).
    void buildShape(int sh) {
        for (int i = 0; i < N; ++i) {
            float* v = P[i];
            switch (sh) {
            default:
            case kTesseract:
                for (int k = 0; k < 4; ++k) v[k] = ((i >> k) & 1) ? 0.5f : -0.5f;
                break;
            case kOrthoplex: {                      // 8 vertices, each used by 2 lines
                const int j = i & 7, k = j >> 1;
                v[0] = v[1] = v[2] = v[3] = 0.f; v[k] = (j & 1) ? -1.f : 1.f;
                break; }
            case k24Cell:                           // 8 axis vertices + 8 even-parity half vertices
                if (i < 8) { const int k = i >> 1; v[0] = v[1] = v[2] = v[3] = 0.f; v[k] = (i & 1) ? -1.f : 1.f; }
                else {
                    int cnt = 0, m = 0;
                    for (m = 0; m < 16; ++m) if ((__builtin_popcount(m) & 1) == 0 && cnt++ == i - 8) break;
                    for (int k = 0; k < 4; ++k) v[k] = ((m >> k) & 1) ? 0.5f : -0.5f;
                }
                break;
            case kCliffordTorus: {
                const float a = (float)M_PI * 0.5f * (i & 3) + (float)M_PI * 0.25f;
                const float b = (float)M_PI * 0.5f * (i >> 2) + (float)M_PI * 0.125f * (i & 1);
                v[0] = std::cos(a); v[1] = std::sin(a); v[2] = std::cos(b); v[3] = std::sin(b);
                break; }
            case kGlome: {
                const float eta = ((i >> 2) + 0.5f) * 0.25f * (float)M_PI * 0.5f;
                const float a = (float)M_PI * 0.5f * (i & 3) + 0.6f * (i >> 2);
                const float b = (float)M_PI * 0.5f * ((i + (i >> 2)) & 3) + 0.3f * (i >> 2);
                v[0] = std::cos(eta) * std::cos(a); v[1] = std::cos(eta) * std::sin(a);
                v[2] = std::sin(eta) * std::cos(b); v[3] = std::sin(eta) * std::sin(b);
                break; }
            case kSimplex: {
                static const float S[5][4] = {
                    { 0.3162f,  0.4082f,  0.5774f,  1.f},
                    { 0.3162f,  0.4082f,  0.5774f, -1.f},
                    { 0.3162f,  0.4082f, -1.1547f,  0.f},
                    { 0.3162f, -1.2247f,  0.f,      0.f},
                    {-1.2649f,  0.f,      0.f,      0.f}};
                for (int k = 0; k < 4; ++k) v[k] = S[i % 5][k];
                break; }
            }
            normalize(v);
            inSign[i] = (__builtin_popcount(i) & 1) ? -1.f : 1.f;
            chan[i] = v[1] > 1e-3f ? 0 : (v[1] < -1e-3f ? 1 : (i & 1));
        }

        // balanced assignment of lines to the 3 spectral cells (6/5/5)
        static const float D[NS][4] = {
            { 0.8f,  0.f,   0.f,  -0.6f },  // harmonic: front, away from silence
            { 0.f,   0.8f,  0.6f,  0.f  },  // transients: left / up
            { 0.f,  -0.8f,  0.f,   0.6f },  // noise: right, toward silence
            {-0.8f,  0.f,  -0.4f, -0.45f}}; // formants: back / down
        for (int s = 0; s < NS; ++s) for (int k = 0; k < 4; ++k) dir[s][k] = D[s][k];
        int cap[NS] = {4, 4, 4, 4};
        bool done[N] = {false};
        for (int it = 0; it < N; ++it) {
            float best = -1e9f; int bi = 0, bs = 0;
            for (int i = 0; i < N; ++i) {
                if (done[i]) continue;
                for (int s = 0; s < NS; ++s) {
                    if (!cap[s]) continue;
                    const float d = P[i][0] * D[s][0] + P[i][1] * D[s][1] + P[i][2] * D[s][2] + P[i][3] * D[s][3];
                    if (d > best) { best = d; bi = i; bs = s; }
                }
            }
            done[bi] = true; group[bi] = bs; --cap[bs];
        }
    }

    void updateGeometry() {
        const int sh = (int)std::lround(p[kShape]);
        if (sh != shape) { shape = sh; buildShape(sh); }

        const float d[4] = {p[kSizeX], p[kSizeY], p[kSizeZ], p[kSizeW]};
        const float rt = p[kRT60] > 0.05f ? p[kRT60] : 0.05f;
        float g2 = 0.f;
        for (int i = 0; i < N; ++i) {
            float meters;
            if (shape == kTesseract) {              // 4D box image-source distance
                static const float q[4] = {1.5f, 1.75f, 2.25f, 2.5f};
                float s2 = 0.f;
                for (int k = 0; k < 4; ++k) {
                    const float m = P[i][k] > 0.f ? q[k] : 1.f;
                    s2 += (m * d[k]) * (m * d[k]);
                }
                meters = std::sqrt(s2);
            } else {                                // chord to a partner point + radius, golden jitter
                const int j = (i * 5 + 3) & 15;
                float c2 = 0.f, r2 = 0.f;
                for (int k = 0; k < 4; ++k) {
                    const float dc = (P[i][k] - P[j][k]) * d[k], dr = P[i][k] * d[k];
                    c2 += dc * dc; r2 += dr * dr;
                }
                const float gold = std::fmod(i * 0.6180339887f, 1.f);
                meters = (std::sqrt(c2) + 0.5f * std::sqrt(r2)) * (1.f + 0.6f * gold);
            }
            float samp = meters / 343.f * (float)fs + 17.f * i;
            if (samp < 64.f) samp = 64.f;
            if (samp > (float)(mask - 4)) samp = (float)(mask - 4);
            dTgt[i] = samp;
            g[i] = std::pow(10.f, -3.f * samp / (rt * (float)fs));
            g2 += g[i] * g[i];
        }
        // steady-state gain of the network ~ 1/sqrt(1-g^2): normalise so wet RMS ~ input RMS
        // (16 lines x 0.25 injection x ~0.7 pan -> 1/(4*0.25*0.7) = 1.43)
        wetComp = 1.43f * std::sqrt(std::max(1.f - g2 / N, 1e-4f));
        dampA = std::exp(-2.f * (float)M_PI * p[kDamp] / (float)fs);
        preD = (int)(p[kPredelay] * 0.001f * (float)fs);
        if (preD > pmask - 1) preD = pmask - 1;
    }

    // Exploded points rotated in all 6 planes (sign of speed = direction).
    void updateRotation(int n) {
        static const int pa[6] = {0, 1, 2, 0, 0, 1};
        static const int pb[6] = {3, 3, 3, 1, 2, 2};
        static const int pp[6] = {kSpdXW, kSpdYW, kSpdZW, kSpdXY, kSpdXZ, kSpdYZ};
        float c[6], sn[6];
        for (int k = 0; k < 6; ++k) {
            ang[k] = std::fmod(ang[k] + 2.0 * M_PI * p[pp[k]] * n / fs, 2.0 * M_PI);
            c[k] = (float)std::cos(ang[k]); sn[k] = (float)std::sin(ang[k]);
        }
        const float soft = p[kSoft] > 0.005f ? p[kSoft] : 0.005f;
        const float e = kSpectral ? p[kExplode] : 0.f;
        for (int s = 0; s < NS; ++s) dirFromParams(p, s, dir[s]);   // user directions (line cells stay as assigned)
        float sc4[4];
        shapeScale(p, sc4);
        for (int i = 0; i < N; ++i) {
            float v[4];
            for (int k = 0; k < 4; ++k) v[k] = P[i][k] * sc4[k] + e * dir[group[i]][k];
            for (int k = 0; k < 6; ++k) {
                const float a = v[pa[k]], b = v[pb[k]];
                v[pa[k]] = a * c[k] - b * sn[k];
                v[pb[k]] = a * sn[k] + b * c[k];
            }
            silT[i] = 0.5f * (1.f - std::tanh((v[3] - p[kSilence]) / soft));
            const float r3 = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]) + 1e-6f;
            vr[i][0] = v[0]; vr[i][1] = v[1]; vr[i][2] = v[2];
            const float pan = v[1] / r3;
            glT[i] = std::sqrt(0.5f * (1.f + pan));
            grT[i] = std::sqrt(0.5f * (1.f - pan));
        }
    }

    double fs = 48000.0;
    float p[kNumParams];
    bool dirty = true;
    int shape = -1;

    FFT fft;
    Splitter split[4];

    std::vector<float> line[N], pre[4 * NS];
    int mask = 0, pmask = 0, wpos = 0, ppos = 0, preD = 0;

    float P[N][4], dir[NS][4], inSign[N], vr[N][3] = {};
    float yTgt[N][kMaxCh] = {}, yPrev[N][kMaxCh] = {}, yDry[3][kMaxCh] = {};
    int nCh = 4;
    float lineLvl[N] = {}, strLvl[NS] = {};
    int group[N] = {0}, chan[N] = {0};
    float dCur[N], dTgt[N], g[N], lp[N], dampA = 0.f;
    float sil[N], silT[N], gl[N], glT[N], gr[N], grT[N];
    float smooth = 0.001f, slew = 0.0005f, wetComp = 0.3f;
    double ang[6] = {0, 0, 0, 0, 0, 0};
};

} // namespace hv
