// HyperVerb – spectral splitter: harmonic / percussive / residual(noise) / formant
// Causal median-filtering HPSS (FitzGerald 2010) with residual (Driedger et al. 2014).
// Formants: cepstral envelope (low lifter) minus tilt (very low lifter) -> peak regions of the
// harmonic part. Soft masks sum to 1, so the four streams sum back to the input. Latency = N samples.
#pragma once
#include <algorithm>
#include <cmath>
#include <complex>
#include <vector>

namespace hv {

class FFT {
public:
    void init(int n) {
        N = n; rev.resize(n); tw.resize(n / 2);
        int bits = 0; while ((1 << bits) < n) ++bits;
        for (int i = 0; i < n; ++i) {
            int r = 0;
            for (int b = 0; b < bits; ++b) if (i & (1 << b)) r |= 1 << (bits - 1 - b);
            rev[i] = r;
        }
        for (int i = 0; i < n / 2; ++i) tw[i] = std::polar(1.f, -2.f * (float)M_PI * i / n);
    }
    void run(std::complex<float>* x, bool inverse) const {
        for (int i = 0; i < N; ++i) if (i < rev[i]) std::swap(x[i], x[rev[i]]);
        for (int len = 2; len <= N; len <<= 1) {
            const int half = len >> 1, step = N / len;
            for (int i = 0; i < N; i += len)
                for (int j = 0; j < half; ++j) {
                    std::complex<float> w = tw[j * step];
                    if (inverse) w = std::conj(w);
                    const std::complex<float> u = x[i + j], v = x[i + j + half] * w;
                    x[i + j] = u + v; x[i + j + half] = u - v;
                }
        }
        if (inverse) { const float s = 1.f / N; for (int i = 0; i < N; ++i) x[i] *= s; }
    }
private:
    int N = 0;
    std::vector<int> rev;
    std::vector<std::complex<float>> tw;
};

class Splitter {
public:
    static constexpr int N = 2048, HOP = 512, BINS = N / 2 + 1, HLEN = 9, PLEN = 17;

    void prepare(const FFT* f) {
        fft = f;
        win.resize(N);
        for (int i = 0; i < N; ++i) win[i] = std::sqrt(0.5f * (1.f - std::cos(2.f * (float)M_PI * i / N)));
        frame.assign(N, 0.f); fifoIn.assign(HOP, 0.f);
        for (int s = 0; s < 4; ++s) { fifoOut[s].assign(HOP, 0.f); ola[s].assign(N, 0.f); mask[s].assign(BINS, 0.f); }
        hist.assign(HLEN * BINS, 0.f);
        spec.assign(N, {0.f, 0.f}); buf.assign(N, {0.f, 0.f}); cep.assign(N, {0.f, 0.f}); env.assign(BINS, 0.f);
        mag.assign(BINS, 0.f); Hm.assign(BINS, 0.f); Pm.assign(BINS, 0.f);
        hpos = pos = 0;
        xh.assign(2 * HB, 0.f); hp = 0;
        for (auto& b : hc) for (auto& f : b) f.assign(2049, 0.f);
        tw.assign(2049, 0.f);
        cur = 0; xf = XF; haveFilters = false;
        designWindow();
    }

    void setBeta(float b) { beta = b < 1.f ? 1.f : b; }

    // ---- low-latency mode (filter-bank equalizer, Loellmann & Vary 2007) ----------------------
    // Masks are still estimated on 2048-point frames, but the signal is NOT resynthesised by
    // overlap-add: each mask becomes a linear-phase FIR (IFFT of the mask, Hann-windowed to T taps)
    // applied in the time domain. Masks sum to 1 -> filters sum to a pure delay -> exact sum.
    // Signal latency = (T-1)/2 samples instead of N. mode: 0 -> 513 taps, 1 -> 1025, 2 -> 2049,
    // 3 -> classic STFT/OLA (latency N).
    enum { kFir512 = 0, kFir1024, kFir2048, kOla };
    void setMode(int m) {
        m = m < 0 ? 0 : (m > kOla ? kOla : m);
        if (m == mode) return;
        mode = m;
        taps = mode == kFir512 ? 513 : (mode == kFir1024 ? 1025 : 2049);
        designWindow();
        haveFilters = false;
    }
    int latency() const { return mode == kOla ? N : (taps - 1) / 2; }
    // slave mode: use the masks of another splitter (same frame timing) instead of analysing this channel
    void setMaskSource(const Splitter* src) { maskSrc = src; }

