// Exploder – spectral "exploded view" spatialiser.
// Input split into harmonic / transient / noise / formant (HyperVerb Spectral.h).
// Each component travels on a straight vector from the centre to its point B:
// position = Explode * B. Near the centre a component is encoded less directionally (omni).
// Output "Direct": H / T / N / F on channels 1-4 (one component per speaker).
// Input and output formats are independent: mono / stereo / ambisonic ACN-SN3D (order 1..7).
// Latency (reported to the host) = FIR half-length (5/11/21 ms) or N for the STFT mode; the Dry Image
// path is delayed by the same amount.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>
#include "../HyperVerb/Spectral.h"

namespace ex {

using hv::FFT;
using hv::Splitter;

static constexpr int NS = 4, kMaxOrder = 7, kMaxCh = 64;

enum Param {
    kFormat, kOrder, kExplode, kSeparation, kImage,
    kLvl,                                   // 4 levels (H T N F)
    kVec = kLvl + NS,                       // per component: Az, El of the destination point
    kOutFormat = kVec + 2 * NS,             // output format: mono, stereo, ambi, direct
    kLatMode = kOutFormat + 1,              // 0: 5 ms, 1: 11 ms, 2: 21 ms, 3: 43 ms (STFT HQ)
    kNumInParams = kLatMode + 1,
    kOutLvl = kNumInParams,                 // output params: 4 stream levels (UI meters)
    kNumParams = kOutLvl + NS };

struct ParamDef { const char* name; const char* symbol; const char* unit; float min, max, def; bool integer; bool output = false; };

static const char* const kStreamName[NS] = {"Harmonic", "Transient", "Noise", "Formant"};
static const char* const kStreamTag[NS]  = {"H", "T", "N", "F"};

inline const ParamDef& def(int i) {
    static ParamDef d[kNumParams];
    static bool init = false;
    if (!init) {
        init = true;
        d[kFormat]     = {"Input",      "format",     "",   0.f,  2.f,  1.f,  true};
        d[kOutFormat]  = {"Output",     "out_format", "",   0.f,  3.f,  1.f,  true};
        d[kLatMode]    = {"Latency",    "latency",    "",   0.f,  3.f,  1.f,  true};
        d[kOrder]      = {"Ambi Order", "order",      "",   1.f,  7.f,  3.f,  true};
        d[kExplode]    = {"Explode",    "explode",    "",   0.f,  1.f,  0.5f, false};
        d[kSeparation] = {"Separation", "separation", "",   1.f,  4.f,  2.f,  false};
        d[kImage]      = {"Dry Image",  "image",      "",   0.f,  1.f,  0.f,  false};
        static const char* lvlSym[NS] = {"lvl_h", "lvl_t", "lvl_n", "lvl_f"};
        static const char* lvlName[NS] = {"Harmonic Level", "Transient Level", "Noise Level", "Formant Level"};
        // default vectors: all start in front, explode toward up / left / right / back
        static const float B[NS][2] = {{0.f, 60.f}, {90.f, 0.f}, {-90.f, 0.f}, {180.f, 0.f}};
        static char names[2 * NS][24], syms[2 * NS][16];
        static const char* part[2] = {"Az", "El"};
        static const char* psym[2] = {"az", "el"};
        for (int s = 0; s < NS; ++s) {
            d[kLvl + s] = {lvlName[s], lvlSym[s], "", 0.f, 2.f, 1.f, false};
            for (int k = 0; k < 2; ++k) {
                const int i = 2 * s + k;
                std::snprintf(names[i], sizeof names[i], "%s %s", kStreamTag[s], part[k]);
                std::snprintf(syms[i], sizeof syms[i], "%s_%s", kStreamTag[s], psym[k]);
                const bool az = k == 0;
                const float dv = B[s][k];
                d[kVec + i] = {names[i], syms[i], "deg", az ? -180.f : -90.f, az ? 180.f : 90.f, dv, false};
            }
            static char on[NS][24], os[NS][16];
            std::snprintf(on[s], sizeof on[s], "~Level %s", kStreamTag[s]);
            std::snprintf(os[s], sizeof os[s], "o_lvl_%s", kStreamTag[s]);
            d[kOutLvl + s] = {on[s], os[s], "", 0.f, 1.f, 0.f, false, true};
        }
    }
    return d[i];
}

// unit vector from azimuth / elevation in degrees (x front, y left, z up)
inline void dirOf(float azDeg, float elDeg, float* v) {
    const float az = azDeg * (float)M_PI / 180.f, el = elDeg * (float)M_PI / 180.f;
    v[0] = std::cos(el) * std::cos(az); v[1] = std::cos(el) * std::sin(az); v[2] = std::sin(el);
}

// current position of component s for parameter array p (|pos| <= 1)
inline void positionOf(const float* p, int s, float e, float* pos) {
    float b[3];
    dirOf(p[kVec + 2 * s + 0], p[kVec + 2 * s + 1], b);
    for (int k = 0; k < 3; ++k) pos[k] = e * b[k];
}

// Real SH, ACN / SN3D, no Condon-Shortley phase (AmbiX)
inline void shSN3D(int order, float az, float el, float* Y) {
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

class Engine {
public:
    Engine() { for (int i = 0; i < kNumParams; ++i) p[i] = def(i).def; fft.init(Splitter::N); }

    void setParam(int i, float v) { if (i >= 0 && i < kNumInParams) p[i] = v; }
    int latency() const { return split.latency(); }

    void prepare(double) {
        shSN3D(kMaxOrder, 0.f, 0.f, yFront);
        shSN3D(kMaxOrder, (float)M_PI / 6.f, 0.f, yL);
        shSN3D(kMaxOrder, -(float)M_PI / 6.f, 0.f, yR);
        split.prepare(&fft);
        split.setMode((int)std::lround(p[kLatMode]));
        for (auto& d : dly) d.assign(DB, 0.f);
        dpos = 0;
        for (int s = 0; s < NS; ++s) { lvl[s] = 0.f; for (int ch = 0; ch < kMaxCh; ++ch) gPrev[s][ch] = 0.f; }
        first = true;
    }

    void process(const float* const* in, int nIn, float** out, int nOut, int n) {
        int fin  = std::min(std::max((int)std::lround(p[kFormat]), 0), 2);
        int fout = std::min(std::max((int)std::lround(p[kOutFormat]), 0), 3);
        if (fin == 2 && nIn < 4) fin = 1;
        if (fout >= 2 && nOut < 4) fout = 1;
        const int order = std::min(std::max((int)std::lround(p[kOrder]), 1), kMaxOrder);
        auto chans = [&](int f, int lim) { return std::min(f == 3 ? NS : (f == 2 ? (order + 1) * (order + 1) : (f == 1 ? 2 : 1)), lim); };
        const int nChIn = chans(fin, nIn), nCh = chans(fout, nOut);
        const int fmt = fout;
        split.setBeta(p[kSeparation]);
        split.setMode((int)std::lround(p[kLatMode]));
        const int L = split.latency();

        // target gains per component and channel
        const float e = p[kExplode];
        for (int s = 0; s < NS; ++s) {
            float pos[3]; positionOf(p, s, e, pos);
            const float d = std::min(std::sqrt(pos[0] * pos[0] + pos[1] * pos[1] + pos[2] * pos[2]), 1.f);   // directivity
            const float az = std::atan2(pos[1], pos[0]);
            const float el = std::atan2(pos[2], std::sqrt(pos[0] * pos[0] + pos[1] * pos[1]));
            const float L = p[kLvl + s];
            for (int ch = 0; ch < kMaxCh; ++ch) gTgt[s][ch] = 0.f;
            if (fmt == 3) gTgt[s][s] = L;                   // direct out: component s on channel s
            else if (fmt == 0) gTgt[s][0] = L;
            else if (fmt == 1) {
                const float pan = d * (d > 1e-4f ? pos[1] / std::max(std::sqrt(pos[0] * pos[0] + pos[1] * pos[1] + pos[2] * pos[2]), 1e-6f) : 0.f);
                gTgt[s][0] = L * std::sqrt(1.f + pan);     // equal power, x sqrt2 to keep mono-sum level
                gTgt[s][1] = L * std::sqrt(1.f - pan);
            } else {
                float Y[kMaxCh];
                shSN3D(order, az, el, Y);
                for (int l = 0; l <= order; ++l) {
                    const float w = std::pow(d, (float)l);    // closer to the centre -> less directional
                    for (int m = -l; m <= l; ++m) gTgt[s][l * l + l + m] = L * Y[l * l + l + m] * w;
                }
            }
        }
        if (first) { for (int s = 0; s < NS; ++s) for (int ch = 0; ch < kMaxCh; ++ch) gPrev[s][ch] = gTgt[s][ch]; first = false; }

        const float img = fout == 3 ? 0.f : p[kImage], mv = 1.f - img;   // direct out: components only
        float st[NS], acc[NS] = {};
        for (int t = 0; t < n; ++t) {
            float mono;
            if (fin == 2)      mono = in[0][t];
            else if (fin == 1) mono = 0.5f * (in[0][t] + in[1][t]);
            else               mono = in[0][t];
            // delayed input (latency-aligned) for the Dry Image path
            float dIn[kMaxCh];
            for (int ch = 0; ch < nChIn; ++ch) { dly[ch][dpos] = in[ch][t]; dIn[ch] = dly[ch][(dpos - L) & (DB - 1)]; }
            split.process(mono, st);
            for (int s = 0; s < NS; ++s) acc[s] += st[s] * st[s];

            const float f = (float)(t + 1) / (float)n;
            for (int ch = 0; ch < nCh; ++ch) {
                const float delayed = img > 0.f ? convert(dIn, fin, fout, ch) : 0.f;
                float y = 0.f;
                for (int s = 0; s < NS; ++s) y += st[s] * (gPrev[s][ch] + f * (gTgt[s][ch] - gPrev[s][ch]));
                out[ch][t] = img * delayed + mv * y;
            }
            dpos = (dpos + 1) & (DB - 1);
        }
        for (int s = 0; s < NS; ++s) for (int ch = 0; ch < kMaxCh; ++ch) gPrev[s][ch] = gTgt[s][ch];
        for (int ch = nCh; ch < nOut; ++ch) std::fill(out[ch], out[ch] + n, 0.f);

        const float inv = n > 0 ? 1.f / n : 0.f;
        for (int s = 0; s < NS; ++s) lvl[s] = std::max(std::sqrt(acc[s] * inv), lvl[s] * 0.85f);
    }

    float streamLevel(int s) const { return lvl[s]; }

    // format conversion of the dry image (input format -> output format), channel ch of the output
    float convert(const float* x, int fin, int fout, int ch) const {
        if (fout == 3) return 0.f;                                                              // direct: no dry image
        if (fin == fout) return x[ch];
        if (fout == 0) return fin == 1 ? 0.5f * (x[0] + x[1]) : x[0];                          // -> mono
        if (fout == 1) {                                                                        // -> stereo
            if (fin == 0) return x[0];
            return 0.70710678f * (ch == 0 ? x[0] + x[1] : x[0] - x[1]);                        // W +- Y cardioids
        }
        if (fin == 0) return x[0] * yFront[ch];                                                 // -> ambi
        return x[0] * yL[ch] + x[1] * yR[ch];
    }
    const Splitter& splitter() const { return split; }

private:
    float p[kNumParams];
    FFT fft;
    Splitter split;
    std::vector<float> dly[kMaxCh];
    int dpos = 0;
    static constexpr int DB = 4096;   // dry-image delay buffer (>= max latency)
    float gPrev[NS][kMaxCh] = {}, gTgt[NS][kMaxCh] = {}, lvl[NS] = {};
    bool first = true;
    float yFront[kMaxCh] = {}, yL[kMaxCh] = {}, yR[kMaxCh] = {};
};

} // namespace ex
