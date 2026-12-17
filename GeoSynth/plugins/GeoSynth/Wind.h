// GeoSynth — strato vento (SPEC §5.2): secondo strumento, in parallelo al terreno.
// Il vento non è più un tipo di cella (che cambiava a ogni passo dell'automa e faceva "scattare" il suono):
// è un campo continuo sulla sfera, fatto di un fondo e di raffiche che nascono, viaggiano e muoiono.
// Il terreno lo modula solo lentamente: esposizione (pianura 1, collina 0,55, montagna 0,2, vetta 0,08, mare 0,1),
// colore (costa, rugosità) e Q (vicinanza alle montagne) scivolano con W: Terrain Follow.
// Rif.: BIBLIOGRAFIA §K (Taylor K1, raffica 1−cos K3, Kaimal, Strouhal, U³).
#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>
#include <algorithm>
#include "Grid.h"
#include "Terrain.h"

namespace geo {

struct WindSettings {
    float level = 0.1f, gustMax = 0.5f, gustiness = 0.5f, length = 4.f, sizeDeg = 35.f;
    float travel = 15.f, spread = 0.3f, turb = 0.3f, turbRate = 0.3f, colour = 0.f, follow = 6.f;
};

template <int N> class WindLayer {
public:
    static constexpr int kEv = 32;     // raffiche contemporanee al massimo
    static constexpr int kB  = 3;      // bande per cella (centro ±0,75 ottave)

    void init(const Grid& g)
    {
        for (int c = 0; c < kCells; ++c) {
            P[c] = g.centre[c];
            uint64_t s = 0xA11CEull + (uint64_t)c * 0x9E3779B97F4A7C15ull;
            rng[c] = (uint32_t)(splitmix64(s) | 1u);
            jit[c] = (float)((splitmix64(s) >> 11) * (1.0 / 9007199254740992.0) - 0.5);   // ±0,5 ottave
        }
        reset();
    }
    void reset()
    {
        primed = false; nEv = 0;
        std::memset(s1, 0, sizeof(s1)); std::memset(s2, 0, sizeof(s2));
        for (int c = 0; c < kCells; ++c) { gPrev[c] = 0.f; t1[c] = t2[c] = 0.f; }
    }

    // aggiunge il vento di un chunk (n ≤ N campioni) ai buffer per cella xc; on[c] = la cella ha segnale
    void render(const CellData& d, const WindSettings& w, double fs, int n, const float* env, float gain, const float* mask,
                float (*xc)[N], bool* on)
    {
        const double dt = n / fs;

        // ---- terreno → esposizione, colore, Q (glide lento, indipendente da Smoothness) ----
        static const float kExpo[kNumTypes] = { 0.1f, 1.f, 0.55f, 0.2f, 0.08f };   // Canyon, Pianura, Collina, Montagna, Vetta
        const float kF = primed ? (float)(1.0 - std::exp(-dt / std::max(0.05f, w.follow))) : 1.f;
        double e2 = 0.0;
        for (int c = 0; c < kCells; ++c) {
            const float eT = kExpo[std::min<int>(d.type[c], kNumTypes - 1)];
            const double coast = d.seaDist[c] >= 0 ? std::exp(-std::max(0, d.seaDist[c] - 1) / 2.0) : 0.0;
            const double mount = d.mountDist[c] >= 0 ? std::exp(-std::max(0, d.mountDist[c] - 1) / 1.5) : 0.0;
            const float lf = (float)(std::log2(150.0) + 3.5 * coast + 0.7 * d.roughN[c] + 0.6 * jit[c]);
            const float lq = (float)std::log(1.5 + 5.0 * mount);
            expo[c] += kF * (eT - expo[c]);
            lfc[c]  += kF * (lf - lfc[c]);
            lQ[c]   += kF * (lq - lQ[c]);
            e2 += (double)expo[c] * expo[c];
        }
        primed = true;

        // ---- raffiche: nascita (Poisson, 2·Gustiness/s, sulle celle esposte), trasporto, inviluppo 1−cos ----
        if (nEv < kEv && rand01() < 2.0 * w.gustiness * dt) spawn(w);
        const double sig = std::max(0.05, w.sizeDeg * M_PI / 180.0);
        const double inv2 = 1.0 / (sig * sig);
        const float kFe = (float)(1.0 - std::exp(-dt / 1.5));                     // fetch: 1,5 s
        float u[kCells] = {};
        for (int i = 0; i < nEv;) {
            Ev& e = ev[i];
            e.age += dt;
            if (e.age >= e.T) { ev[i] = ev[--nEv]; continue; }
            e.p = normalize(rotateAxis(e.p, e.k, e.omega * dt));                  // Taylor: trasporto lungo un cerchio massimo
            int cn = 0; double best = -2.0;
            for (int c = 0; c < kCells; ++c) { const double dd = dot(P[c], e.p); if (dd > best) { best = dd; cn = c; } }
            e.fe += kFe * (expo[cn] - e.fe);                                       // cresce sulle pianure, muore su montagne e mare
            const double U = e.Ug * 0.5 * (1.0 - std::cos(2.0 * M_PI * e.age / e.T)) * e.fe;
            e.U = (float)U;
            for (int c = 0; c < kCells; ++c) u[c] += (float)(U * std::exp((dot(P[c], e.p) - 1.0) * inv2));   // gaussiana sull'angolo
            ++i;
        }

        // ---- turbolenza: rumore lento per cella (due poli), varianza unitaria ----
        const double a = 1.0 - std::exp(-2.0 * M_PI * w.turbRate * dt), r = 1.0 - a;
        const double var = a * a * a * a * (1.0 + r * r) / std::pow(1.0 - r * r, 3.0) / 3.0;   // rumore uniforme σ² = 1/3
        const float tn = (float)(1.0 / std::sqrt(std::max(1e-12, var)));

        const float gm = std::max(w.level, w.gustMax);
        constexpr float kTrim = 0.25f;                                             // −12 dB: equilibrio con il terreno (ascolto 30/11)
        const float norm = kTrim * 0.7071f / (float)std::sqrt(std::max(4.0, e2));
        for (int c = 0; c < kCells; ++c) {
            t1[c] += (float)a * (white(c) - t1[c]);
            t2[c] += (float)a * (t1[c] - t2[c]);
            const float tz = std::clamp(t2[c] * tn, -3.f, 3.f);
            const float uc = std::min(1.5f, u[c]), uu = std::min(1.f, uc);
            float lvl = expo[c] * (w.level + (gm - w.level) * uu * uu * uu);       // livello ∝ u³ (K6)
            lvl *= std::max(0.f, 1.f + 0.5f * w.turb * tz);
            const float target = (mask && mask[c] <= 0.f) ? 0.f : lvl * gain * norm;
            if (target < 1e-7f && gPrev[c] < 1e-7f) { gPrev[c] = 0.f; continue; }

            // centro spettrale: colore del luogo + W: Colour + 1 ottava per u = 1 (Strouhal) + un filo di turbolenza
            const double fc0 = std::clamp(std::exp2((double)lfc[c] + w.colour + uc + 0.1 * w.turb * tz), 30.0, 0.35 * fs);
            const double Q = std::exp((double)lQ[c]);
            double b0[kB], a1[kB], a2[kB], bn[kB];
            for (int b = 0; b < kB; ++b) {
                const double o = 0.75 * (b - 1);
                const double f = std::min(fc0 * std::exp2(o), 0.45 * fs);
                const double w0 = 2.0 * M_PI * f / fs, sw = std::sin(w0), cw = std::cos(w0);
                const double al = sw / (2.0 * Q), a0 = 1.0 + al;
                b0[b] = al / a0; a1[b] = -2.0 * cw / a0; a2[b] = (1.0 - al) / a0;
                bn[b] = b0[b] / (0.57735 * std::sqrt(M_PI * (f / Q) / fs)) * std::exp(-o * o / 2.0) * std::exp2(-o * 0.5);
            }
            if (!on[c]) { std::memset(xc[c], 0, sizeof(float) * n); on[c] = true; }
            float g = gPrev[c];
            const float dg = (target - g) / n;
            double* S1 = s1[c]; double* S2 = s2[c];
            for (int i = 0; i < n; ++i) {
                const double en = white(c);
                double acc = 0.0;
                for (int b = 0; b < kB; ++b) {                                     // TDF-II, b = [b0, 0, −b0]
                    const double xin = bn[b] * en;
                    const double y = xin + S1[b];
                    S1[b] = -a1[b] * y + S2[b];
                    S2[b] = -xin - a2[b] * y;
                    acc += y;
                }
                g += dg;
                xc[c][i] += (float)acc * g * env[i];
            }
            gPrev[c] = target;
        }
    }

    int numGusts() const { return nEv; }
    // per la GUI: posizione (x, y, z) e intensità U delle raffiche vive
    int gusts(float (*o)[4], int maxN) const
    {
        const int m = std::min(nEv, maxN);
        for (int i = 0; i < m; ++i) { o[i][0] = (float)ev[i].p.x; o[i][1] = (float)ev[i].p.y; o[i][2] = (float)ev[i].p.z; o[i][3] = ev[i].U; }
        return m;
    }

private:
    struct Ev { V3 p, k; double omega = 0, age = 0, T = 1, Ug = 1; float fe = 0.f, U = 0.f; };
    Ev ev[kEv]; int nEv = 0;
    V3 P[kCells];
    float jit[kCells] = {}, expo[kCells] = {}, lfc[kCells] = {}, lQ[kCells] = {};
    float gPrev[kCells] = {}, t1[kCells] = {}, t2[kCells] = {};
    double s1[kCells][kB] = {}, s2[kCells][kB] = {};
    uint32_t rng[kCells] = {}, evRng = 0x5EED1234u;
    bool primed = false;

    float white(int c)
    {
        uint32_t v = rng[c]; v ^= v << 13; v ^= v >> 17; v ^= v << 5; rng[c] = v;
        return (float)((int32_t)v) * (1.f / 2147483648.f);
    }
    double rand01() { evRng ^= evRng << 13; evRng ^= evRng >> 17; evRng ^= evRng << 5; return (evRng >> 8) * (1.0 / 16777216.0); }

    void spawn(const WindSettings& w)
    {
        double sum = 0.0;
        for (int c = 0; c < kCells; ++c) sum += (double)expo[c] * expo[c];
        if (sum <= 1e-9) return;
        double q = rand01() * sum; int c = 0;
        for (; c < kCells - 1; ++c) { q -= (double)expo[c] * expo[c]; if (q <= 0.0) break; }
        Ev& e = ev[nEv++];
        e.p = P[c];
        V3 t = cross(V3 { 0, 0, 1 }, e.p);                                         // direzione zonale (attorno all'asse verticale)
        if (len(t) < 1e-3) t = cross(V3 { 1, 0, 0 }, e.p);
        t = rotateAxis(normalize(t), e.p, w.spread * M_PI * (2.0 * rand01() - 1.0));
        e.k = normalize(cross(e.p, t));                                            // ruotare attorno a k sposta p lungo t
        e.omega = w.travel * (M_PI / 180.0) * (0.7 + 0.6 * rand01());
        e.T = w.length * std::exp2(2.0 * rand01() - 1.0);                          // T/2 … 2T
        e.Ug = 0.5 + 0.5 * rand01();
        e.age = 0.0; e.fe = expo[c];
    }
};

} // namespace geo
