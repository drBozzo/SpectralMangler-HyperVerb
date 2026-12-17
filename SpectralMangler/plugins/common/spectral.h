#pragma once
#include <vector>
#include <complex>
#include <cstdint>
#include <atomic>
#include <thread>
#include <mutex>
#include <condition_variable>
#include "params.h"

struct PFFFT_Setup;

namespace sm {

using cfloat = std::complex<float>;

// FFT reale (pffft, SIMD). Nessuna allocazione durante il calcolo.
class RealFFT {
public:
    RealFFT() = default;
    RealFFT(const RealFFT&) = delete;
    RealFFT& operator=(const RealFFT&) = delete;
    ~RealFFT();
    void init(int n);
    void forward(const float* x, cfloat* X);   // X[0..n/2]
    void inverse(const cfloat* X, float* x);   // non scalata: restituisce n * x
private:
    int n = 0;
    PFFFT_Setup* setup = nullptr;
    float *a = nullptr, *b = nullptr, *work = nullptr;
};

class SpectralEngine {
public:
    static constexpr int kN = 2048;            // finestra di analisi (risoluzione invariata)
    static constexpr int kBins = kN / 2 + 1;
    static constexpr int kMaxCh = 64;          // ordine 7
    static constexpr int kMaxOrder = 7;
    static constexpr int kRefHop = 512;        // hop di riferimento (tempi e "timbri" di HQ)
    static constexpr int kHist = 128;          // slot di storia di Repeat, a passo kRefHop
    static constexpr int kPixel = 8;
    static constexpr int kMaxThreads = 4;

    SpectralEngine() = default;
    ~SpectralEngine();
    void prepare(double sampleRate);
    void setParams(const double* plain);
    void process(const float* const* in, float* const* out, int numSamples);
    uint32_t latency() const { return (uint32_t)lat; }

private:
    struct Func { bool on = false; double w[2], d[2], h[2], f[2], lo, hi, x[2], s[2], az[2], el[2], sz[2], df[2]; };
    struct Xf {
        int eMode = -1, win = 0;
        bool pRobot, pWhisper, pQuant, pFreeze, sTanh, sGamma, sQuant, blur;
        double e[2], px[2], sh[2], p[2], s[2], fb[2], bl[2], az[2], el[2], sz[2], df[2], hold[2];
    };
    struct InCh {
        std::vector<float> in, dl, fMag, mag, bm;      // dl: ritardo del segnale originale
        std::vector<cfloat> X, Xprev, src, hist, shv, fbY;
        std::vector<cfloat> fU, fR, pzU, wU, bU;        // fasori unitari: freeze, fase congelata, whisper, blur
        uint32_t rng = 1;
    };
    struct OutCh {
        std::vector<cfloat> Y;
        std::vector<float> acc, out;
    };
    struct Slot {                              // scratch per thread
        RealFFT fft;
        std::vector<float> frame;
    };
    enum Sec { sE = 0, sPx, sSh, sP, sS, kSecs };

    // configurazione STFT (dipende dalla modalita' Latency)
    void reconfigure(int mode);
    void makeWindows();
    int latMode = -1, hop = 512, R = 1, lat = 1536, outStart = 0, synStart = 0;
    bool asym = false;
    uint64_t frameNo = 0;
    int curSub = 0;

    void processFrame();
    void updateDecisions();
    void spawn(int f);
    void redrawEvent(int k);
    void redrawTrans(int k);
    void inputTask(int c, Slot& S);
    void outputTask(int o, Slot& S);
    void transform(InCh& C, cfloat* X);
    void updateBase();
    void project(float az, float el, float size, float df, const float* ph, cfloat* P) const;
    bool active(int f, int k) const { return remain[f][k] > 0 || g[f][k] > 1e-5f; }
    bool sel(int s, int k, const double* r) const { return uSel[s][k] < lerpf(r[0], r[1], uAmt[k]); }
    static float lerpf(double a, double b, float t) { return float(a + (b - a) * t); }
    float rnd();
    static float rndc(uint32_t& s);
    int poisson(double lambda);

    // ---- pool di thread (decisioni condivise, poi canali in parallelo) ----
    void runPhase(int phase, int total);
    void runTask(int phase, int idx, Slot& S) { if (phase == 0) inputTask(idx, S); else outputTask(idx, S); }
    void workerLoop(int w);
    std::thread workers[kMaxThreads - 1];
    std::mutex wm[kMaxThreads - 1];
    std::condition_variable wcv[kMaxThreads - 1];
    std::atomic<int> wpend[kMaxThreads - 1] {};
    std::atomic<uint64_t> jobState {0};        // [seq:28][phase:4][total:16][next:16]
    std::atomic<int> jobDone {0};
    std::atomic<bool> quit {false};
    bool poolStarted = false;
    int nActive = 0, hwThreads = 1, threadMode = 0;
    double rtPeriod = 0.005;

    double sr = 44100, hopSec = 512 / 44100.0, refHopSec = 512 / 44100.0, binHz = 44100.0 / kN;
    int rover = 0;
    static constexpr int kDl = 4096;           // linea di ritardo del dry (>= latenza massima)
    int dlPos = 0;
    uint64_t jobSeq = 0;
    uint32_t rng = 0x12345678u;
    Slot slots[kMaxThreads];
    std::vector<float> win, swin, expected, hannK;
    std::vector<cfloat> phTab;                 // 1024 fasori unitari casuali (niente sin/cos per bin)
    std::vector<cfloat> rot, rotJ;             // rotJ: R x kBins, e^{i*expected*j}
    float olaScale = 1.f;
    int curWin = -1;
    Func fn[kNumFuncs];
    Xf xf{};
    bool bypass = false, blurWas = false, blurOnF = false, blurStartF = false, fbOnF = false, glitchAnyF = false;
    double mix = 1, gain = 1, mixS = 1, gainS = 1, driveT = 1, driveS = 1;

    // formati e codifica di base
    int inFmt = 1, outFmt = 8, cin = 2, cout = 64;
    double baseAz = 0, baseEl = 0, baseW = 60;
    std::vector<float> B;
    int nId = 0;

    // decisioni condivise
    std::vector<int> remain[kNumFuncs];
    std::vector<float> g[kNumFuncs], coef[kNumFuncs], amt[kNumFuncs];
    std::vector<int> map;
    std::vector<uint8_t> capture, redraw, redrawF, redrawT, pzCap, shLoad, shAct, eF, pcSet;
    std::vector<int> rStart, rLen, rSub, shCnt, shLen, tLife, hFresh, pcVer;
    std::vector<float> rHead, rSpeed, fbEff, blA, wK;
    std::vector<cfloat> sK, Pc;                // sorgente per bin, proiezione in cache (kBins x kMaxCh)
    int histPos = 0, spatVer = 0;
    std::vector<float> uSel[kSecs], uAmt, modePick, diceG, gam, uF, uB;
    std::vector<float> uAzE, uElE, uSzE, uDfE, uAzT, uElT, uSzT, uDfT, phE, phT, wTs, wTt;
    double spatSig[8 * (kNumFuncs + 1) + 1] = {};

    InCh ch[kMaxCh];
    OutCh oc[kMaxCh];
};

} // namespace sm
