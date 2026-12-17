#include "spectral.h"
#include "pffft/pffft.h"
#include <cmath>
#include <cstring>
#include <algorithm>
#include <numeric>
#include <chrono>

#if defined(__APPLE__)
#include <pthread.h>
#include <mach/mach.h>
#include <mach/thread_policy.h>
#include <mach/mach_time.h>
#elif !defined(_WIN32)
#include <pthread.h>
#include <sched.h>
#endif

namespace sm {

static constexpr float kTwoPi = 6.283185307179586f;
static constexpr float kHalfPi = 1.5707963267948966f;
static constexpr float kDeg = 0.017453292519943295f;
static constexpr float kMagCap = SpectralEngine::kN * 0.25f;   // tetto soft del feedback
static inline float princarg(float x) { return x - kTwoPi * std::round(x / kTwoPi); }
static inline float lerp(double a, double b, float t) { return float(a + (b - a) * t); }
static inline float fract(float x) { return x - std::floor(x); }
static inline float cabs(const std::complex<float>& z) { return std::sqrt(z.real() * z.real() + z.imag() * z.imag()); }
static inline float ftanh(float x) {            // Pade' [3/2], errore < 0.3% fino a |x| = 3
    if (x > 3.f) return 1.f;
    if (x < -3.f) return -1.f;
    const float x2 = x * x;
    return x * (27.f + x2) / (27.f + 9.f * x2);
}

static int pickMode(float u, const bool* on, int n) {
    int cnt = 0;
    for (int i = 0; i < n; ++i) cnt += on[i];
    if (cnt == 0) return -1;
    int p = std::min((int)(u * cnt), cnt - 1);
    for (int i = 0; i < n; ++i)
        if (on[i] && p-- == 0) return i;
    return -1;
}

// ---------------- priorita' tempo reale dei thread di lavoro ----------------
static void setRealtime(double periodSec) {
#if defined(__APPLE__)
    mach_timebase_info_data_t tb;
    mach_timebase_info(&tb);
    const double nsToAbs = double(tb.denom) / double(tb.numer);
    thread_time_constraint_policy_data_t p;
    p.period = (uint32_t)(periodSec * 1e9 * nsToAbs);
    p.computation = (uint32_t)(periodSec * 0.5e9 * nsToAbs);
    p.constraint = (uint32_t)(periodSec * 1e9 * nsToAbs);
    p.preemptible = 1;
    thread_policy_set(pthread_mach_thread_np(pthread_self()), THREAD_TIME_CONSTRAINT_POLICY,
                      (thread_policy_t)&p, THREAD_TIME_CONSTRAINT_POLICY_COUNT);
#elif !defined(_WIN32)
    (void)periodSec;
    sched_param sp{};
    sp.sched_priority = sched_get_priority_min(SCHED_FIFO) + 10;
    pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp);   // ignorato se non permesso
#else
    (void)periodSec;
#endif
}

// ---------------- armoniche sferiche reali, SN3D, ACN (AmbiX) ----------------
static double gNorm[8][8];
static bool gNormInit = false;
static void initNorm() {
    if (gNormInit) return;
    double fact[16];
    fact[0] = 1;
    for (int i = 1; i < 16; ++i) fact[i] = fact[i - 1] * i;
    for (int l = 0; l < 8; ++l)
        for (int m = 0; m <= l; ++m)
            gNorm[l][m] = std::sqrt((m == 0 ? 1.0 : 2.0) * fact[l - m] / fact[l + m]);
    gNormInit = true;
}

static void shEval(float azDeg, float elDeg, int N, float* y) {
    const double az = azDeg * kDeg, el = elDeg * kDeg;
    const double x = std::sin(el), s = std::cos(el);
    double P[8][8];
    P[0][0] = 1.0;
    for (int m = 1; m <= N; ++m) P[m][m] = P[m - 1][m - 1] * (2 * m - 1) * s;
    for (int m = 0; m < N; ++m) P[m + 1][m] = x * (2 * m + 1) * P[m][m];
    for (int m = 0; m <= N; ++m)
        for (int l = m + 2; l <= N; ++l)
            P[l][m] = ((2 * l - 1) * x * P[l - 1][m] - (l + m - 1) * P[l - 2][m]) / (l - m);
    for (int l = 0; l <= N; ++l)
        for (int m = -l; m <= l; ++m) {
            const int am = std::abs(m);
            const double t = m > 0 ? std::cos(m * az) : m < 0 ? std::sin(am * az) : 1.0;
            y[l * l + l + m] = float(gNorm[l][am] * P[l][am] * t);
        }
}

static void capWeights(float sizeDeg, int N, float* gl) {
    const double a = sizeDeg * kDeg;
    gl[0] = 1.f;
    if (a < 1e-3) { for (int l = 1; l <= N; ++l) gl[l] = 1.f; return; }
    const double c = std::cos(a);
    double Pl[10];
    Pl[0] = 1; Pl[1] = c;
    for (int l = 2; l <= N + 1; ++l) Pl[l] = ((2 * l - 1) * c * Pl[l - 1] - (l - 1) * Pl[l - 2]) / l;
    for (int l = 1; l <= N; ++l) gl[l] = float((Pl[l - 1] - Pl[l + 1]) / ((2 * l + 1) * (1 - c)));
}

// ---------------- FFT reale (pffft) ----------------
RealFFT::~RealFFT() {
    if (setup) pffft_destroy_setup(setup);
    if (a) pffft_aligned_free(a);
    if (b) pffft_aligned_free(b);
    if (work) pffft_aligned_free(work);
}

void RealFFT::init(int N) {
    if (setup && n == N) return;
    this->~RealFFT();
    n = N;
    setup = pffft_new_setup(n, PFFFT_REAL);
    a = (float*)pffft_aligned_malloc(sizeof(float) * n);
    b = (float*)pffft_aligned_malloc(sizeof(float) * n);
    work = (float*)pffft_aligned_malloc(sizeof(float) * n);
}

