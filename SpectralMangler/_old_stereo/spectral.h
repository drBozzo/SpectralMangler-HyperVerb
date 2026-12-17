#pragma once
#include <vector>
#include <complex>
#include <cstdint>
#include "params.h"

namespace sm {

using cfloat = std::complex<float>;

class FFT {
public:
    void init(int n);
    void forward(cfloat* x) const { run(x, false); }
    void inverse(cfloat* x) const { run(x, true); }   // non scalata
private:
    void run(cfloat* x, bool inv) const;
    int n = 0;
    std::vector<cfloat> tw;
    std::vector<int> rev;
};

class SpectralEngine {
public:
    static constexpr int kN = 2048;
    static constexpr int kHop = kN / 4;
    static constexpr int kBins = kN / 2 + 1;
    static constexpr int kMaxCh = 2;          // da alzare per l'ambisonico
    static constexpr int kLatency = kN - kHop;
    static constexpr int kHist = 128;         // frame di storia per Repeat
    static constexpr int kPixel = 8;          // bin per blocco del bitcrush in frequenza

    void prepare(double sampleRate);
    void setParams(const double* plain);
    void process(const float* const* in, float* const* out, int numCh, int numSamples);

private:
    struct Func { bool on = false; double w[2], d[2], h[2], f[2], lo, hi, x[2], s[2]; };
    struct Xf {    // Transform + feedback + blur
        bool eInv, eDice, eRecip, pRobot, pWhisper, pQuant, pFreeze, sTanh, sGamma, sQuant, blur;
        int win;
        double e[2], px[2], sh[2], p[2], s[2], fb[2], bl[2];
    };
    struct Chan {
        std::vector<float> in, out, acc, prevPh, fMag, fPh, fInc, mag, pz, bm, bp;
        std::vector<cfloat> X, src, hist, shv, fbY;
    };
    enum Sec { sE = 0, sPx, sSh, sP, sS, kSecs };

    void processFrame(int numCh);
    void updateDecisions();
    void spawn(int f);
    void redrawBin(int k);
    void transform(Chan& C, cfloat* X);
    void makeSynthWindow();
    bool active(int f, int k) const { return remain[f][k] > 0 || g[f][k] > 1e-5f; }
    bool sel(int s, int k, const double* r) const { return uSel[s][k] < lerpf(r[0], r[1], uAmt[k]); }
    static float lerpf(double a, double b, float t) { return float(a + (b - a) * t); }
    float rnd();
    int poisson(double lambda);

    double sr = 44100, hopSec = kHop / 44100.0, binHz = 44100.0 / kN;
    int rover = kLatency;
    uint32_t rng = 0x12345678u;
    FFT fft;
    std::vector<float> win, swin, expected;
    std::vector<cfloat> rot;
    float olaScale = 1.f;
    int curWin = -1;
    Func fn[kNumFuncs];
    Xf xf{};
    bool bypass = false;
    double mix = 1, gain = 1, mixS = 1, gainS = 1, driveT = 1, driveS = 1;

    // decisioni condivise tra i canali
    std::vector<int> remain[kNumFuncs];
    std::vector<float> g[kNumFuncs], coef[kNumFuncs], amt[kNumFuncs];
    std::vector<int> map;
    std::vector<uint8_t> capture, redraw, pzCap, shLoad, shAct;
    std::vector<int> rStart, rLen, shCnt, shLen;
    std::vector<float> rHead, rSpeed;
    int histPos = 0;
    double spread[2] = {1, 1}, cross[2] = {0, 0};
    std::vector<float> uS, uC, curS, curC;
    std::vector<float> uSel[kSecs], uAmt, modePick, diceG, gam, uF, uB;

    Chan ch[kMaxCh];
};

} // namespace sm
