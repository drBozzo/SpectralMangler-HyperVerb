// Diagnostica dei burst di rumore: 60 s di drone su tutto il pianeta, rumore al minimo, evoluzione veloce.
// Per ogni cella e chunk: energia e quota d'alta frequenza HF = Σ(Δx)² / Σx² (rumore bianco ≈ 2, toni bassi ≈ 0).
// Un "burst" = energia > media lenta della cella + 12 dB e HF > 0,5. Scrive tools/probe_W.wav.
#include <cstdio>
#include <thread>
#include <chrono>
#include <vector>
#include "Engine.h"
using namespace geo;

int main()
{
    Engine* e = new Engine();
    e->prepare(48000.0);
    e->setParam(kDrone, 1.f); e->setParam(kAttack, 5.f);
    e->setParam(kWindLevel, 0.f); e->setParam(kMix, 0.f); e->setParam(kWind, 0.f);
    e->setParam(kRuleStrength, 1.f); e->setParam(kDrift, 1.f); e->setParam(kEvoSpeed, 10.f);
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    static float bb[kNumSH][kChunk]; float* oo[kNumSH];
    for (int a = 0; a < kNumSH; ++a) oo[a] = bb[a];
    const int nb = 60 * 48000 / kChunk;
    std::vector<float> w; w.reserve((size_t)nb * kChunk);
    double slow[kCells]; bool init = false; int perSec[61] = {};
    int nEv = 0, byKind[4] = {};   // 0 tonale continua, 1 pulse, 2 vento, 3 mare/silente
    for (int b = 0; b < nb; ++b) {
        e->updateClock(kChunk, false, 0.0);
        e->render(oo, 0, kChunk);
        for (int i = 0; i < kChunk; ++i) w.push_back(bb[0][i]);
        const CellData& d = e->debugData();
        const double t = b * (double)kChunk / 48000.0;
        if (!init) { for (int c = 0; c < kCells; ++c) slow[c] = 10 * std::log10(e->dbgE[c] + 1e-24); init = true; }
        for (int c = 0; c < kCells; ++c) {
            const double db = 10 * std::log10(e->dbgE[c] + 1e-24);
            if (t > 3.0 && db > slow[c] + 12 && db > -80 && e->dbgHF[c] > 0.5) {
                const int kind = d.windAbs[c] ? 2 : d.pulse[c] ? 1 : d.gainRaw[c] < 1e-4f ? 3 : 0;
                ++byKind[kind]; ++perSec[(int)t];
                if (nEv++ < 25 || (perSec[(int)t] == 1 && nEv < 200))
                    std::printf("t=%6.2f cella %2d  %+5.1f dB su media  HF %.2f  tipo %d tile %d wind %d pulse %d peak %.2f gain %.3f nPart %d\n",
                                t, c, db - slow[c], e->dbgHF[c], d.type[c], d.tile[c], (int)d.windAbs[c], (int)d.pulse[c], d.peak[c], d.gainRaw[c], d.nPart[c]);
            }
            slow[c] += (db > slow[c] ? 0.002 : 0.02) * (db - slow[c]);   // media lenta, sale piano
        }
    }
    std::printf("burst per secondo:"); for (int k = 3; k < 60; ++k) std::printf(" %d", perSec[k]); std::printf("\n");
    std::printf("burst: %d  (tonali %d, pulse %d, vento %d, mare %d)\n", nEv, byKind[0], byKind[1], byKind[2], byKind[3]);
    // finestre di 50 ms sul canale W con HF alto
    int hot = 0;
    for (size_t s0 = 3 * 48000; s0 + 2400 <= w.size(); s0 += 2400) {
        double e2 = 0, d2 = 0;
        for (int i = 1; i < 2400; ++i) { e2 += (double)w[s0 + i] * w[s0 + i]; const double dd = w[s0 + i] - w[s0 + i - 1]; d2 += dd * dd; }
        const double hf = d2 / std::max(1e-30, e2);
        if (hf > 0.3 && hot++ < 15) std::printf("W  t=%6.2f  HF %.2f  rms %.1f dB\n", s0 / 48000.0, hf, 10 * std::log10(e2 / 2400 + 1e-24));
    }
    std::printf("finestre W rumorose: %d\n", hot);
    FILE* f = std::fopen("tools/probe_W.wav", "wb");
    if (f) {
        float pk = 1e-9f; for (float v : w) pk = std::max(pk, std::fabs(v));
        const uint32_t n = (uint32_t)w.size(), data = n * 2, riff = 36 + data, sr = 48000, br = 96000, fsz = 16;
        const uint16_t fmt = 1, ch = 1, ba = 2, bits = 16;
        std::fwrite("RIFF", 1, 4, f); std::fwrite(&riff, 4, 1, f); std::fwrite("WAVEfmt ", 1, 8, f); std::fwrite(&fsz, 4, 1, f);
        std::fwrite(&fmt, 2, 1, f); std::fwrite(&ch, 2, 1, f); std::fwrite(&sr, 4, 1, f); std::fwrite(&br, 4, 1, f);
        std::fwrite(&ba, 2, 1, f); std::fwrite(&bits, 2, 1, f); std::fwrite("data", 1, 4, f); std::fwrite(&data, 4, 1, f);
        for (float v : w) { const int16_t q = (int16_t)std::lround(std::clamp(v * 0.9f / pk, -1.f, 1.f) * 32767.f); std::fwrite(&q, 2, 1, f); }
        std::fclose(f);
    }
    delete e;
}