void RealFFT::forward(const float* x, cfloat* X) {
    std::memcpy(a, x, sizeof(float) * n);
    pffft_transform_ordered(setup, a, b, work, PFFFT_FORWARD);
    const int h = n / 2;
    X[0] = cfloat(b[0], 0.f);
    X[h] = cfloat(b[1], 0.f);
    for (int k = 1; k < h; ++k) X[k] = cfloat(b[2 * k], b[2 * k + 1]);
}

void RealFFT::inverse(const cfloat* X, float* x) {
    const int h = n / 2;
    b[0] = X[0].real();
    b[1] = X[h].real();
    for (int k = 1; k < h; ++k) { b[2 * k] = X[k].real(); b[2 * k + 1] = X[k].imag(); }
    pffft_transform_ordered(setup, b, a, work, PFFFT_BACKWARD);
    std::memcpy(x, a, sizeof(float) * n);
}

// ---------------- configurazione STFT ----------------
// HQ: Hann simmetrica K, hop 512 (STFT originale).
// Asimmetrica (Mauler & Martin 2010): analisi lunga K, prodotto analisi*sintesi = finestra 2M alla fine del frame.
static float shapeWin(int type, float x) {    // x in [0,1)
    switch (type) {
        case 0:  return 0.5f - 0.5f * std::cos(kTwoPi * x);
        case 1:  return 0.54f - 0.46f * std::cos(kTwoPi * x);
        case 2:  return 0.42f - 0.5f * std::cos(kTwoPi * x) + 0.08f * std::cos(2 * kTwoPi * x);
        case 3:  return 1.f - std::fabs(2.f * x - 1.f);
        default: return 1.f;
    }
}

void SpectralEngine::makeWindows() {
    const int t = std::clamp(xf.win, 0, kNumWindows - 1);
    if (!asym) {
        for (int i = 0; i < kN; ++i) { win[i] = hannK[i]; swin[i] = shapeWin(t, (float)i / kN); }
    } else {
        const int M = hop, Ka = kN - M;
        for (int i = 0; i < kN; ++i) {
            float wa;
            if (i < Ka) wa = std::sqrt(0.5f - 0.5f * std::cos(kTwoPi * i / (2.f * Ka)));
            else        wa = std::sqrt(0.5f - 0.5f * std::cos(kTwoPi * (i - (kN - 2 * M)) / (2.f * M)));
            win[i] = wa;
        }
        // stesso guadagno della Hann K: moduli dei bin sulla stessa scala di HQ
        double sa = 0, sh = 0;
        for (int i = 0; i < kN; ++i) { sa += win[i]; sh += hannK[i]; }
        const float gnorm = float(sh / sa);
        for (int i = 0; i < kN; ++i) win[i] *= gnorm;
        for (int i = 0; i < kN; ++i) {
            if (i < kN - 2 * M) { swin[i] = 0.f; continue; }
            const float T = shapeWin(t, (float)(i - (kN - 2 * M)) / (2.f * M));
            swin[i] = T / win[i];
        }
    }
    double s = 0;
    for (int i = synStart; i < kN; ++i) s += double(win[i]) * swin[i];
    olaScale = float(double(hop) / (double(kN) * s));   // somma OLA media = sum(wa*ws)/hop; inversa = K*x
    curWin = t;
}

void SpectralEngine::reconfigure(int mode) {
    latMode = std::clamp(mode, 0, kNumLatModes - 1);
    asym = latMode < 3;
    hop = latHop(latMode);
    R = kRefHop / hop;
    lat = latSamples(latMode);   // = kN - outStart
    outStart = asym ? kN - 2 * hop : 0;
    synStart = asym ? kN - 2 * hop : 0;
    hopSec = hop / sr;
    rtPeriod = hopSec;

    for (int k = 0; k < kBins; ++k) {
        expected[k] = kTwoPi * k * hop / kN;
        rot[k] = std::polar(1.f, expected[k]);
    }
    for (int j = 0; j < 4; ++j)
        for (int k = 0; k < kBins; ++k)
            rotJ[(size_t)j * kBins + k] = std::polar(1.f, expected[k] * (float)j);
    makeWindows();

    for (auto& C : ch) {
        std::fill(C.in.begin(), C.in.end(), 0.f);
        std::fill(C.dl.begin(), C.dl.end(), 0.f);
        std::fill(C.Xprev.begin(), C.Xprev.end(), cfloat());
    }
    for (auto& O : oc) {
        std::fill(O.acc.begin(), O.acc.end(), 0.f);
        std::fill(O.out.begin(), O.out.end(), 0.f);
    }
    rover = kN - hop;
    frameNo = 0;
}

// ---------------- proiezione e base ----------------
void SpectralEngine::project(float az, float el, float size, float df, const float* ph, cfloat* P) const {
    const int No = fmtOrder(outFmt);
    if (No >= 1) {
        float y[64], gl[8];
        shEval(az, el, No, y);
        capWeights(size, No, gl);
        double ep = 0, e = 0;
        for (int l = 0; l <= No; ++l) { ep += 2 * l + 1; e += (2 * l + 1) * double(gl[l]) * gl[l]; }
        const float nrm = float(std::sqrt(ep / std::max(e, 1e-9)));
        for (int l = 0; l <= No; ++l) {
            const cfloat rotl = l == 0 ? cfloat(1.f, 0.f) : std::polar(1.f, ph[l] * df);
            const float gg = gl[l] * nrm;
            for (int m = -l; m <= l; ++m) P[l * l + l + m] = rotl * (y[l * l + l + m] * gg);
        }
    } else if (outFmt == 1) {
        const float p = std::clamp(std::sin(az * kDeg) * std::cos(el * kDeg) * (1.f - size / 180.f), -1.f, 1.f);
        P[0] = cfloat(std::sqrt(0.5f * (1.f + p)), 0.f);
        P[1] = std::polar(std::sqrt(0.5f * (1.f - p)), ph[1] * df);
    } else {
        P[0] = cfloat(1.f, 0.f);
    }
}