    // read-only access for the UI (last analysed frame)
    const float* magnitude() const { return mag.data(); }
    const float* maskOf(int s) const { return mask[s].data(); }

    // out4: [0] harmonic, [1] percussive, [2] residual/noise, [3] formant
    inline void process(float x, float* out4) {
        fifoIn[pos] = x;
        if (mode == kOla) {
            for (int s = 0; s < 4; ++s) out4[s] = fifoOut[s][pos];
        } else {
            xh[hp] = x; xh[hp + HB] = x;                           // double buffer: contiguous window
            const float* w = &xh[hp + HB - (taps - 1)];
            const int c = (taps - 1) / 2;
            const float xd = w[c];                                 // input delayed by the filter latency
            float y[3];
            firAll(hc[cur], w, y);
            if (xf < XF) {                                         // crossfade old -> new filters
                float yo[3]; firAll(hc[cur ^ 1], w, yo);
                const float a = (float)(xf + 1) / XF;
                for (int k = 0; k < 3; ++k) y[k] = yo[k] + a * (y[k] - yo[k]);
                ++xf;
            }
            out4[0] = y[0]; out4[1] = y[1]; out4[3] = y[2];
            out4[2] = xd - y[0] - y[1] - y[2];                     // residual = delta - H - T - F
            hp = (hp + 1) & (HB - 1);
        }
        if (++pos == HOP) { pos = 0; doFrame(); }
    }

private:
    void doFrame() {
        std::move(frame.begin() + HOP, frame.end(), frame.begin());
        std::copy(fifoIn.begin(), fifoIn.end(), frame.end() - HOP);
        for (int i = 0; i < N; ++i) spec[i] = {frame[i] * win[i], 0.f};
        fft->run(spec.data(), false);

        if (maskSrc) {
            for (int s = 0; s < 4; ++s) std::copy(maskSrc->mask[s].begin(), maskSrc->mask[s].end(), mask[s].begin());
        } else {
        float* h = &hist[hpos * BINS];
        for (int k = 0; k < BINS; ++k) { mag[k] = std::abs(spec[k]); h[k] = mag[k]; }
        hpos = (hpos + 1) % HLEN;

        float tmp[PLEN];
        for (int k = 0; k < BINS; ++k) {                       // median over time (past frames)
            for (int j = 0; j < HLEN; ++j) tmp[j] = hist[j * BINS + k];
            std::nth_element(tmp, tmp + HLEN / 2, tmp + HLEN);
            Hm[k] = tmp[HLEN / 2];
        }
        for (int k = 0; k < BINS; ++k) {                       // median over frequency
            for (int j = 0; j < PLEN; ++j) {
                int idx = k - PLEN / 2 + j;
                idx = idx < 0 ? 0 : (idx >= BINS ? BINS - 1 : idx);
                tmp[j] = mag[idx];
            }
            std::nth_element(tmp, tmp + PLEN / 2, tmp + PLEN);
            Pm[k] = tmp[PLEN / 2];
        }
        const float bb = beta * beta;
        for (int k = 0; k < BINS; ++k) {
            const float a2 = Hm[k] * Hm[k], b2 = Pm[k] * Pm[k];
            const float mh = a2 / (a2 + bb * b2 + 1e-12f);
            const float mp = b2 / (b2 + bb * a2 + 1e-12f);
            mask[0][k] = mh; mask[1][k] = mp;
            mask[2][k] = std::max(0.f, 1.f - mh - mp);
        }

        // real cepstrum of log magnitude
        for (int k = 0; k < BINS; ++k) cep[k] = {std::log(mag[k] + 1e-9f), 0.f};
        for (int k = 1; k < N / 2; ++k) cep[N - k] = cep[k];
        fft->run(cep.data(), true);
        lifter(QENV);  for (int k = 0; k < BINS; ++k) env[k] = buf[k].real();
        lifter(QTILT); for (int k = 0; k < BINS; ++k) {
            const float d = env[k] - buf[k].real();           // formant prominence (log units)
            const float F = 0.5f * (1.f + std::tanh(3.f * (d - 0.4f)));
            mask[3][k] = mask[0][k] * F;
            mask[0][k] *= 1.f - F;
        }
        }

        if (mode != kOla) { designFilters(); return; }

        for (int s = 0; s < 4; ++s) {
            for (int k = 0; k < BINS; ++k) buf[k] = spec[k] * mask[s][k];
            for (int k = 1; k < N / 2; ++k) buf[N - k] = std::conj(buf[k]);
            fft->run(buf.data(), true);
            float* o = ola[s].data();
            for (int i = 0; i < N; ++i) o[i] += buf[i].real() * win[i] * 0.5f;   // sqrt-Hann^2, hop N/4 -> sum 2
            std::copy(o, o + HOP, fifoOut[s].begin());
            std::move(o + HOP, o + N, o);
            std::fill(o + N - HOP, o + N, 0.f);
        }
    }

