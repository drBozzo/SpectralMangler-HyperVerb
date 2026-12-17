// Test offline di SpectralMangler: ricostruzione a processi spenti e carico CPU per modalita' Latency.
// Compilazione (dalla cartella plugins/tests):
//   clang++ -std=c++17 -O3 -I../common test_latency.cpp ../common/spectral.cpp -o test_latency -lpthread
#include "spectral.h"
#include "params.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <random>
#include <vector>
#include <algorithm>
#include <memory>

using namespace sm;

static std::vector<double> config(int mode, int fmt, bool on, int threads) {
    std::vector<double> p(kNumParams);
    for (int i = 0; i < kNumParams; ++i) p[i] = def(i).def;
    for (int f = 0; f < kNumFuncs; ++f) p[kFuncStart[f] + oOn] = on ? 1 : 0;
    p[kTOn] = on ? 1 : 0;
    p[kFbMin] = 0; p[kFbMax] = on ? 30 : 0;
    p[kBlurOn] = on ? 1 : 0;
    if (on) {
        p[kEDice] = 1; p[kPWhisper] = 1; p[kSGamma] = 1;
        p[kPxMin] = 10; p[kPxMax] = 30; p[kShMin] = 10; p[kShMax] = 30;
    }
    p[kMix] = 100; p[kOut] = 0; p[kBypass] = 0;
    p[kLatMode] = mode; p[kInFmt] = fmt; p[kOutFmt] = fmt; p[kThreads] = threads;
    return p;
}

struct Res { double errDb, cpu; uint32_t lat; };

static Res runTest(int mode, int fmt, bool on, int threads, double sr, double seconds, int block) {
    std::vector<double> p = config(mode, fmt, on, threads);
    auto e = std::make_unique<SpectralEngine>();
    e->setParams(p.data());
    e->prepare(sr);
    e->setParams(p.data());

    const int nch = fmtChannels(fmt);
    const long n = long(sr * seconds);
    std::vector<std::vector<float>> in(SpectralEngine::kMaxCh), out(SpectralEngine::kMaxCh);
    std::mt19937 rng(1234);
    std::normal_distribution<float> nd(0.f, 0.1f);
    for (int c = 0; c < SpectralEngine::kMaxCh; ++c) {
        in[c].assign(c < nch ? n : block, 0.f);
        out[c].assign(c < nch ? n : block, 0.f);
        if (c < nch) for (long i = 0; i < n; ++i) in[c][i] = nd(rng);
    }
    const float* ip[SpectralEngine::kMaxCh];
    float* op[SpectralEngine::kMaxCh];

    const auto t0 = std::chrono::steady_clock::now();
    for (long s = 0; s < n; s += block) {
        const int b = (int)std::min<long>(block, n - s);
        for (int c = 0; c < SpectralEngine::kMaxCh; ++c) {
            ip[c] = c < nch ? in[c].data() + s : in[c].data();
            op[c] = c < nch ? out[c].data() + s : out[c].data();
        }
        e->process(ip, op, b);
    }
    const double dt = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();

    Res r;
    r.lat = e->latency();
    r.cpu = dt / seconds * 100.0;
    double se = 0, sx = 0;
    const long L = r.lat;
    for (int c = 0; c < nch; ++c)
        for (long i = L + 4096; i < n; ++i) {
            const double d = double(out[c][i]) - in[c][i - L];
            se += d * d;
            sx += double(in[c][i - L]) * in[c][i - L];
        }
    r.errDb = 10.0 * std::log10(se / std::max(sx, 1e-30) + 1e-30);
    return r;
}

int main() {
    const double sr = 48000;
    const char* mname[4] = {"M=128", "M=256", "M=512", "HQ   "};
    const int fmts[2] = {1, 8};
    const char* fname[2] = {"stereo   ", "ambi 7->7"};
    std::printf("sr = %.0f Hz\n\n", sr);

    std::printf("1) Ricostruzione (processi spenti, blocchi da 100 campioni)\n");
    std::printf("formato    modo    latenza          errore\n");
    bool ok = true;
    for (int fi = 0; fi < 2; ++fi)
        for (int m = 0; m < 4; ++m) {
            const Res r = runTest(m, fmts[fi], false, 0, sr, fi == 0 ? 6.0 : 2.0, 100);
            std::printf("%s  %s  %5u camp. %5.1f ms   %7.1f dB %s\n", fname[fi], mname[m], r.lat,
                        r.lat * 1000.0 / sr, r.errDb, r.errDb < -100 ? "OK" : "FALLITO");
            if (r.errDb >= -100) ok = false;
        }

    std::printf("\n2) CPU (%% del tempo reale su un core, blocchi da 256)\n");
    std::printf("formato    modo    spenti  attivi(1 thread)  attivi(Auto)\n");
    for (int fi = 0; fi < 2; ++fi)
        for (int m = 0; m < 4; ++m) {
            const double secs = fi == 0 ? 6.0 : 2.0;
            const Res a = runTest(m, fmts[fi], false, 1, sr, secs, 256);
            const Res b = runTest(m, fmts[fi], true, 1, sr, secs, 256);
            const Res c = runTest(m, fmts[fi], true, 0, sr, secs, 256);
            std::printf("%s  %s  %5.1f%%  %8.1f%%          %6.1f%%\n", fname[fi], mname[m], a.cpu, b.cpu, c.cpu);
        }
    std::printf("\n%s\n", ok ? "RICOSTRUZIONE: tutte le modalita' sotto -100 dB" : "RICOSTRUZIONE: qualche modalita' FALLITA");
    return ok ? 0 : 1;
}