void SpectralEngine::updateBase() {
    std::fill(B.begin(), B.end(), 0.f);
    nId = 0;
    const bool ia = inFmt >= 2, oa = outFmt >= 2;
    auto setB = [&](int o, int c, float v) { B[(size_t)o * kMaxCh + c] = v; };
    if (ia && oa) { nId = std::min(cin, cout); return; }
    if (inFmt == outFmt && !ia) { nId = cin; return; }
    if (ia) {
        if (outFmt == 0) setB(0, 0, 1.f);
        else { setB(0, 0, 0.5f); setB(0, 1, 0.5f); setB(1, 0, 0.5f); setB(1, 1, -0.5f); }
        return;
    }
    const float dirs[2] = {float(baseAz + (cin == 2 ? baseW * 0.5 : 0.0)), float(baseAz - baseW * 0.5)};
    if (oa) {
        float y[64];
        for (int c = 0; c < cin; ++c) {
            shEval(dirs[c], (float)baseEl, fmtOrder(outFmt), y);
            for (int o = 0; o < cout; ++o) setB(o, c, y[o]);
        }
    } else if (outFmt == 1) {
        const float p = std::clamp(std::sin(float(baseAz) * kDeg), -1.f, 1.f);
        setB(0, 0, std::sqrt(0.5f * (1.f + p)));
        setB(1, 0, std::sqrt(0.5f * (1.f - p)));
    } else {
        setB(0, 0, 0.5f); setB(0, 1, 0.5f);
    }
}

// ---------------- estrazioni casuali per bin ----------------
void SpectralEngine::redrawTrans(int k) {
    for (int s = 0; s < kSecs; ++s) uSel[s][k] = rnd();
    uAmt[k] = rnd();
    modePick[k] = rnd();
    diceG[k] = std::pow(10.f, (rnd() * 48.f - 24.f) / 20.f);
    gam[k] = 0.3f * std::pow(10.f, rnd());
    shLen[k] = 2 + (int)(rnd() * 15.f);                 // in slot da kRefHop
    uF[k] = rnd(); uB[k] = rnd();
    pzCap[k] = 1;
    uAzT[k] = rnd(); uElT[k] = rnd(); uSzT[k] = rnd(); uDfT[k] = rnd();
    for (int l = 0; l < 8; ++l) phT[(size_t)k * 8 + l] = (rnd() * 2.f - 1.f) * 3.14159265f;
    tLife[k] = std::max(1, (int)std::lround(lerp(xf.hold[0], xf.hold[1], rnd()) * 0.001 / hopSec));
    pcVer[k] = -1;
}

void SpectralEngine::redrawEvent(int k) {
    eF[k] = redrawF[k];
    uAzE[k] = rnd(); uElE[k] = rnd(); uSzE[k] = rnd(); uDfE[k] = rnd();
    for (int l = 0; l < 8; ++l) phE[(size_t)k * 8 + l] = (rnd() * 2.f - 1.f) * 3.14159265f;
    redrawTrans(k);
}

// ---------------- preparazione ----------------
SpectralEngine::~SpectralEngine() {
    quit.store(true);
    for (int w = 0; w < kMaxThreads - 1; ++w) {
        if (!workers[w].joinable()) continue;
        { std::lock_guard<std::mutex> lk(wm[w]); wpend[w].fetch_add(1); }
        wcv[w].notify_one();
        workers[w].join();
    }
}

void SpectralEngine::prepare(double sampleRate) {
    initNorm();
    sr = sampleRate;
    refHopSec = kRefHop / sr;
    binHz = sr / kN;
    for (auto& S : slots) { S.fft.init(kN); S.frame.assign(kN, 0.f); }
    win.assign(kN, 0.f); swin.assign(kN, 0.f); hannK.resize(kN);
    for (int i = 0; i < kN; ++i) hannK[i] = 0.5f - 0.5f * std::cos(kTwoPi * i / kN);
    phTab.resize(1024);
    for (int i = 0; i < 1024; ++i) phTab[i] = std::polar(1.f, kTwoPi * (rnd()));
    expected.assign(kBins, 0.f);
    rot.assign(kBins, cfloat());
    rotJ.assign((size_t)4 * kBins, cfloat());
    B.assign((size_t)kMaxCh * kMaxCh, 0.f);

    for (int f = 0; f < kNumFuncs; ++f) {
        remain[f].assign(kBins, 0);
        g[f].assign(kBins, 0.f);
        coef[f].assign(kBins, 0.f);
        amt[f].assign(kBins, 0.f);
    }
    map.resize(kBins);
    std::iota(map.begin(), map.end(), 0);
    for (auto* v : {&capture, &redraw, &redrawF, &redrawT, &pzCap, &shLoad, &shAct, &eF, &pcSet}) v->assign(kBins, 0);
    for (auto* v : {&rStart, &rLen, &rSub, &shCnt, &tLife, &hFresh}) v->assign(kBins, 0);
    pcVer.assign(kBins, -1);
    shLen.assign(kBins, 4);
    rHead.assign(kBins, 0.f);
    rSpeed.assign(kBins, 1.f);
    histPos = 0;
    for (int s = 0; s < kSecs; ++s) uSel[s].resize(kBins);
    for (auto* v : {&uAmt, &modePick, &diceG, &gam, &uF, &uB, &uAzE, &uElE, &uSzE, &uDfE,
                    &uAzT, &uElT, &uSzT, &uDfT, &wTs, &wTt, &fbEff, &blA, &wK}) v->assign(kBins, 0.f);
    sK.assign(kBins, cfloat());
    Pc.assign((size_t)kBins * kMaxCh, cfloat());
    phE.assign((size_t)kBins * 8, 0.f);
    phT.assign((size_t)kBins * 8, 0.f);

    int ci = 0;
    for (auto& C : ch) {
        C.in.assign(kN, 0.f);
        C.dl.assign(kDl, 0.f);
        for (auto* v : {&C.fMag, &C.mag, &C.bm}) v->assign(kBins, 0.f);
        for (auto* v : {&C.X, &C.Xprev, &C.src, &C.shv, &C.fbY}) v->assign(kBins, cfloat());
        for (auto* v : {&C.fU, &C.fR, &C.pzU, &C.wU, &C.bU}) v->assign(kBins, cfloat(1.f, 0.f));
        C.hist.assign((size_t)kHist * kBins, cfloat());
        C.rng = 0x9E3779B9u * (uint32_t)(++ci);
    }
    for (auto& O : oc) {
        O.Y.assign(kBins, cfloat());
        O.acc.assign(kN, 0.f);
        O.out.assign(kN, 0.f);
    }

    const int mode = latMode < 0 ? 1 : latMode;
    latMode = -1;
    reconfigure(mode);
    updateBase();
    for (int k = 0; k < kBins; ++k) redrawEvent(k);
    mixS = bypass ? 0 : mix;
    gainS = bypass ? 1 : gain;
    driveT = driveS = 1.0;

    hwThreads = std::max(1u, std::thread::hardware_concurrency());
    if (!poolStarted) {
        for (int w = 0; w < kMaxThreads - 1; ++w) workers[w] = std::thread([this, w] { workerLoop(w); });
        poolStarted = true;
    }
}

