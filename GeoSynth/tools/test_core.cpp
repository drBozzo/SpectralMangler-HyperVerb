// Test del nucleo (senza DPF): griglia, armoniche sferiche, terreno.
// Compila ed esegui dalla cartella GeoSynth:
//   c++ -std=c++17 -O2 -pthread -Iplugins/GeoSynth tools/test_core.cpp -o /tmp/geotest && /tmp/geotest
#include <cstdio>
#include <chrono>
#include <vector>
#include "Grid.h"
#include "Ambi.h"
#include "Terrain.h"
#include "Engine.h"

using namespace geo;

int main()
{
    int fails = 0;
    auto check = [&](bool ok, const char* what) { std::printf("[%s] %s\n", ok ? "OK  " : "FAIL", what); if (!ok) ++fails; };

    Grid g;
    check(g.build(), "griglia: 92 celle");
    const V3 c0 = g.centre[0];
    std::printf("      cella 0 = (%.6f, %.6f, %.6f)\n", c0.x, c0.y, c0.z);
    check(c0.x > 0.999999, "cella 0 sul frontale");

    int n5 = 0, n6 = 0, other = 0;
    for (int c = 0; c < kCells; ++c) { if (g.nNeigh[c] == 5) ++n5; else if (g.nNeigh[c] == 6) ++n6; else ++other; }
    std::printf("      vicine: %d pentagoni, %d esagoni, %d anomale\n", n5, n6, other);
    check(n5 == 12 && n6 == 80 && other == 0, "adiacenza 12×5 + 80×6");
    check(g.nNeigh[0] == 6, "cella 0 è un esagono");

    float y[kNumSH];
    shSN3D(1, 0, 0, y);
    check(std::fabs(y[0] - 1) < 1e-6 && std::fabs(y[3] - 1) < 1e-6 && std::fabs(y[1]) < 1e-6 && std::fabs(y[2]) < 1e-6,
          "SH frontale: W=1, X=1, Y=0, Z=0");
    shSN3D(0, 1, 0, y);
    check(std::fabs(y[1] - 1) < 1e-6, "SH sinistra: Y=+1 (azimuth positivo a sinistra)");
    shSN3D(0, 0, 1, y);
    check(std::fabs(y[2] - 1) < 1e-6, "SH alto: Z=+1");
    // SN3D: per ogni ordine n, Σ_m Y² = 1 in qualunque direzione
    shSN3D(0.3, -0.5, std::sqrt(1 - 0.34), y);
    bool sn3d = true;
    for (int n = 0; n <= kOrder; ++n) {
        double s = 0; for (int m = -n; m <= n; ++m) s += (double)y[n * n + n + m] * y[n * n + n + m];
        if (std::fabs(s - 1.0) > 1e-5) sn3d = false;
    }
    check(sn3d, "SN3D: somma per ordine = 1");

    Terrain t; t.init(g);
    TerrainSettings s;
    static CellData d;
    const auto t0 = std::chrono::steady_clock::now();
    t.compute(s, d);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    std::printf("      terreno: %.1f ms, celle attive %d/92, norm %.3f\n", ms, d.active, d.norm);
    check(d.active > 0 && d.active <= kCells, "terreno: celle attive");
    float pmin = 1, pmax = 0;
    bool order = true;
    for (int c = 0; c < kCells; ++c) {
        pmin = std::min(pmin, d.peak[c]); pmax = std::max(pmax, d.peak[c]);
        if (d.valley[c] > d.peak[c]) order = false;
    }
    std::printf("      picchi per cella: min %.3f, max %.3f\n", pmin, pmax);
    check(order && pmax <= 1.f && pmin >= 0.f, "picco >= valle, range 0..1");
    std::printf("      Scale  Sea   attive  regioni  max-reg   Canyon Pian Coll Mont Vett\n");
    for (float scale : { 0.5f, 1.f, 2.f })
        for (float sea : { 0.f, 0.35f, 0.6f }) {
            TerrainSettings s2 = s; s2.scale = scale; s2.sea = sea;
            static CellData d3; t.compute(s2, d3);
            int cnt[kNumTypes] = {}, maxReg = 0;
            for (int c = 0; c < kCells; ++c) { ++cnt[d3.type[c]]; maxReg = std::max(maxReg, d3.regionSize[c]); }
            std::printf("      %5.2f  %4.2f  %5d  %7d  %7d   %6d %4d %4d %4d %4d\n", scale, sea, d3.active,
                        d3.numRegions, maxReg, cnt[0], cnt[1], cnt[2], cnt[3], cnt[4]);
        }
    bool regOk = true;
    for (int c = 0; c < kCells; ++c)
        for (int k = 0; k < g.nNeigh[c]; ++k) {
            const int v = g.neigh[c][k];
            if (d.type[v] == d.type[c] && d.region[v] != d.region[c]) regOk = false;
        }
    check(regOk, "regioni: vicine dello stesso tipo nella stessa regione");

    static CellData d2;
    t.compute(s, d2);
    bool same = true;
    for (int c = 0; c < kCells; ++c) if (d.gainRaw[c] != d2.gainRaw[c]) same = false;
    check(same, "riproducibilità: stesso seed -> stesso terreno");

    // picchi -> parziali, in modalità armonica e inarmonica
    for (int mode = 0; mode < 2; ++mode) {
        TerrainSettings s3 = s; s3.inharmonic = mode == 1;
        static CellData dp; t.compute(s3, dp);
        int pmin = 99, pmax = 0, fallback = 0, windCells = 0; double psum = 0, nsum = 0;
        float wfMin = 1e9f, wfMax = 0.f;
        bool sane = true;
        for (int c = 0; c < kCells; ++c) {
            pmin = std::min(pmin, dp.nPeaks[c]); pmax = std::max(pmax, dp.nPeaks[c]);
            psum += dp.nPeaks[c]; nsum += dp.nPart[c];
            if (dp.nPeaks[c] == 0) ++fallback;
            double en = 0; float prev = 0.f;
            const int k0 = dp.windAbs[c] ? kWindSlot0 : 0, k1 = dp.windAbs[c] ? kMaxPartials : kWindSlot0;
            for (int k = 0; k < kMaxPartials; ++k) {
                if (dp.amp[c][k] <= 0.f) continue;
                if (k < k0 || k >= k1) sane = false;                 // slot giusti: parziali 0..26, vento 27..31
                if (!(dp.ratio[c][k] >= 0.999f) || !std::isfinite(dp.ratio[c][k])) sane = false;
                if (dp.ratio[c][k] < prev) sane = false;
                prev = dp.ratio[c][k];
                en += (double)dp.amp[c][k] * dp.amp[c][k];
            }
            if (dp.nPart[c] < 1 || en > 1.0 + 1e-3) sane = false;   // energia ≤ 1 (celle con picchi deboli: < 1)
            if (dp.windAbs[c]) { ++windCells; wfMin = std::min(wfMin, dp.windFc[c]); wfMax = std::max(wfMax, dp.windFc[c]); }
        }
        std::printf("      %s: picchi/cella min %d, media %.1f, max %d; celle senza picchi %d; parziali/cella media %.1f\n",
                    mode ? "inarmonica" : "armonica  ", pmin, psum / kCells, pmax, fallback, nsum / kCells);
        if (windCells) std::printf("      pianure ventose: %d celle, centro del vento %.0f–%.0f Hz\n", windCells, wfMin, wfMax);
        std::printf("      cella 0 (%s): ", kTypeNames[dp.type[0]]);
        for (int k = 0, shown = 0; k < kMaxPartials && shown < 8; ++k)
            if (dp.amp[0][k] > 0.f) { std::printf("%.2f(%.2f) ", dp.ratio[0][k], dp.amp[0][k]); ++shown; }
        std::printf("\n");
        check(sane, mode ? "parziali inarmoniche: rapporti ≥ 1, crescenti, energia ≤ 1" : "parziali armoniche: rapporti ≥ 1, crescenti, energia ≤ 1");

        // mappa delle celle in CSV per identificarle (dalla cartella GeoSynth)
        FILE* f = std::fopen(mode ? "tools/cells_inharmonic.csv" : "tools/cells_harmonic.csv", "w");
        if (f) {
            std::fprintf(f, "cell,az_deg,el_deg,type,peak,valley,rough,volume,region,region_size,n_peaks,n_part,ratios_or_wind_hz\n");
            for (int c = 0; c < kCells; ++c) {
                const V3 p = g.centre[c];
                std::fprintf(f, "%d,%.1f,%.1f,%s,%.3f,%.3f,%.3f,%.3f,%d,%d,%d,%d,", c,
                             std::atan2(p.y, p.x) * 180 / M_PI, std::asin(std::clamp(p.z, -1.0, 1.0)) * 180 / M_PI,
                             kTypeNames[dp.type[c]], dp.peak[c], dp.valley[c], dp.roughN[c], dp.gainRaw[c],
                             dp.region[c], dp.regionSize[c], dp.nPeaks[c], dp.nPart[c]);
                for (int k = 0, w = 0; k < kMaxPartials; ++k)
                    if (dp.amp[c][k] > 0.f) std::fprintf(f, "%s%.3f", w++ ? " " : "", dp.ratio[c][k]);
                std::fprintf(f, "\n");
            }
            std::fclose(f);
        }
    }

    // evoluzione: tau = 0 vs 30 s vs 120 s; riproducibilità a parità di tau; costo con le placche
    {
        TerrainSettings se = s;
        static CellData e0, e1, e2, e3;
        se.tau = 0.0;   t.compute(se, e0);
        se.tau = 30.0;
        const auto te = std::chrono::steady_clock::now();
        t.compute(se, e1);
        const double msE = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - te).count();
        t.compute(se, e3);
        se.tau = 120.0; t.compute(se, e2);
        auto diff = [](const CellData& a, const CellData& b) {
            double sum = 0; int typeChg = 0;
            for (int c = 0; c < kCells; ++c) { sum += std::fabs(a.peak[c] - b.peak[c]); if (a.type[c] != b.type[c]) ++typeChg; }
            return std::pair<double, int>(sum / kCells, typeChg);
        };
        const auto d01 = diff(e0, e1), d02 = diff(e0, e2);
        std::printf("      evoluzione: calcolo %.1f ms; tau 30 s -> |Δpicco| %.3f, tipi cambiati %d; tau 120 s -> %.3f, %d\n",
                    msE, d01.first, d01.second, d02.first, d02.second);
        bool same = true;
        for (int c = 0; c < kCells; ++c) if (e1.peak[c] != e3.peak[c] || e1.nPart[c] != e3.nPart[c]) same = false;
        check(same, "evoluzione: stesso tau -> stesso terreno");
        check(d01.first > 0.0 && d02.first > 0.0, "evoluzione: il terreno cambia con tau");
    }

    // wavetable ad anello ed eccitatore
    {
        TerrainSettings sw = s;
        static CellData dw;
        int nWt = 0; double rmsMin = 9, rmsMax = 0; bool finite = true;
        sw.exciter = 2; sw.pulseProb = 0.5f;
        t.compute(sw, dw);
        int nPulse = 0;
        for (int c = 0; c < kCells; ++c) {
            if (dw.pulse[c]) ++nPulse;
            if (!dw.hasWt[c]) continue;
            ++nWt;
            for (int L = 0; L < kWtLevels; ++L) for (int i = 0; i < kWtN; ++i) if (!std::isfinite(dw.wt[c][L][i])) finite = false;
            double e = 0; for (int i = 0; i < kWtN; ++i) e += (double)dw.wt[c][0][i] * dw.wt[c][0][i];
            const double r = std::sqrt(e / kWtN);
            rmsMin = std::min(rmsMin, r); rmsMax = std::max(rmsMax, r);
        }
        std::printf("      wavetable: %d celle, RMS livello 0 %.3f–%.3f; Random 50%%: %d celle impulsive su 92\n", nWt, rmsMin, rmsMax, nPulse);
        check(finite && nWt > 0 && std::fabs(rmsMin - 0.7071) < 0.02 && std::fabs(rmsMax - 0.7071) < 0.02,
              "wavetable ad anello: finite, RMS 0,707");
        // coerenza per regione: in Random tutte le celle di una regione hanno lo stesso eccitatore
        bool coherent = true;
        for (int c = 0; c < kCells; ++c) for (int k = 0; k < g.nNeigh[c]; ++k) {
            const int v = g.neigh[c][k];
            if (dw.region[v] == dw.region[c] && dw.pulse[v] != dw.pulse[c]) coherent = false;
        }
        check(coherent, "eccitatore Random: coerente per regione");
    }

    // strato di regole: con Rule Strength 1 il terreno segue le tile; Coherence alta -> meno regioni, più grandi
    {
        static CellData dr;
        TerrainSettings sr = s; sr.ruleStrength = 1.f; t.compute(sr, dr);
        int match = 0; for (int c = 0; c < kCells; ++c) if (dr.type[c] == dr.tile[c]) ++match;
        TerrainSettings sa = s; sa.coherence = 0.f; t.compute(sa, dr); const int regLo = dr.numRegions;
        TerrainSettings sb = s; sb.coherence = 1.f; t.compute(sb, dr); const int regHi = dr.numRegions;
        std::printf("      regole: tipo finale = tile in %d/92 celle (Rule Strength 1); regioni Coherence 0 -> 1: %d -> %d\n", match, regLo, regHi);
        check(match >= 60 && regHi < regLo, "strato di regole: il terreno segue le tile, la coerenza ingrandisce le regioni");
    }

    // evoluzione delle tile (automa): con il tempo i tipi cambiano, ma non tutti e non di colpo; deterministico
    {
        static CellData d0, d1, d2;
        TerrainSettings se = s; se.ruleStrength = 1.f; se.erosion = 0.6f; se.tectonics = 0.6f; se.drift = 0.3f;
        se.tau = 0.0;   t.compute(se, d0);
        se.tau = 200.0; t.compute(se, d1);
        se.tau = 200.0; t.compute(se, d2);
        int ch = 0, rep = 0; for (int c = 0; c < kCells; ++c) { ch += d0.tile[c] != d1.tile[c]; rep += d1.tile[c] == d2.tile[c]; }
        std::printf("      automa tile: %d/92 celle cambiate tra tau 0 e 200, ripetibile %d/92\n", ch, rep);
        check(ch > 10 && ch < 92 && rep == 92, "evoluzione delle tile: cambia nel tempo, parziale, deterministica");
    }

    // Region Fusion: ogni cella tiene le proprie parziali e aggiunge quelle comuni della regione
    {
        static CellData d0, d1;
        TerrainSettings s0 = s; s0.fusion = 0.f; t.compute(s0, d0);
        TerrainSettings s1 = s; s1.fusion = 1.f; t.compute(s1, d1);
        auto cosSim = [](const CellData& dd, int c, int v) {
            double ab = 0, aa = 0, bb = 0;
            for (int q = 0; q < kWindSlot0; ++q) { ab += dd.amp[c][q] * dd.amp[v][q]; aa += dd.amp[c][q] * dd.amp[c][q]; bb += dd.amp[v][q] * dd.amp[v][q]; }
            return (aa > 0 && bb > 0) ? ab / std::sqrt(aa * bb) : 0.0;
        };
        double c0 = 0, c1 = 0, n0 = 0, n1 = 0; int pairs = 0, cells = 0, isoChanged = 0; bool ownKept = true;
        for (int c = 0; c < kCells; ++c) {
            if (d1.windAbs[c]) continue;
            ++cells;
            for (int k = 0; k < kWindSlot0; ++k) {
                if (d0.amp[c][k] > 0) n0 += 1;
                if (d1.amp[c][k] > 0) n1 += 1;
                if (d0.amp[c][k] > 0 && d1.amp[c][k] <= 0) ownKept = false;
                if (d1.regionSize[c] == 1 && std::fabs(d1.amp[c][k] - d0.amp[c][k]) > 1e-5f) { ++isoChanged; break; }
            }
            for (int k = 0; k < g.nNeigh[c]; ++k) {
                const int v = g.neigh[c][k];
                if (v < c || d1.windAbs[v] || d1.region[v] != d1.region[c]) continue;
                c0 += cosSim(d0, c, v); c1 += cosSim(d1, c, v); ++pairs;
            }
        }
        if (pairs) { c0 /= pairs; c1 /= pairs; }
        std::printf("      fusion: somiglianza tra vicine %.2f -> %.2f; parziali/cella %.1f -> %.1f; proprie conservate %s; isolate modificate %d\n",
                    c0, c1, n0 / std::max(1, cells), n1 / std::max(1, cells), ownKept ? "sì" : "no", isoChanged);
        check(c1 > c0 + 0.15 && ownKept && isoChanged == 0, "Region Fusion: parziali comuni aggiunte, proprie conservate, isolate invariate");
    }

    // Pulse: le celle impulsive devono suonare (energia confrontabile con Continuous)
    {
        // scrive il canale W (omni) in un WAV mono 16 bit, per ascoltare fuori dal DAW
        auto writeWav = [](const char* path, const std::vector<float>& x, int sr) {
            FILE* f = std::fopen(path, "wb");
            if (!f) return;
            float pk = 1e-9f; for (float v : x) pk = std::max(pk, std::fabs(v));
            const float g = 0.9f / pk;                                   // normalizzato a −1 dBFS
            const uint32_t n = (uint32_t)x.size(), data = n * 2, riff = 36 + data, sr32 = (uint32_t)sr, br = sr32 * 2;
            const uint16_t fmt = 1, ch = 1, ba = 2, bits = 16; const uint32_t fsz = 16;
            std::fwrite("RIFF", 1, 4, f); std::fwrite(&riff, 4, 1, f); std::fwrite("WAVEfmt ", 1, 8, f);
            std::fwrite(&fsz, 4, 1, f); std::fwrite(&fmt, 2, 1, f); std::fwrite(&ch, 2, 1, f); std::fwrite(&sr32, 4, 1, f);
            std::fwrite(&br, 4, 1, f); std::fwrite(&ba, 2, 1, f); std::fwrite(&bits, 2, 1, f);
            std::fwrite("data", 1, 4, f); std::fwrite(&data, 4, 1, f);
            for (float v : x) { const int16_t s = (int16_t)std::lround(std::clamp(v * g, -1.f, 1.f) * 32767.f); std::fwrite(&s, 2, 1, f); }
            std::fclose(f);
            std::printf("      scritto %s (%.1f s, picco originale %.4f)\n", path, n / (double)sr, pk);
        };
        double envMaxDb = 0, envMinDb = 0;
        auto runRms = [&](float exciter) {
            Engine* e = new Engine();
            e->prepare(48000.0);
            e->setParam(kDrone, 1.f); e->setParam(kAttack, 1.f); e->setParam(kMorph, 0.05f);
            e->setParam(kWindLevel, 0.f); e->setParam(kMix, 0.f);   // solo celle tonali
            e->setParam(kExciter, exciter);
            e->setParam(kListen, 2.f); e->setParam(kFocus, 0.f);   // una sola cella (frontale): l'inviluppo dei colpi è leggibile
            e->setParam(kPulseRate, 2.f);
            std::this_thread::sleep_for(std::chrono::milliseconds(200));   // il worker ricalcola il terreno
            static float bb[kNumSH][kChunk]; float* oo[kNumSH];
            for (int a = 0; a < kNumSH; ++a) oo[a] = bb[a];
            double sum = 0; long cnt = 0;
            std::vector<float> w;
            for (int b = 0; b < 4 * 48000 / kChunk; ++b) {                  // 4 s
                e->render(oo, 0, kChunk);
                for (int i = 0; i < kChunk; ++i) w.push_back(bb[0][i]);
                if (b > 100) for (int i = 0; i < kChunk; ++i) { sum += (double)bb[0][i] * bb[0][i]; ++cnt; }
            }
            delete e;
            writeWav(exciter > 0.5f ? "tools/pulse_W.wav" : "tools/continuous_W.wav", w, 48000);
            // inviluppo a finestre di 50 ms (dopo 1 s): un segnale impulsivo deve avere massimi e minimi molto distanti
            const int win = 2400; double mx = 0, mn = 1e9;
            for (size_t s0 = 48000; s0 + win <= w.size(); s0 += win) {
                double e2 = 0; for (int i = 0; i < win; ++i) e2 += (double)w[s0 + i] * w[s0 + i];
                const double r = std::sqrt(e2 / win) + 1e-12;
                mx = std::max(mx, r); mn = std::min(mn, r);
            }
            envMaxDb = 20 * std::log10(mx); envMinDb = 20 * std::log10(mn);
            return std::sqrt(sum / std::max(1L, cnt));
        };
        const double rc = runRms(0.f);
        const double cRange = envMaxDb - envMinDb;
        const double rp = runRms(1.f);
        const double pRange = envMaxDb - envMinDb;
        std::printf("      eccitatore: W rms Continuous %.4f, Pulse %.4f (%.1f dB); escursione inviluppo 50 ms: Continuous %.1f dB, Pulse %.1f dB\n",
                    rc, rp, 20 * std::log10(rp / std::max(1e-12, rc)), cRange, pRange);
        check(rp > rc * 0.01, "Pulse: le celle impulsive suonano (entro 40 dB da Continuous)");
        check(pRange > cRange + 15.0, "Pulse (cella 0): inviluppo impulsivo, colpi e decadimenti, non un suono sostenuto");
    }

    // risonatore morfologico (SPEC §5.4): modi della superficie per cella
    {
        Terrain tm; tm.init(g);
        TerrainSettings sm; sm.morphology = 1.f; sm.inharmonic = true;
        CellData* dm = new CellData();
        const auto m0 = std::chrono::steady_clock::now();
        tm.compute(sm, *dm);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - m0).count();
        int valid = 0; bool ok = true; double dist = 0.0; int np = 0;
        for (int c = 0; c < kCells; ++c) {
            if (!tm.modValid[c] || tm.modCount[c] < 8) continue;
            ++valid;
            for (int j = 0; j < tm.modCount[c]; ++j) {
                ok = ok && std::isfinite(tm.modR[c][j]) && std::isfinite(tm.modA[c][j]) && tm.modR[c][j] >= 0.999f;
                if (j) ok = ok && tm.modR[c][j] >= tm.modR[c][j - 1] - 1e-4f;
            }
        }
        for (int c = 0; c < kCells; ++c) for (int v = c + 1; v < kCells; ++v) {
            if (tm.modCount[c] < 8 || tm.modCount[v] < 8 || dm->windAbs[c] || dm->windAbs[v]) continue;
            double s2 = 0; for (int j = 1; j < 8; ++j) { const double x = std::log2(tm.modR[c][j] / tm.modR[v][j]); s2 += x * x; }
            dist += std::sqrt(s2 / 7.0); ++np;
        }
        std::printf("      morfologia: %d celle con modi, calcolo completo %.1f ms, distanza media dei rapporti %.3f ottave (falliti %d, non positivi %d)\n      cella 0:",
                    valid, ms, np ? dist / np : 0.0, tm.modFail, tm.modNonPos);
        for (int j = 0; j < std::min(8, tm.modCount[0]); ++j) std::printf(" %.2f(%.2f)", tm.modR[0][j], tm.modA[0][j]);
        std::printf("\n");
        if (!ok) for (int c = 0; c < kCells && ok == false; ++c) {
            if (tm.modCount[c] < 8) continue;
            bool bad = false;
            for (int j = 0; j < tm.modCount[c]; ++j) bad = bad || !std::isfinite(tm.modR[c][j]) || !std::isfinite(tm.modA[c][j]) || tm.modR[c][j] < 0.999f || (j && tm.modR[c][j] < tm.modR[c][j - 1] - 1e-4f);
            if (bad) {
                std::printf("      cella %d non valida:", c);
                for (int j = 0; j < tm.modCount[c]; ++j) std::printf(" %.3g(%.3g)", tm.modR[c][j], tm.modA[c][j]);
                std::printf("\n");
                break;
            }
        }
        check(valid >= 80 && ok, "morfologia: modi finiti, rapporti ≥ 1 e crescenti");
        check(np > 0 && dist / np > 0.02, "morfologia: celle diverse hanno modi diversi");
        delete dm;
    }

    // droni distinti (SPEC §5.3): spettro del drone (W) di celle continue diverse, profili in terzi d'ottava 63 Hz–8 kHz,
    // correlazione media tra celle (1 = tutte uguali). Con la sorgente piatta la personalità viene dai risonatori.
    {
        auto droneCorr = [&](float bow, int& nUsed, double& peakOut) {
            Engine* e = new Engine();
            e->prepare(48000.0);
            e->setParam(kDrone, 1.f); e->setParam(kAttack, 1.f); e->setParam(kMorph, 0.05f); e->setParam(kDroneHz, 110.f);
            e->setParam(kWindLevel, 0.f); e->setParam(kMix, 0.f);
            e->setParam(kExciter, 0.f); e->setParam(kBow, bow);
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
            static float bb[kNumSH][kChunk]; float* oo[kNumSH];
            for (int a = 0; a < kNumSH; ++a) oo[a] = bb[a];
            e->render(oo, 0, kChunk);
            const CellData& d = e->debugData();
            int cells[8]; int nc = 0;
            for (int c = 0; c < kCells && nc < 8; ++c) if (d.hasWt[c] && !d.pulse[c] && !d.windAbs[c] && d.gainRaw[c] > 0.05f) cells[nc++] = c;
            constexpr int N = 4096, NB = 20;
            std::vector<std::vector<double>> prof;
            peakOut = 0.0;
            for (int q = 0; q < nc; ++q) {
                e->setParam(kListen, 2.f); e->setParam(kFocus, (float)cells[q]);
                std::vector<float> w;
                for (int b = 0; b < 48000 / kChunk + N / kChunk; ++b) {        // 1 s di assestamento + N campioni
                    e->render(oo, 0, kChunk);
                    if (b >= 48000 / kChunk) for (int i = 0; i < kChunk; ++i) { w.push_back(bb[0][i]); peakOut = std::max(peakOut, (double)std::fabs(bb[0][i])); }
                }
                std::vector<double> band(NB, 1e-20);
                for (int k = 1; k < N / 2; ++k) {
                    const double f = k * 48000.0 / N;
                    const int bi = (int)std::floor(3.0 * std::log2(f / 63.0) + 0.5);
                    if (bi < 0 || bi >= NB) continue;
                    double re = 0, im = 0;
                    for (int i = 0; i < N; ++i) {
                        const double hw = 0.5 - 0.5 * std::cos(2.0 * M_PI * i / (N - 1));
                        re += w[i] * hw * std::cos(2.0 * M_PI * k * i / N); im -= w[i] * hw * std::sin(2.0 * M_PI * k * i / N);
                    }
                    band[bi] += re * re + im * im;
                }
                for (double& v : band) v = 10.0 * std::log10(v);
                prof.push_back(band);
            }
            delete e;
            nUsed = nc;
            double sum = 0; int np = 0;
            for (int a = 0; a < nc; ++a) for (int b = a + 1; b < nc; ++b) {
                double ma = 0, mb = 0;
                for (int i = 0; i < NB; ++i) { ma += prof[a][i]; mb += prof[b][i]; }
                ma /= NB; mb /= NB;
                double sab = 0, saa = 0, sbb = 0;
                for (int i = 0; i < NB; ++i) { const double x = prof[a][i] - ma, y = prof[b][i] - mb; sab += x * y; saa += x * x; sbb += y * y; }
                sum += sab / std::sqrt(std::max(1e-12, saa * sbb)); ++np;
            }
            return np ? sum / np : 1.0;
        };
        int n0, n5, n1; double p0, p5, p1;
        const double c0 = droneCorr(0.f, n0, p0), c5 = droneCorr(0.5f, n5, p5), c1 = droneCorr(1.f, n1, p1);
        std::printf("      droni (%d celle): correlazione media degli spettri  Bow 0 %.2f   Bow 0,5 %.2f   Bow 1 %.2f   (picchi %.3f %.3f %.3f)\n",
                    n5, c0, c5, c1, p0, p5, p1);
        check(n5 >= 3 && std::isfinite(c5) && p0 < 8.0 && p5 < 8.0 && p1 < 8.0, "droni: uscita finita su più celle continue");
        check(c5 < 0.9, "droni: spettri distinti tra montagne (correlazione media < 0,9 a Bow 0,5)");
    }

    // modo note (non drone), Mix 0: il terreno deve suonare con le note MIDI
    {
        Engine* e = new Engine();
        e->prepare(48000.0);
        e->setParam(kMix, 0.f); e->setParam(kAttack, 5.f);
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        static float bb[kNumSH][kChunk]; float* oo[kNumSH];
        for (int a = 0; a < kNumSH; ++a) oo[a] = bb[a];
        for (int b = 0; b < 48000 / 5 / kChunk; ++b) e->render(oo, 0, kChunk);
        e->noteOn(57, 100);
        double sum = 0; long cnt = 0;
        for (int b = 0; b < 2 * 48000 / kChunk; ++b) {
            e->render(oo, 0, kChunk);
            if (b >= 48000 / kChunk) for (int i = 0; i < kChunk; ++i) { sum += (double)bb[0][i] * bb[0][i]; ++cnt; }
        }
        double mg, mw; float ag, aw; e->debugAgc(mg, mw, ag, aw);
        const double rms = std::sqrt(sum / std::max(1L, cnt));
        std::printf("      note (Mix 0): W rms %.4f, terreno N %.3g guadagno %.3g\n", rms, mg, ag);
        check(std::isfinite(rms) && rms > 1e-3, "note: il terreno suona con le note MIDI (Mix 0)");
        delete e;
    }

    // benchmark del motore: 2 s di drone a 48 kHz, tutte le celle
    {
        Engine* e = new Engine();
        e->prepare(48000.0);
        static const char* const modeNames[] = { "Single", "Cluster", "Random", "Ridge", "Isoline", "Region", "Band", "Hemisphere", "Planet" };
        std::printf("      selezione:");
        int selCount[Engine::kNumSel];
        for (int m = 0; m < Engine::kNumSel; ++m) { selCount[m] = e->debugSelect(m); std::printf(" %s %d", modeNames[m], selCount[m]); }
        std::printf("\n");
        check(selCount[Engine::kSelSingle] == 1 && selCount[Engine::kSelCluster] == 7 &&
              selCount[Engine::kSelHemi] >= 40 && selCount[Engine::kSelHemi] <= 52 && selCount[Engine::kSelPlanet] == kCells,
              "selezione: Single 1, Cluster(1 anello) 7, Emisfero ~metà, Pianeta 92");
        e->debugSelect(Engine::kSelPlanet);
        e->setParam(kDrone, 1.f);
        e->setParam(kAttack, 1.f);
        static float buf[kNumSH][kChunk];
        float* outs[kNumSH];
        for (int a = 0; a < kNumSH; ++a) outs[a] = buf[a];
        const int blocks = 2 * 48000 / kChunk;
        double peak = 0.0, sumW = 0.0;
        const auto b0 = std::chrono::steady_clock::now();
        e->setParam(kEvoSpeed, 20.f);   // evoluzione veloce durante il benchmark: verifica glide e stabilità
        e->setParam(kExciter, 2.f);     // Random: metà regioni continue (wavetable), metà impulsive
        for (int b = 0; b < blocks; ++b) {
            e->updateClock(kChunk, false, 0.0);
            e->render(outs, 0, kChunk);
            for (int i = 0; i < kChunk; ++i) { peak = std::max(peak, (double)std::fabs(buf[0][i])); sumW += (double)buf[0][i] * buf[0][i]; }
        }
        const double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - b0).count();
        const double rms = std::sqrt(sumW / (blocks * kChunk));
        std::printf("      motore: %.1f%% di un core (2 s audio in %.3f s), W rms %.3f, picco %.3f, tau finale %.1f s\n",
                    100.0 * sec / 2.0, sec, rms, peak, e->getTau());
        {
            double mg, mw; float ag, aw; e->debugAgc(mg, mw, ag, aw);
            std::printf("      sonorità: terreno N %.3g guadagno %.3g   vento N %.3g guadagno %.3g\n", mg, ag, mw, aw);
        }
        check(std::isfinite(rms) && rms > 1e-4 && peak < 8.0, "motore: uscita finita e udibile, senza esplosioni");
        delete e;
    }

    std::printf("\n%s (%d errori)\n", fails ? "TEST FALLITI" : "TUTTI I TEST OK", fails);
    return fails ? 1 : 0;
}