    void designWindow() {                                          // symmetric Hann, peak 1 at the centre tap
        if (tw.empty()) return;
        for (int j = 0; j < taps; ++j) tw[j] = 0.5f * (1.f - std::cos(2.f * (float)M_PI * j / (taps - 1)));
    }

    // mask -> zero-phase impulse response (IFFT) -> centred, windowed, linear-phase FIR of 'taps'
    void designFilters() {
        static const int S[3] = {0, 1, 3};                         // H, T, F (N = remainder)
        const int nxt = cur ^ 1, c = (taps - 1) / 2;
        for (int f = 0; f < 3; ++f) {
            for (int k = 0; k < BINS; ++k) buf[k] = {mask[S[f]][k], 0.f};
            for (int k = 1; k < N / 2; ++k) buf[N - k] = buf[k];
            fft->run(buf.data(), true);
            float* h = hc[nxt][f].data();
            for (int j = 0; j < taps; ++j) h[j] = buf[(j - c + N) % N].real() * tw[j];
        }
        if (!haveFilters) { for (int f = 0; f < 3; ++f) hc[cur][f] = hc[nxt][f]; haveFilters = true; }
        cur = nxt; xf = 0;
    }

    inline void firAll(const std::vector<float>* h3, const float* w, float* y) const {
        const float* a = h3[0].data(); const float* b = h3[1].data(); const float* c = h3[2].data();
        // 4 independent partial sums per filter (explicit, so it vectorises without -ffast-math)
        float A[4] = {0, 0, 0, 0}, B[4] = {0, 0, 0, 0}, C[4] = {0, 0, 0, 0};
        const int n4 = taps & ~3;
        for (int k = 0; k < n4; k += 4)
            for (int l = 0; l < 4; ++l) { const float v = w[k + l]; A[l] += a[k + l] * v; B[l] += b[k + l] * v; C[l] += c[k + l] * v; }
        float s0 = (A[0] + A[1]) + (A[2] + A[3]), s1 = (B[0] + B[1]) + (B[2] + B[3]), s2 = (C[0] + C[1]) + (C[2] + C[3]);
        for (int k = n4; k < taps; ++k) { const float v = w[k]; s0 += a[k] * v; s1 += b[k] * v; s2 += c[k] * v; }
        y[0] = s0; y[1] = s1; y[2] = s2;
    }

    // keep cepstral coefficients |n| < q, transform back -> smoothed log spectrum in buf
    void lifter(int q) {
        for (int i = 0; i < N; ++i) buf[i] = (i < q || i > N - q) ? std::complex<float>(cep[i].real(), 0.f) : std::complex<float>(0.f, 0.f);
        fft->run(buf.data(), false);
    }

    static constexpr int QENV = 40, QTILT = 8;
    const FFT* fft = nullptr;
    const Splitter* maskSrc = nullptr;
    float beta = 2.f;
    int pos = 0, hpos = 0;
    std::vector<float> win, frame, fifoIn, fifoOut[4], ola[4], mask[4], hist, mag, Hm, Pm, env;
    std::vector<std::complex<float>> spec, buf, cep;

    // low-latency FIR state
    static constexpr int HB = 4096, XF = 64;
    int mode = kOla, taps = 2049, hp = 0, cur = 0, xf = XF;
    bool haveFilters = false;
    std::vector<float> xh, tw, hc[2][3];
};

} // namespace hv