void SpectralEngine::setParams(const double* p) {
    bypass = p[kBypass] > 0.5;
    mix = p[kMix] / 100.0;
    gain = std::pow(10.0, p[kOut] / 20.0);

    const int lm = std::clamp((int)std::lround(p[kLatMode]), 0, kNumLatModes - 1);
    if (lm != latMode && !win.empty()) reconfigure(lm);
    else if (win.empty()) latMode = lm;
    threadMode = std::clamp((int)std::lround(p[kThreads]), 0, kNumThreadModes - 1);

    const int fi = std::clamp((int)std::lround(p[kInFmt]), 0, kNumFormats - 1);
    const int fo = std::clamp((int)std::lround(p[kOutFmt]), 0, kNumFormats - 1);
    const bool changed = fi != inFmt || fo != outFmt || p[kBaseAz] != baseAz || p[kBaseEl] != baseEl || p[kBaseWidth] != baseW;
    inFmt = fi; outFmt = fo;
    cin = fmtChannels(inFmt); cout = fmtChannels(outFmt);
    baseAz = p[kBaseAz]; baseEl = p[kBaseEl]; baseW = p[kBaseWidth];
    if (changed && !B.empty()) updateBase();

    // firma dei parametri spaziali: se cambia, la cache delle proiezioni va rifatta
    {
        bool ch2 = spatSig[0] != outFmt;
        spatSig[0] = outFmt;
        for (int f = 0; f <= kNumFuncs; ++f)
            for (int i = 0; i < 8; ++i) {
                const double v = p[spatStart(f) + i];
                double& sgn = spatSig[1 + f * 8 + i];
                if (sgn != v) { sgn = v; ch2 = true; }
            }
        if (ch2) ++spatVer;
    }

    for (int f = 0; f < kNumFuncs; ++f) {
        const double* q = p + kFuncStart[f];
        Func& F = fn[f];
        F.on = q[oOn] > 0.5 && funcEnabled(f);
        F.w[0] = q[oWMin]; F.w[1] = q[oWMax];
        F.d[0] = q[oDMin]; F.d[1] = q[oDMax];
        F.h[0] = q[oHMin]; F.h[1] = q[oHMax];
        F.f[0] = q[oFMin]; F.f[1] = q[oFMax];
        F.lo = q[oFLo];    F.hi = q[oFHi];
        F.x[0] = q[oXMin]; F.x[1] = q[oXMax];
        if (kFuncSize[f] > oSMax) { F.s[0] = q[oSMin]; F.s[1] = q[oSMax]; }
        else { F.s[0] = F.s[1] = 1.0; }
        const double* sp = q + oSpat;
        F.az[0] = sp[pAzMin]; F.az[1] = sp[pAzMax];
        F.el[0] = sp[pElMin]; F.el[1] = sp[pElMax];
        F.sz[0] = sp[pSzMin]; F.sz[1] = sp[pSzMax];
        F.df[0] = sp[pDfMin] / 100.0; F.df[1] = sp[pDfMax] / 100.0;
    }

    const bool T = funcEnabled(4) && p[kTOn] > 0.5;
    auto pc = [&](int id) { return p[id] / 100.0; };
    xf.eMode = !T ? -1 : p[kEInv] > 0.5 ? 0 : p[kEDice] > 0.5 ? 1 : p[kERecip] > 0.5 ? 2 : -1;
    xf.e[0] = pc(kEMin); xf.e[1] = pc(kEMax);
    xf.win = T ? (int)std::lround(p[kWindow]) : 0;
    xf.px[0] = T ? pc(kPxMin) : 0; xf.px[1] = T ? pc(kPxMax) : 0;
    xf.sh[0] = T ? pc(kShMin) : 0; xf.sh[1] = T ? pc(kShMax) : 0;
    xf.pRobot = T && p[kPRobot] > 0.5; xf.pWhisper = T && p[kPWhisper] > 0.5;
    xf.pQuant = T && p[kPQuant] > 0.5; xf.pFreeze = T && p[kPFreeze] > 0.5;
    xf.p[0] = pc(kPMin); xf.p[1] = pc(kPMax);
    xf.sTanh = T && p[kSTanh] > 0.5; xf.sGamma = T && p[kSGamma] > 0.5; xf.sQuant = T && p[kSQuant] > 0.5;
    xf.s[0] = pc(kSMin); xf.s[1] = pc(kSMax);
    const double* ts = p + kTSpat;
    xf.az[0] = ts[pAzMin]; xf.az[1] = ts[pAzMax];
    xf.el[0] = ts[pElMin]; xf.el[1] = ts[pElMax];
    xf.sz[0] = ts[pSzMin]; xf.sz[1] = ts[pSzMax];
    xf.df[0] = ts[pDfMin] / 100.0; xf.df[1] = ts[pDfMax] / 100.0;
    xf.hold[0] = p[kTHoldMin]; xf.hold[1] = p[kTHoldMax];
    xf.fb[0] = pc(kFbMin); xf.fb[1] = pc(kFbMax);
    xf.blur = p[kBlurOn] > 0.5;
    xf.bl[0] = pc(kBlurMin); xf.bl[1] = pc(kBlurMax);
}

