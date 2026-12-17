#include "spectral.h"
#include <cmath>
#include <cstring>
#include <algorithm>
#include <numeric>

namespace sm {

static constexpr float kTwoPi = 6.283185307179586f;
static constexpr float kHalfPi = 1.5707963267948966f;
static constexpr float kMagCap = SpectralEngine::kN * 0.25f;   // tetto soft del feedback
static inline float princarg(float x) { return x - kTwoPi * std::round(x / kTwoPi); }
static inline float lerp(double a, double b, float t) { return float(a + (b - a) * t); }

// sceglie la modalita' tra quelle attive (on[i]) usando u in [0,1)
static int pickMode(float u, const bool* on, int n) {
    int cnt = 0;
    for (int i = 0; i < n; ++i) cnt += on[i];
    if (cnt == 0) return -1;
    int p = std::min((int)(u * cnt), cnt - 1);
    for (int i = 0; i < n; ++i)
        if (on[i] && p-- == 0) return i;
    return -1;
}
static inline float fract(float x) { return x - std::floor(x); }

// ---------------- FFT radix-2 ----------------
void FFT::init(int N) {
    n = N;
    int logn = 0;
    while ((1 << logn) < n) ++logn;
    rev.resize(n);
    for (int i = 0; i < n; ++i) {
        int r = 0;
        for (int b = 0; b < logn; ++b) r |= ((i >> b) & 1) << (logn - 1 - b);
        rev[i] = r;
    }
    tw.resize(n / 2);
    for (int k = 0; k < n / 2; ++k) tw[k] = std::polar(1.0f, -kTwoPi * k / n);
}

void FFT::run(cfloat* x, bool inv) const {
    for (int i = 0; i < n; ++i)
        if (i < rev[i]) std::swap(x[i], x[rev[i]]);
    for (int len = 2; len <= n; len <<= 1) {
        const int half = len / 2, step = n / len;
        for (int i = 0; i < n; i += len)
            for (int j = 0; j < half; ++j) {
                cfloat w = tw[j * step];
                if (inv) w = std::conj(w);
                const cfloat u = x[i + j], v = x[i + j + half] * w;
                x[i + j] = u + v;
                x[i + j + half] = u - v;
            }
    }
}

// ---------------- Engine ----------------
void SpectralEngine::makeSynthWindow() {
    const int t = std::clamp(xf.win, 0, kNumWindows - 1);
    double m = 0;
    for (int i = 0; i < kN; ++i) {
        const float x = (float)i / kN;
        float w;
        switch (t) {
            case 0:  w = 0.5f - 0.5f * std::cos(kTwoPi * x); break;                                   // Hann
            case 1:  w = 0.54f - 0.46f * std::cos(kTwoPi * x); break;                                 // Hamming
            case 2:  w = 0.42f - 0.5f * std::cos(kTwoPi * x) + 0.08f * std::cos(2 * kTwoPi * x); break; // Blackman
            case 3:  w = 1.f - std::fabs(2.f * x - 1.f); break;                                       // Triangolare
            default: w = 1.f; break;                                                                  // Rettangolare
        }
        swin[i] = w;
        m += win[i] * w;
    }
    m /= kN;
    olaScale = float(1.0 / (kN * 4.0 * m));   // overlap 75%: somma media = 4 * media(wa*ws)
    curWin = t;
}

void SpectralEngine::redrawBin(int k) {
    uS[k] = rnd(); uC[k] = rnd();
    for (int s = 0; s < kSecs; ++s) uSel[s][k] = rnd();
    uAmt[k] = rnd();
    modePick[k] = rnd();
    diceG[k] = std::pow(10.f, (rnd() * 48.f - 24.f) / 20.f);   // +-24 dB
    gam[k] = 0.3f * std::pow(10.f, rnd());                       // gamma 0.3 .. 3
    shLen[k] = 2 + (int)(rnd() * 15.f);                          // S&H 2..16 frame
    uF[k] = rnd(); uB[k] = rnd();
    pzCap[k] = 1;
}

void SpectralEngine::prepare(double sampleRate) {
    sr = sampleRate;
    hopSec = kHop / sr;
    binHz = sr / kN;
    fft.init(kN);
    win.resize(kN);
    swin.resize(kN);
    for (int i = 0; i < kN; ++i) win[i] = 0.5f - 0.5f * std::cos(kTwoPi * i / kN);
    expected.resize(kBins);
    rot.resize(kBins);
    for (int k = 0; k < kBins; ++k) {
        expected[k] = kTwoPi * k * kHop / kN;
        rot[k] = std::polar(1.f, expected[k]);
    }
    makeSynthWindow();

    for (int f = 0; f < kNumFuncs; ++f) {
        remain[f].assign(kBins, 0);
        g[f].assign(kBins, 0.f);
        coef[f].assign(kBins, 0.f);
        amt[f].assign(kBins, 0.f);
    }
    map.resize(kBins);
    std::iota(map.begin(), map.end(), 0);
    capture.assign(kBins, 0);
    redraw.assign(kBins, 0);
    pzCap.assign(kBins, 0);
    shLoad.assign(kBins, 0);
    shAct.assign(kBins, 0);
    shCnt.assign(kBins, 0);
    shLen.assign(kBins, 4);
    rStart.assign(kBins, 0);
    rLen.assign(kBins, 0);
    rHead.assign(kBins, 0.f);
    rSpeed.assign(kBins, 1.f);
    histPos = 0;

    uS.resize(kBins); uC.resize(kBins);
    for (int s = 0; s < kSecs; ++s) uSel[s].resize(kBins);
    uAmt.resize(kBins); modePick.resize(kBins); diceG.resize(kBins);
    gam.resize(kBins); uF.resize(kBins); uB.resize(kBins);
    for (int k = 0; k < kBins; ++k) redrawBin(k);
    curS.assign(kBins, (float)spread[1]);
    curC.assign(kBins, (float)cross[0]);

    for (auto& C : ch) {
        C.in.assign(kN, 0.f);
        C.out.assign(kN, 0.f);
        C.acc.assign(kN, 0.f);
        C.prevPh.assign(kBins, 0.f);
        C.fMag.assign(kBins, 0.f);
        C.fPh.assign(kBins, 0.f);
        C.fInc.assign(kBins, 0.f);
        C.mag.assign(kBins, 0.f);
        C.pz.assign(kBins, 0.f);
        C.bm.assign(kBins, 0.f);
        C.bp.assign(kBins, 0.f);
        C.X.assign(kN, cfloat());
        C.src.assign(kBins, cfloat());
        C.hist.assign((size_t)kHist * kBins, cfloat());
        C.shv.assign(kBins, cfloat());
        C.fbY.assign(kBins, cfloat());
    }
    rover = kLatency;
    mixS = bypass ? 0 : mix;
    gainS = bypass ? 1 : gain;
    driveT = driveS = 1.0;
}

void SpectralEngine::setParams(const double* p) {
    bypass = p[kBypass] > 0.5;
    mix = p[kMix] / 100.0;
    gain = std::pow(10.0, p[kOut] / 20.0);
    spread[0] = p[kSpreadMin] / 100.0; spread[1] = p[kSpreadMax] / 100.0;
    cross[0]  = p[kCrossMin] / 100.0;  cross[1]  = p[kCrossMax] / 100.0;
    for (int f = 0; f < kNumFuncs; ++f) {
        const double* q = p + kFuncStart[f];
        Func& F = fn[f];
        F.on = q[oOn] > 0.5;
        F.w[0] = q[oWMin]; F.w[1] = q[oWMax];
        F.d[0] = q[oDMin]; F.d[1] = q[oDMax];
        F.h[0] = q[oHMin]; F.h[1] = q[oHMax];
        F.f[0] = q[oFMin]; F.f[1] = q[oFMax];
        F.lo = q[oFLo];    F.hi = q[oFHi];
        F.x[0] = q[oXMin]; F.x[1] = q[oXMax];
        if (kFuncSize[f] > oSMax) { F.s[0] = q[oSMin]; F.s[1] = q[oSMax]; }
        else { F.s[0] = F.s[1] = 1.0; }
    }
    auto pc = [&](int id) { return p[id] / 100.0; };
    xf.eInv = p[kEInv] > 0.5; xf.eDice = p[kEDice] > 0.5; xf.eRecip = p[kERecip] > 0.5;
    xf.e[0] = pc(kEMin); xf.e[1] = pc(kEMax);
    xf.win = (int)std::lround(p[kWindow]);
    xf.px[0] = pc(kPxMin); xf.px[1] = pc(kPxMax);
    xf.sh[0] = pc(kShMin); xf.sh[1] = pc(kShMax);
    xf.pRobot = p[kPRobot] > 0.5; xf.pWhisper = p[kPWhisper] > 0.5;
    xf.pQuant = p[kPQuant] > 0.5; xf.pFreeze = p[kPFreeze] > 0.5;
    xf.p[0] = pc(kPMin); xf.p[1] = pc(kPMax);
    xf.sTanh = p[kSTanh] > 0.5; xf.sGamma = p[kSGamma] > 0.5; xf.sQuant = p[kSQuant] > 0.5;
    xf.s[0] = pc(kSMin); xf.s[1] = pc(kSMax);
    xf.fb[0] = pc(kFbMin); xf.fb[1] = pc(kFbMax);
    xf.blur = p[kBlurOn] > 0.5;
    xf.bl[0] = pc(kBlurMin); xf.bl[1] = pc(kBlurMax);
}

float SpectralEngine::rnd() {
    rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
    return (rng >> 8) * (1.0f / 16777216.0f);
}

int SpectralEngine::poisson(double lambda) {
    if (lambda <= 0) return 0;
    const double L = std::exp(-lambda);
    double p = 1.0;
    int k = 0;
    do { ++k; p *= rnd(); } while (p > L && k < 64);
    return k - 1;
}

void SpectralEngine::spawn(int f) {
    const Func& F = fn[f];
    const int n = poisson(lerp(F.d[0], F.d[1], rnd()) * hopSec);
    double lo = std::max(std::min(F.lo, F.hi), binHz);
    double hi = std::min(std::max(F.lo, F.hi), sr * 0.5);
    if (hi < lo) hi = lo;

    for (int e = 0; e < n; ++e) {
        const int w = std::clamp((int)std::lround(lerp(F.w[0], F.w[1], rnd())), 1, kBins);
        const double fc = lo * std::pow(hi / lo, (double)rnd());     // log-uniforme
        const int start = std::clamp((int)std::lround(fc / binHz) - w / 2, 0, kBins - w);
        const int dur = std::max(1, (int)std::lround(lerp(F.h[0], F.h[1], rnd()) * 0.001 / hopSec));
        const double fade = lerp(F.f[0], F.f[1], rnd()) * 0.001;
        const float c = fade <= 0 ? 0.f : (float)std::exp(-hopSec / fade);
        const float x = lerp(F.x[0], F.x[1], rnd());
        const int L = std::clamp((int)std::lround(x * 0.001 / hopSec), 1, kHist - 1);
        const float spd = lerp(F.s[0], F.s[1], rnd());

        for (int k = start; k < start + w; ++k) {
            const bool idle = remain[f][k] == 0 && g[f][k] < 1e-3f;
            if (f == 0 && idle) capture[k] = 1;
            if (idle || f == 1 || f == 2) redraw[k] = 1;   // nuova estrazione per bin
            remain[f][k] = std::max(remain[f][k], dur);
            coef[f][k] = c;
            if (f == 1) {
                const int s = (int)std::lround(x * (rnd() * 2.f - 1.f));
                map[k] = std::clamp(k + s, 0, kBins - 1);
                amt[f][k] = 1.f;
            } else if (f == 3) {
                if (idle) {
                    rLen[k] = L;
                    rStart[k] = (histPos - L + kHist) % kHist;
                    rHead[k] = 0.f;
                    rSpeed[k] = spd;
                }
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
            int& R = remain[f][k];
            float t = 0.f;
            if (fn[f].on && R > 0) { --R; t = amt[f][k]; } else R = 0;
            g[f][k] += (t - g[f][k]) * (1.f - coef[f][k]);
        }
    }
}

static inline void setMag(cfloat& x, float m, float nm, float rph) {
    if (m > 1e-12f) x *= nm / m;
    else x = std::polar(nm, rph);
}

void SpectralEngine::transform(Chan& C, cfloat* X) {
    float* M = C.mag.data();
    for (int k = 0; k < kBins; ++k)
        if (pzCap[k]) C.pz[k] = std::arg(X[k]);

    // ENERGIA: inversione nel gruppo, dadi, reciproco
    const bool eOn[3] = {xf.eInv, xf.eDice, xf.eRecip};
    if (eOn[0] || eOn[1] || eOn[2]) {
        for (int k = 0; k < kBins; ++k) M[k] = std::abs(X[k]);
        for (int k = 0; k < kBins; ++k) {
            if (!sel(sE, k, xf.e)) continue;
            const int mode = pickMode(modePick[k], eOn, 3);
            const float m = M[k];
            float nm;
            if (mode == 1) {
                nm = m * diceG[k];
            } else {
                const int lo = std::max(0, k - 6), hi = std::min(kBins - 1, k + 6);
                float mn = 1e30f, mx = 0.f, sum = 0.f;
                for (int j = lo; j <= hi; ++j) { mn = std::min(mn, M[j]); mx = std::max(mx, M[j]); sum += M[j]; }
                if (mode == 0) nm = mx + mn - m;
                else {
                    const float lm = sum / float(hi - lo + 1);
                    nm = std::min(lm * lm / std::max(m, 1e-9f), 4.f * lm);
                }
            }
            setMag(X[k], m, nm, rnd() * kTwoPi);
        }
    }

    // PIXEL: bitcrush in frequenza (blocchi con modulo medio)
    if (xf.px[0] > 0 || xf.px[1] > 0) {
        for (int b = 0; b < kBins; b += kPixel) {
            if (!sel(sPx, b, xf.px)) continue;
            const int e = std::min(b + kPixel, kBins);
            float mean = 0.f;
            for (int k = b; k < e; ++k) mean += std::abs(X[k]);
            mean /= float(e - b);
            for (int k = b; k < e; ++k) setMag(X[k], std::abs(X[k]), mean, rnd() * kTwoPi);
        }
    }

    // S&H: bitcrush nel tempo
    for (int k = 0; k < kBins; ++k) {
        if (!shAct[k]) continue;
        if (shLoad[k]) C.shv[k] = X[k];
        X[k] = C.shv[k];
    }

    // FASE: robot, whisper, quantizzazione, freeze
    const bool pOn[4] = {xf.pRobot, xf.pWhisper, xf.pQuant, xf.pFreeze};
    if (pOn[0] || pOn[1] || pOn[2] || pOn[3]) {
        for (int k = 0; k < kBins; ++k) {
            if (!sel(sP, k, xf.p)) continue;
            const int mode = pickMode(fract(modePick[k] * 3.71f), pOn, 4);
            const float m = std::abs(X[k]);
            float ph;
            switch (mode) {
                case 0:  ph = 0.f; break;
                case 1:  ph = rnd() * kTwoPi; break;
                case 2:  ph = std::round(std::arg(X[k]) / kHalfPi) * kHalfPi; break;
                default: ph = C.pz[k]; break;
            }
            X[k] = std::polar(m, ph);
        }
    }

    // SATURAZIONE spettrale: gamma, quantizzazione del modulo
    const bool sOn[2] = {xf.sGamma, xf.sQuant};
    if (sOn[0] || sOn[1]) {
        float mean = 0.f, peak = 0.f;
        for (int k = 0; k < kBins; ++k) { M[k] = std::abs(X[k]); mean += M[k]; peak = std::max(peak, M[k]); }
        mean = std::max(mean / kBins, 1e-9f);
        for (int k = 0; k < kBins; ++k) {
            if (!sel(sS, k, xf.s)) continue;
            const int mode = pickMode(fract(modePick[k] * 7.13f), sOn, 2);
            const float m = M[k];
            float nm;
            if (mode == 0) nm = std::min(mean * std::pow(m / mean, gam[k]), peak);
            else nm = m > 1e-9f ? std::pow(10.f, std::round(20.f * std::log10(m) / 6.f) * 6.f / 20.f) : 0.f;
            setMag(X[k], m, nm, rnd() * kTwoPi);
        }
    }
}

void SpectralEngine::processFrame(int numCh) {
    updateDecisions();
    for (int k = 0; k < kBins; ++k)
        if (redraw[k]) { redrawBin(k); redraw[k] = 0; }

    // S&H: decisioni condivise
    for (int k = 0; k < kBins; ++k) {
        const bool a = sel(sSh, k, xf.sh);
        shAct[k] = a;
        shLoad[k] = 0;
        if (!a) { shCnt[k] = 0; continue; }
        if (shCnt[k] <= 0) { shLoad[k] = 1; shCnt[k] = shLen[k]; }
        --shCnt[k];
    }

    if (std::clamp(xf.win, 0, kNumWindows - 1) != curWin) makeSynthWindow();
    driveT = xf.sTanh ? 1.0 + 19.0 * lerp(xf.s[0], xf.s[1], rnd()) : 1.0;
    const bool fbOn = xf.fb[0] > 0 || xf.fb[1] > 0;

    for (int c = 0; c < numCh; ++c) {
        Chan& C = ch[c];
        cfloat* X = C.X.data();
        cfloat* H = C.hist.data();
        for (int i = 0; i < kN; ++i) X[i] = cfloat(C.in[i] * win[i], 0.f);
        fft.forward(X);

        // FEEDBACK spettrale: uscita del frame precedente (fase riallineata), limitata in modo soft
        if (fbOn) {
            for (int k = 0; k < kBins; ++k) {
                const float f = 0.95f * lerp(xf.fb[0], xf.fb[1], uF[k]);
                if (f <= 0.f) continue;
                X[k] += C.fbY[k] * rot[k] * f;
                const float m = std::abs(X[k]);
                if (m > 1e-12f) X[k] *= kMagCap * std::tanh(m / kMagCap) / m;
            }
        }

        // storia per Repeat (i bin in loop non vengono sovrascritti)
        cfloat* row = H + (size_t)histPos * kBins;
        for (int k = 0; k < kBins; ++k)
            if (!active(3, k)) row[k] = X[k];

        // GLITCH
        for (int k = 0; k < kBins; ++k) {
            const float ph = std::arg(X[k]);
            const float inc = expected[k] + princarg(ph - C.prevPh[k] - expected[k]);
            C.prevPh[k] = ph;
            if (capture[k]) {
                C.fMag[k] = std::abs(X[k]); C.fPh[k] = ph; C.fInc[k] = inc;
            } else if (active(0, k)) {
                C.fPh[k] = princarg(C.fPh[k] + C.fInc[k]);
            }
            const float gg = g[0][k];
            if (gg > 1e-5f) X[k] = X[k] * (1.f - gg) + std::polar(C.fMag[k], C.fPh[k]) * gg;
        }

        // REPEAT
        for (int k = 0; k < kBins; ++k) {
            const float gr = g[3][k];
            if (gr > 1e-5f && rLen[k] > 0) {
                const int idx = (rStart[k] + (int)rHead[k]) % kHist;
                X[k] = X[k] * (1.f - gr) + H[(size_t)idx * kBins + k] * gr;
            }
        }

        // BLENDER
        for (int k = 0; k < kBins; ++k) C.src[k] = X[k];
        for (int k = 0; k < kBins; ++k) {
            const float gb = g[1][k];
            if (gb > 1e-5f) X[k] = X[k] * (1.f - gb) + C.src[map[k]] * gb;
        }

        // POISSON
        for (int k = 0; k < kBins; ++k) X[k] *= (1.f - g[2][k]);

        // TRANSFORM
        transform(C, X);

        // BLUR: media esponenziale del modulo per bin (10 ms .. 3 s)
        for (int k = 0; k < kBins; ++k) {
            const float m = std::abs(X[k]);
            if (xf.blur) {
                const float tau = 0.01f * std::pow(300.f, lerp(xf.bl[0], xf.bl[1], uB[k]));
                const float a = std::exp(-(float)hopSec / tau);
                C.bm[k] = a * C.bm[k] + (1.f - a) * m;
                const float ph = m > 1e-9f ? std::arg(X[k]) : princarg(C.bp[k] + expected[k]);
                C.bp[k] = ph;
                X[k] = std::polar(C.bm[k], ph);
            } else {
                C.bm[k] = m;
                C.bp[k] = std::arg(X[k]);
            }
        }

        for (int k = 0; k < kBins; ++k) C.fbY[k] = X[k];
    }
    std::fill(pzCap.begin(), pzCap.end(), 0);

    // STEREO: cross-talk e spread per bin
    if (numCh == 2) {
        cfloat* L = ch[0].X.data();
        cfloat* R = ch[1].X.data();
        for (int k = 0; k < kBins; ++k) {
            curS[k] += (lerp(spread[0], spread[1], uS[k]) - curS[k]) * 0.2f;
            curC[k] += (lerp(cross[0], cross[1], uC[k]) - curC[k]) * 0.2f;
            const float a = curC[k];
            const cfloat l = L[k] * (1.f - a) + R[k] * a;
            const cfloat r = R[k] * (1.f - a) + L[k] * a;
            const cfloat m = (l + r) * 0.5f, s = (l - r) * (0.5f * curS[k]);
            L[k] = m + s;
            R[k] = m - s;
        }
    }

    // SINTESI (finestra di sintesi selezionabile)
    for (int c = 0; c < numCh; ++c) {
        Chan& C = ch[c];
        cfloat* X = C.X.data();
        X[0].imag(0.f);
        X[kN / 2].imag(0.f);
        for (int k = 1; k < kN / 2; ++k) X[kN - k] = std::conj(X[k]);
        fft.inverse(X);

        for (int i = 0; i < kN; ++i) C.acc[i] += X[i].real() * swin[i] * olaScale;
        std::memcpy(C.out.data(), C.acc.data(), kHop * sizeof(float));
        std::memmove(C.acc.data(), C.acc.data() + kHop, (kN - kHop) * sizeof(float));
        std::fill(C.acc.begin() + (kN - kHop), C.acc.end(), 0.f);
        std::memmove(C.in.data(), C.in.data() + kHop, (kN - kHop) * sizeof(float));
    }
    std::fill(capture.begin(), capture.end(), 0);

    for (int k = 0; k < kBins; ++k) {
        if (rLen[k] > 0 && active(3, k)) {
            rHead[k] += rSpeed[k];
            if (rHead[k] >= (float)rLen[k]) {
                rHead[k] = std::fmod(rHead[k], (float)rLen[k]);
                redraw[k] = 1;
            }
        }
    }
    histPos = (histPos + 1) % kHist;
}

void SpectralEngine::process(const float* const* in, float* const* out, int numCh, int numSamples) {
    numCh = std::min(numCh, kMaxCh);
    const double tm = bypass ? 0.0 : mix, tg = bypass ? 1.0 : gain;
    for (int i = 0; i < numSamples; ++i) {
        mixS += (tm - mixS) * 0.002;
        gainS += (tg - gainS) * 0.002;
        driveS += (driveT - driveS) * 0.002;
        const int r = rover - kLatency;
        for (int c = 0; c < numCh; ++c) {
            Chan& C = ch[c];
            C.in[rover] = in[c][i];
            const float dry = C.in[r];
            float wet = C.out[r];
            if (driveS > 1.0001) wet = float(std::tanh(driveS * wet) / std::sqrt(driveS));   // saturazione nel tempo
            out[c][i] = float((dry * (1.0 - mixS) + wet * mixS) * gainS);
        }
        if (++rover >= kN) { rover = kLatency; processFrame(numCh); }
    }
}

} // namespace sm