float SpectralEngine::rnd() {
    rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
    return (rng >> 8) * (1.0f / 16777216.0f);
}
float SpectralEngine::rndc(uint32_t& s) {
    s ^= s << 13; s ^= s >> 17; s ^= s << 5;
    return (s >> 8) * (1.0f / 16777216.0f);
}

int SpectralEngine::poisson(double lambda) {
    if (lambda <= 0) return 0;
    const double L = std::exp(-lambda);
    double p = 1.0;
    int k = 0;
    do { ++k; p *= rnd(); } while (p > L && k < 64);
    return k - 1;
}

// ---------------- eventi ----------------
void SpectralEngine::spawn(int f) {
    const Func& F = fn[f];
    const int n = poisson(lerp(F.d[0], F.d[1], rnd()) * hopSec);
    double lo = std::max(std::min(F.lo, F.hi), binHz);
    double hi = std::min(std::max(F.lo, F.hi), sr * 0.5);
    if (hi < lo) hi = lo;

    for (int e = 0; e < n; ++e) {
        const int w = std::clamp((int)std::lround(lerp(F.w[0], F.w[1], rnd())), 1, kBins);
        const double fc = lo * std::pow(hi / lo, (double)rnd());
        const int start = std::clamp((int)std::lround(fc / binHz) - w / 2, 0, kBins - w);
        const int dur = std::max(1, (int)std::lround(lerp(F.h[0], F.h[1], rnd()) * 0.001 / hopSec));
        const double fade = lerp(F.f[0], F.f[1], rnd()) * 0.001;
        const float c = fade <= 0 ? 0.f : (float)std::exp(-hopSec / fade);
        const float x = lerp(F.x[0], F.x[1], rnd());
        const int L = std::clamp((int)std::lround(x * 0.001 / refHopSec), 1, kHist - 1);   // in slot
        const float spd = lerp(F.s[0], F.s[1], rnd());

        for (int k = start; k < start + w; ++k) {
            const bool idle = remain[f][k] == 0 && g[f][k] < 1e-3f;
            if ((f == 0 || f == 3) && !idle) continue;
            if (f == 3 && hFresh[k] < 1) continue;
            if (f == 0) capture[k] = 1;
            if (idle || f == 1 || f == 2) { redraw[k] = 1; redrawF[k] = (uint8_t)f; }
            remain[f][k] = std::max(remain[f][k], dur);
            coef[f][k] = c;
            if (f == 1) {
                const int s = (int)std::lround(x * (rnd() * 2.f - 1.f));
                map[k] = std::clamp(k + s, 0, kBins - 1);
                amt[f][k] = 1.f;
            } else if (f == 3) {
                const int Lf = std::min(L, hFresh[k]);
                rLen[k] = Lf;
                rStart[k] = (histPos - Lf + kHist) % kHist;
                rHead[k] = 0.f;
                rSub[k] = 0;
                rSpeed[k] = spd;
                amt[f][k] = 1.f;
            } else {
                amt[f][k] = x * 0.01f;
            }
        }
    }
}

void SpectralEngine::updateDecisions() {
    for (int f = 0; f < kNumFuncs; ++f) {
        if (fn[f].on) spawn(f);
        for (int k = 0; k < kBins; ++k) {
            int& Rm = remain[f][k];
            float t = 0.f;
            if (fn[f].on && Rm > 0) { --Rm; t = amt[f][k]; } else Rm = 0;
            g[f][k] += (t - g[f][k]) * (1.f - coef[f][k]);
        }
    }
}

static inline void setMag(cfloat& x, float m, float nm, const cfloat& u) {
    if (m > 1e-12f) x *= nm / m;
    else x = u * nm;
}

// ---------------- Transform (per canale) ----------------
void SpectralEngine::transform(InCh& C, cfloat* X) {
    float* M = C.mag.data();
    const cfloat* rs = &rotJ[(size_t)curSub * kBins];   // emulazione hop 512 per i frame ripetuti
    for (int k = 0; k < kBins; ++k)
        if (pzCap[k]) { const float m = cabs(X[k]); C.pzU[k] = m > 1e-12f ? X[k] / m : cfloat(1.f, 0.f); }

    if (xf.eMode >= 0) {
        for (int k = 0; k < kBins; ++k) M[k] = cabs(X[k]);
        for (int k = 0; k < kBins; ++k) {
            if (!sel(sE, k, xf.e)) continue;
            const float m = M[k];
            float nm;
            if (xf.eMode == 1) {
                nm = m * diceG[k];
            } else {
                const int lo = std::max(0, k - 6), hi = std::min(kBins - 1, k + 6);
                float mn = 1e30f, mx = 0.f, sum = 0.f;
                for (int j = lo; j <= hi; ++j) { mn = std::min(mn, M[j]); mx = std::max(mx, M[j]); sum += M[j]; }
                if (xf.eMode == 0) nm = mx + mn - m;
                else {
                    const float lm = sum / float(hi - lo + 1);
                    nm = std::min(lm * lm / std::max(m, 1e-9f), 4.f * lm);
                }
            }
            setMag(X[k], m, nm, phTab[(C.rng = C.rng * 1664525u + 1013904223u) >> 22]);
        }
    }

    if (xf.px[0] > 0 || xf.px[1] > 0) {
        for (int b = 0; b < kBins; b += kPixel) {
            if (!sel(sPx, b, xf.px)) continue;
            const int e = std::min(b + kPixel, kBins);
            float mean = 0.f;
            for (int k = b; k < e; ++k) { M[k] = cabs(X[k]); mean += M[k]; }
            mean /= float(e - b);
            for (int k = b; k < e; ++k) setMag(X[k], M[k], mean, phTab[(C.rng = C.rng * 1664525u + 1013904223u) >> 22]);
        }
    }

    for (int k = 0; k < kBins; ++k) {
        if (!shAct[k]) continue;
        if (shLoad[k]) C.shv[k] = X[k];
        X[k] = C.shv[k] * rs[k];
    }

    const bool pOn[4] = {xf.pRobot, xf.pWhisper, xf.pQuant, xf.pFreeze};
    if (pOn[0] || pOn[1] || pOn[2] || pOn[3]) {
        for (int k = 0; k < kBins; ++k) {
            if (curSub == 0) C.wU[k] = phTab[(C.rng = C.rng * 1664525u + 1013904223u) >> 22];
            if (!sel(sP, k, xf.p)) continue;
            const int mode = pickMode(fract(modePick[k] * 3.71f), pOn, 4);
            const float m = cabs(X[k]);
            switch (mode) {
                case 0:  X[k] = rs[k] * m; break;                                       // robot
                case 1:  X[k] = C.wU[k] * rs[k] * m; break;                             // whisper
                case 2: {                                                               // fase quantizzata a 90 gradi
                    const float re = X[k].real(), im = X[k].imag();
                    X[k] = std::fabs(re) >= std::fabs(im) ? cfloat(re >= 0.f ? m : -m, 0.f) : cfloat(0.f, im >= 0.f ? m : -m);
                    break;
                }
                default: X[k] = C.pzU[k] * rs[k] * m; break;                            // fase congelata
            }
        }
    }

    const bool sOn[2] = {xf.sGamma, xf.sQuant};
    if (sOn[0] || sOn[1]) {
        float mean = 0.f, peak = 0.f;
        for (int k = 0; k < kBins; ++k) { M[k] = cabs(X[k]); mean += M[k]; peak = std::max(peak, M[k]); }
        mean = std::max(mean / kBins, 1e-9f);
        for (int k = 0; k < kBins; ++k) {
            if (!sel(sS, k, xf.s)) continue;
            const int mode = pickMode(fract(modePick[k] * 7.13f), sOn, 2);
            const float m = M[k];
            float nm;
            if (mode == 0) nm = std::min(mean * std::pow(m / mean, gam[k]), peak);
            else nm = m > 1e-9f ? std::pow(10.f, std::round(20.f * std::log10(m) / 6.f) * 6.f / 20.f) : 0.f;
            setMag(X[k], m, nm, phTab[(C.rng = C.rng * 1664525u + 1013904223u) >> 22]);
        }
    }
}

// ---------------- compiti per canale ----------------
void SpectralEngine::inputTask(int c, Slot& S) {
    InCh& C = ch[c];
    cfloat* X = C.X.data();
    cfloat* H = C.hist.data();
    float* fr = S.frame.data();
    for (int i = 0; i < kN; ++i) fr[i] = C.in[i] * win[i];
    std::memmove(C.in.data(), C.in.data() + hop, (kN - hop) * sizeof(float));
    S.fft.forward(fr, X);

    if (fbOnF) {
        for (int k = 0; k < kBins; ++k) {
            const float f = fbEff[k];
            if (f <= 0.f) continue;
            X[k] += C.fbY[k] * rot[k] * f;
            const float m = cabs(X[k]);
            if (m > 1e-12f) X[k] *= kMagCap * ftanh(m / kMagCap) / m;
        }
    }

    if (curSub == 0) {                                  // storia di Repeat: uno slot ogni kRefHop
        cfloat* row = H + (size_t)histPos * kBins;
        for (int k = 0; k < kBins; ++k)
            if (!active(3, k)) row[k] = X[k];
    }

    // GLITCH: freeze con fase che avanza alla frequenza istantanea (rotazione di fasore, niente trig per frame)
    if (glitchAnyF) {
        for (int k = 0; k < kBins; ++k) {
            const cfloat xr = X[k];
            if (capture[k]) {
                const float m = cabs(X[k]);
                const float ph = std::arg(X[k]), php = std::arg(C.Xprev[k]);
                const float inc = expected[k] + princarg(ph - php - expected[k]);
                C.fMag[k] = m;
                C.fU[k] = m > 1e-12f ? X[k] / m : cfloat(1.f, 0.f);
                C.fR[k] = std::polar(1.f, inc);
            } else if (active(0, k)) {
                cfloat u = C.fU[k] * C.fR[k];
                if ((frameNo & 63) == 0) u /= cabs(u);    // rinormalizzazione periodica
                C.fU[k] = u;
            }
            const float gg = g[0][k];
            if (gg > 1e-5f) X[k] = X[k] * (1.f - gg) + C.fU[k] * (C.fMag[k] * gg);
            C.Xprev[k] = xr;                              // spettro grezzo per la stima della frequenza
        }
    } else {
        std::memcpy(C.Xprev.data(), X, sizeof(cfloat) * kBins);
    }

    for (int k = 0; k < kBins; ++k) {
        const float gr = g[3][k];
        if (gr > 1e-5f && rLen[k] > 0) {
            const int idx = (rStart[k] + (int)rHead[k]) % kHist;
            const cfloat y = H[(size_t)idx * kBins + k] * rotJ[(size_t)(rSub[k] % R) * kBins + k];
            X[k] = X[k] * (1.f - gr) + y * gr;
        }
    }

    for (int k = 0; k < kBins; ++k) C.src[k] = X[k];
    for (int k = 0; k < kBins; ++k) {
        const float gb = g[1][k];
        if (gb > 1e-5f) X[k] = X[k] * (1.f - gb) + C.src[map[k]] * gb;
    }

    for (int k = 0; k < kBins; ++k) X[k] *= (1.f - g[2][k]);

    transform(C, X);

    if (blurOnF) {
        for (int k = 0; k < kBins; ++k) {
            const float m = cabs(X[k]);
            if (blurStartF) C.bm[k] = m;
            const float a = blA[k];
            C.bm[k] = a * C.bm[k] + (1.f - a) * m;
            C.bU[k] = m > 1e-9f ? X[k] / m : C.bU[k] * rot[k];    // in silenzio la fase avanza alla frequenza del bin
            X[k] = C.bU[k] * C.bm[k];
        }
    }

    if (fbOnF) for (int k = 0; k < kBins; ++k) C.fbY[k] = X[k];
}

void SpectralEngine::outputTask(int o, Slot& S) {
    OutCh& O = oc[o];
    cfloat* Y = O.Y.data();
    const float* Br = &B[(size_t)o * kMaxCh];
    for (int k = 0; k < kBins; ++k) {
        cfloat base;
        if (nId > 0) base = o < nId ? ch[o].X[k] : cfloat();
        else {
            base = cfloat();
            for (int c = 0; c < cin; ++c) if (Br[c] != 0.f) base += ch[c].X[k] * Br[c];
        }
        const float w = wK[k];
        Y[k] = w > 1e-5f ? base * (1.f - w) + Pc[(size_t)k * kMaxCh + o] * sK[k] * w : base;
    }
    Y[0].imag(0.f);
    Y[kBins - 1].imag(0.f);
    float* fr = S.frame.data();
    S.fft.inverse(Y, fr);
    for (int i = synStart; i < kN; ++i) O.acc[i] += fr[i] * swin[i] * olaScale;
    std::memcpy(O.out.data(), O.acc.data() + outStart, hop * sizeof(float));
    std::memmove(O.acc.data(), O.acc.data() + hop, (kN - hop) * sizeof(float));
    std::fill(O.acc.begin() + (kN - hop), O.acc.end(), 0.f);
}

// ---------------- pool di thread ----------------
// stato del lavoro in un'unica parola atomica: un thread in ritardo non puo' prendere compiti di una fase vecchia
static inline uint64_t packJob(uint64_t seq, int phase, int total, int next) {
    return (seq << 36) | ((uint64_t)phase << 32) | ((uint64_t)total << 16) | (uint64_t)next;
}
static inline int jobNext(uint64_t s) { return (int)(s & 0xFFFF); }
static inline int jobTotal(uint64_t s) { return (int)((s >> 16) & 0xFFFF); }
static inline int jobPhase(uint64_t s) { return (int)((s >> 32) & 0xF); }

void SpectralEngine::workerLoop(int w) {
    bool rtSet = false;
    Slot& S = slots[w + 1];
    for (;;) {
        {
            std::unique_lock<std::mutex> lk(wm[w]);
            wcv[w].wait_for(lk, std::chrono::milliseconds(50), [&] { return wpend[w].load() > 0 || quit.load(); });
            if (quit.load()) return;
            if (wpend[w].load() == 0) continue;
            wpend[w].store(0);
        }
        if (!rtSet) { setRealtime(rtPeriod); rtSet = true; }
        for (;;) {
            uint64_t s = jobState.load(std::memory_order_acquire);
            if (jobNext(s) >= jobTotal(s)) break;
            if (jobState.compare_exchange_weak(s, s + 1, std::memory_order_acq_rel)) {
                runTask(jobPhase(s), jobNext(s), S);
                jobDone.fetch_add(1, std::memory_order_release);
            }
        }
    }
}

void SpectralEngine::runPhase(int phase, int total) {
    int nw = 0;
    if (total > 1) {
        const int want = threadMode == 0 ? ((cin + cout >= 16) ? 4 : 1) : threadMode == 1 ? 1 : threadMode == 2 ? 2 : 4;
        nw = std::min({want, hwThreads, kMaxThreads}) - 1;
    }
    if (nw <= 0) {
        for (int i = 0; i < total; ++i) runTask(phase, i, slots[0]);
        return;
    }
    jobSeq = (jobSeq + 1) & 0xFFFFFFF;   // unico scrittore: il thread audio
    const uint64_t seq = jobSeq;
    jobDone.store(0, std::memory_order_relaxed);
    jobState.store(packJob(seq, phase, total, 0), std::memory_order_release);
    for (int w = 0; w < nw; ++w) { wpend[w].fetch_add(1); wcv[w].notify_one(); }
    for (;;) {                                           // il thread audio lavora anche lui
        uint64_t s = jobState.load(std::memory_order_acquire);
        if (jobNext(s) >= jobTotal(s)) break;
        if (jobState.compare_exchange_weak(s, s + 1, std::memory_order_acq_rel)) {
            runTask(phase, jobNext(s), slots[0]);
            jobDone.fetch_add(1, std::memory_order_release);
        }
    }
    while (jobDone.load(std::memory_order_acquire) < total) std::this_thread::yield();
}

// ---------------- frame ----------------
void SpectralEngine::processFrame() {
    curSub = (int)(frameNo % (uint64_t)R);
    updateDecisions();
    for (int k = 0; k < kBins; ++k) {
        if (--tLife[k] <= 0) redrawT[k] = 1;
        if (redraw[k]) redrawEvent(k);
        else if (redrawT[k]) redrawTrans(k);
        redraw[k] = redrawT[k] = 0;
    }

    // S&H condiviso, a passo kRefHop
    if (curSub == 0) {
        for (int k = 0; k < kBins; ++k) {
            const bool a = sel(sSh, k, xf.sh);
            shAct[k] = a;
            shLoad[k] = 0;
            if (!a) { shCnt[k] = 0; continue; }
            if (shCnt[k] <= 0) { shLoad[k] = 1; shCnt[k] = shLen[k]; }
            --shCnt[k];
        }
    } else {
        std::fill(shLoad.begin(), shLoad.end(), 0);
    }

    const bool pxOn = xf.px[0] > 0 || xf.px[1] > 0;
    const bool pAny = xf.pRobot || xf.pWhisper || xf.pQuant || xf.pFreeze;
    const bool sAny = xf.sGamma || xf.sQuant;
    for (int k = 0; k < kBins; ++k) {
        const bool hit = (xf.eMode >= 0 && sel(sE, k, xf.e)) || (pxOn && sel(sPx, k - k % kPixel, xf.px)) ||
                         shAct[k] || (pAny && sel(sP, k, xf.p)) || (sAny && sel(sS, k, xf.s));
        wTt[k] = hit ? 1.f : 0.f;
    }

    if (std::clamp(xf.win, 0, kNumWindows - 1) != curWin) makeWindows();
    if (curSub == 0) driveT = xf.sTanh ? 1.0 + 19.0 * lerp(xf.s[0], xf.s[1], rnd()) : 1.0;

    // coefficienti condivisi (una volta per frame per tutti i canali)
    fbOnF = xf.fb[0] > 0 || xf.fb[1] > 0;
    if (fbOnF) {
        const float ex = float(hop) / kRefHop;          // stessa decadenza in secondi di HQ
        for (int k = 0; k < kBins; ++k) {
            const float f = 0.95f * lerp(xf.fb[0], xf.fb[1], uF[k]);
            fbEff[k] = f > 0.f ? std::pow(f, ex) : 0.f;
        }
    }
    blurOnF = xf.blur;
    blurStartF = blurOnF && !blurWas;
    blurWas = blurOnF;
    if (blurOnF) {
        for (int k = 0; k < kBins; ++k) {
            const float tau = 0.01f * std::pow(300.f, lerp(xf.bl[0], xf.bl[1], uB[k]));
            blA[k] = std::exp(-(float)hopSec / tau);
        }
    }
    glitchAnyF = fn[0].on;
    for (int k = 0; k < kBins && !glitchAnyF; ++k) glitchAnyF = g[0][k] > 1e-5f;

    // fase 1: canali d'ingresso in parallelo
    runPhase(0, cin);
    std::fill(pzCap.begin(), pzCap.end(), 0);
    for (int k = 0; k < kBins; ++k) {
        if (active(3, k)) hFresh[k] = 0;
        else if (curSub == R - 1) hFresh[k] = std::min(hFresh[k] + 1, kHist - 1);
    }

    // instradamento condiviso: peso, sorgente e proiezione (in cache) per bin
    {
        const float aT = 1.f - std::pow(0.8f, float(hop) / kRefHop);   // stessa costante di tempo di HQ
        for (int k = 0; k < kBins; ++k) {
            const float wE = std::max(std::max(g[0][k], g[1][k]), std::max(g[2][k], g[3][k]));
            wTs[k] += (wTt[k] - wTs[k]) * aT;
            const float w = std::max(wE, wTs[k]);
            wK[k] = w;
            sK[k] = cin == 2 ? (ch[0].X[k] + ch[1].X[k]) * 0.5f : ch[0].X[k];
            if (w <= 1e-5f) continue;
            const uint8_t set = wE >= wTs[k] ? 1 : 2;
            if (pcSet[k] == set && pcVer[k] == spatVer) continue;
            cfloat* P = &Pc[(size_t)k * kMaxCh];
            if (set == 1) {
                const Func& F = fn[std::min<int>(eF[k], kNumFuncs - 1)];
                project(lerp(F.az[0], F.az[1], uAzE[k]), lerp(F.el[0], F.el[1], uElE[k]),
                        lerp(F.sz[0], F.sz[1], uSzE[k]), lerp(F.df[0], F.df[1], uDfE[k]),
                        &phE[(size_t)k * 8], P);
            } else {
                project(lerp(xf.az[0], xf.az[1], uAzT[k]), lerp(xf.el[0], xf.el[1], uElT[k]),
                        lerp(xf.sz[0], xf.sz[1], uSzT[k]), lerp(xf.df[0], xf.df[1], uDfT[k]),
                        &phT[(size_t)k * 8], P);
            }
            pcSet[k] = set;
            pcVer[k] = spatVer;
        }
    }

    // fase 2: canali d'uscita in parallelo (instradamento + IFFT + OLA)
    runPhase(1, cout);
    std::fill(capture.begin(), capture.end(), 0);

    // testine di Repeat (in slot da kRefHop)
    const float step = 1.f / (float)R;
    for (int k = 0; k < kBins; ++k) {
        if (rLen[k] > 0 && active(3, k)) {
            const int s0 = (int)rHead[k];
            rHead[k] += rSpeed[k] * step;
            if (rHead[k] >= (float)rLen[k]) {
                rHead[k] = std::fmod(rHead[k], (float)rLen[k]);
                redraw[k] = 1; redrawF[k] = 3;
            }
            rSub[k] = ((int)rHead[k] == s0) ? rSub[k] + 1 : 0;
        }
    }
    if (curSub == R - 1) histPos = (histPos + 1) % kHist;
    ++frameNo;
}

void SpectralEngine::process(const float* const* in, float* const* out, int numSamples) {
    const double tm = bypass ? 0.0 : mix, tg = bypass ? 1.0 : gain;
    const int base = kN - hop;
    for (int i = 0; i < numSamples; ++i) {
        mixS += (tm - mixS) * 0.002;
        gainS += (tg - gainS) * 0.002;
        driveS += (driveT - driveS) * 0.002;
        const int r = rover - base;            // indice nel blocco d'uscita
        const int d = (dlPos - lat) & (kDl - 1);   // segnale originale ritardato della latenza
        for (int c = 0; c < cin; ++c) { ch[c].in[rover] = in[c][i]; ch[c].dl[dlPos] = in[c][i]; }
        dlPos = (dlPos + 1) & (kDl - 1);
        const float dm = float(1.0 - mixS), wm = float(mixS), og = float(gainS);
        const bool sat = driveS > 1.0001;
        const float dd = float(driveS), dn = float(1.0 / std::sqrt(driveS));
        for (int o = 0; o < cout; ++o) {
            float dry;
            if (nId > 0) dry = o < nId ? ch[o].dl[d] : 0.f;
            else {
                dry = 0.f;
                const float* Br = &B[(size_t)o * kMaxCh];
                for (int c = 0; c < cin; ++c) if (Br[c] != 0.f) dry += ch[c].dl[d] * Br[c];
            }
            float wet = oc[o].out[r];
            if (sat) wet = std::tanh(dd * wet) * dn;
            out[o][i] = (dry * dm + wet * wm) * og;
        }
        for (int o = cout; o < kMaxCh; ++o) out[o][i] = 0.f;
        if (++rover >= kN) { rover = base; processFrame(); }
    }
}

} // namespace sm

// implementazione di pffft (BSD, vedi pffft/LICENSE.txt), compilata in questa unita'
#include "pffft/pffft.c"
#include "pffft/pffft_common.c"
