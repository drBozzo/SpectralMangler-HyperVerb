// GeoSynth — motore
// Worker thread: terreno -> CellData (triple buffer lock-free).
// Audio thread: 92 voci -> matrice 64×92 -> ACN/SN3D.
// Voce (SPEC §5): banco di risonatori eccitati da rumore. La banda relativa si stringe con l'altezza h:
//   h ≈ 0 -> bande larghe sovrapposte = vento filtrato; h -> 1 -> parziali quasi sinusoidali e chiare.
// Vento: strato separato in parallelo (Wind.h, SPEC §5.2), sommato per cella prima dell'encoding.
//   Le pianure non suonano nel percorso del terreno.
// MIDI: monofonico sul canale 1 (ultima nota), modalità Pianeta o Solo cella.
#pragma once
#include <atomic>
#include <thread>
#include <chrono>
#include <cstring>
#include "Ambi.h"
#include "Grid.h"
#include "Terrain.h"
#include "Params.h"
#include "Wind.h"
#include "Overrides.h"

namespace geo {

constexpr int kChunk = 64;

// istantanea del terreno per la GUI (SPEC §10): scritta dal worker, letta solo dal thread della GUI
struct UiSnap {
    uint8_t type[kCells], tile[kCells];
    bool    pulse[kCells], hasWt[kCells], windAbs[kCells];
    float   peak[kCells], gainRaw[kCells], roughN[kCells];
    int     region[kCells], regionSize[kCells], nPart[kCells], nPeaks[kCells], numRegions;
    float   amp[kCells][kMaxPartials], ratio[kCells][kMaxPartials];
    float   hs[kSamples];                     // altezza completa di ogni campione, 0..1
    uint32_t stamp;
};
constexpr int kUiGusts = 32;

// Triple buffer: il writer non blocca mai il reader e viceversa.
template <class T> class TripleBuffer {
public:
    T& writeBuf() { return buf[back]; }
    void publish() { back = mid.exchange(back | 4) & 3; }           // bit 4 = dato nuovo
    const T& read()
    {
        if (mid.load(std::memory_order_acquire) & 4) front = mid.exchange(front) & 3;
        return buf[front];
    }
private:
    T buf[3] {};
    std::atomic<int> mid { 1 };
    int front = 0, back = 2;
};

class Engine {
public:
    Engine()
    {
        gridOk = grid.build();
        float y[kNumSH];
        for (int c = 0; c < kCells; ++c) {
            shSN3D(grid.centre[c].x, grid.centre[c].y, grid.centre[c].z, y);
            for (int a = 0; a < kNumSH; ++a) Y[a][c] = y[a];
            uint64_t s = 0xC0FFEEull + (uint64_t)c * 7919ull;          // deterministico per cella
            detU[c] = (float)(u01(s) * 2.0 - 1.0);
            rng[c] = (uint32_t)(splitmix64(s) | 1u);
            wtPh[c] = u01(s);              // fase iniziale casuale: celle fuse con lo stesso spettro restano decorrelate
            wtL[c] = -1; wsL[c] = -1;
        }
        for (int i = 0; i < kNumParams; ++i) par[i].store(kDefs[i].def);
        // anelli dalla cella 0 (focus fisso) per la modalità Cluster
        for (int c = 0; c < kCells; ++c) { ring[c] = -1; selLive[c] = selVoice[c] = 1.f; randKey[c] = 0.f; }
        {
            int q[kCells], qh = 0, qt = 0;
            ring[0] = 0; q[qt++] = 0;
            while (qh < qt) {
                const int u = q[qh++];
                for (int k = 0; k < grid.nNeigh[u]; ++k) {
                    const int v = grid.neigh[u][k];
                    if (ring[v] < 0) { ring[v] = ring[u] + 1; q[qt++] = v; }
                }
            }
        }
        std::memset(s1, 0, sizeof(s1)); std::memset(s2, 0, sizeof(s2));
        wind.init(grid);
        terrain.init(grid);
        terrain.compute(settings(), tb.writeBuf());   // primo terreno sincrono: niente silenzio all'avvio
        fillUi(tb.writeBuf());
        tb.publish();
        worker = std::thread([this] { workerLoop(); });
    }

    ~Engine() { running = false; if (worker.joinable()) worker.join(); }

    bool ok() const { return gridOk; }

    void setParam(int i, float v)
    {
        par[i].store(v);
        if (kDefs[i].terrain) dirty.store(true);
    }

    // override per cella (dal thread dello stato del plugin): timbro, eccitatore, mute, solo
    void setOverrides(const CellOverride* ov)
    {
        bool terr = false;
        for (int c = 0; c < kCells; ++c) {
            terr = terr || ovMorph[c].load() != ov[c].morph || ovExc[c].load() != ov[c].exc;
            ovMorph[c].store(ov[c].morph); ovBow[c].store(ov[c].bow); ovBody[c].store(ov[c].body);
            ovDecay[c].store(ov[c].decay); ovExc[c].store(ov[c].exc);
            ovMute[c].store(ov[c].mute); ovSolo[c].store(ov[c].solo);
        }
        if (terr) dirty.store(true);                                  // morfologia ed eccitatore passano dal terreno
    }

    void prepare(double sampleRate) { fs = sampleRate; env = 0.f; nHeld = 0; wind.reset(); ldInit = false; }

    // orologio dell'evoluzione (SPEC §3.3), chiamato una volta per blocco audio
    //   Live    : tau avanza con l'audio × Evo Speed
    //   Project : tau = secondi del transport × Evo Speed (riproducibile, seek istantaneo); fermo = tau fermo
    //   Manual  : tau = Evo Time (da automatizzare)
    void updateClock(int frames, bool playing, double transportSec)
    {
        const int mode = (int)std::lround(par[kEvoMode].load());
        const double sp = par[kEvoSpeed].load();
        if (mode == 0)      tauLocal += sp * frames / fs;
        else if (mode == 1) { if (playing) tauLocal = std::max(0.0, transportSec) * sp; }
        else                tauLocal = par[kEvoTime].load();
        tau.store(tauLocal);
    }
    double getTau() const { return tau.load(); }

    // ---- canale 2: modalità di selezione (SPEC §7.1) ----
    // keymap: nota % 12 -> C Single, C# Cluster, D Random, D# Ridge, E Isoline, F Region, F# Band, G Hemisphere,
    //          G# / A / A# / B Planet
    void modeNoteOn(int note)
    {
        static const int km[12] = { kSelSingle, kSelCluster, kSelRandom, kSelRidge, kSelIso, kSelRegion,
                                    kSelBand, kSelHemi, kSelPlanet, kSelPlanet, kSelPlanet, kSelPlanet };
        curMode = km[note % 12]; modeNote = note;
        rebuildSelection(true, tb.read());
    }
    void modeNoteOff(int note)
    {
        if (par[kModeHold].load() > 0.5f && note == modeNote) { curMode = kSelPlanet; modeNote = -1; rebuildSelection(false, tb.read()); }
    }
    // per i test: imposta una modalità e restituisce quante celle seleziona
    int debugSelect(int mode)
    {
        curMode = mode; rebuildSelection(true, tb.read());
        int n = 0; for (int c = 0; c < kCells; ++c) if (selLive[c] > 0.f) ++n;
        return n;
    }
    enum SelMode { kSelSingle, kSelCluster, kSelRandom, kSelRidge, kSelIso, kSelRegion, kSelBand, kSelHemi, kSelPlanet, kNumSel };

    void noteOn(int note, int velocity)
    {
        // ogni nota del canale 1 suona sulla selezione attiva al suo note-on (snapshot)
        const CellData& d = tb.read();
        rebuildSelection(curMode == kSelRandom, d);
        std::memcpy(selVoice, selLive, sizeof(selVoice));
        // colpo d'attacco: pieno sulle celle impulsive, Strike sulle continue
        const float st = par[kStrike].load();
        for (int c = 0; c < kCells; ++c)
            if (selVoice[c] > 0.f && !d.windAbs[c]) strike[c] = (d.pulse[c] ? 1.f : st) * d.peak[c];
        removeHeld(note);
        if (nHeld < 16) held[nHeld++] = note;
        f0 = mtof(note); vel = velocity / 127.f;
    }
    void noteOff(int note)
    {
        removeHeld(note);
        if (nHeld > 0) f0 = mtof(held[nHeld - 1]);
    }
    void allNotesOff() { nHeld = 0; }

    // scrive n (≤ kChunk) campioni a partire da offset su 64 uscite
    void render(float** out, int offset, int n)
    {
        for (int a = 0; a < kNumSH; ++a) std::memset(out[a] + offset, 0, sizeof(float) * n);
        const CellData& d = tb.read();

        // Smoothness (SPEC §0): i parametri continui non di terreno scivolano verso il valore impostato
        // (τp = 0,2·Smoothness, min 20 ms); quelli di terreno passano dal worker e scivolano nei glide sotto
        const float morph = std::max(0.01f, par[kMorph].load());
        {
            const float kp = 1.f - std::exp(-(float)n / (std::max(0.02f, 0.2f * morph) * (float)fs));
            for (int k = 0; k < kNumParams; ++k) {
                if (!smoothable(k)) continue;
                const float v = par[k].load();
                pS[k] = pInit ? pS[k] + kp * (v - pS[k]) : v;
            }
            pInit = true;
        }
        auto P = [&](int k) { return pS[k]; };
        const bool  drone   = par[kDrone].load() > 0.5f;
        const bool  gate    = drone || nHeld > 0;
        const float freq0   = drone ? P(kDroneHz) : f0;
        // un solo volume (SPEC §0): terreno e vento sono portati alla STESSA ampiezza (AGC lento, sotto), poi
        // P: Mix li bilancia a potenza costante (0,5 = entrambi a 1) e P: Gain (con la velocity) scala il totale
        const float level   = std::pow(10.f, P(kGain) / 20.f) * (drone ? 1.f : vel);
        const float mixA    = P(kMix) * 1.5707963f;
        const float mixGeo  = std::cos(mixA) * 1.4142136f, mixWind = std::sin(mixA) * 1.4142136f;
        const int   listen  = (int)std::lround(par[kListen].load());      // 0 Global, 1 Region, 2 Cell
        const int   focus   = std::clamp((int)std::lround(par[kFocus].load()), 0, kCells - 1);
        const float atk     = 1.f / std::max(1.f, par[kAttack].load() * 0.001f * (float)fs);
        const float rel     = 1.f / std::max(1.f, par[kRelease].load() * 0.001f * (float)fs);
        const float detCt   = P(kDetune);
        const float gamma   = P(kClarity);
        const float bodyG   = P(kBody);
        const float bowG    = P(kBow);                               // SPEC §5.3: incrocio intonato ↔ strofinato
        const double bowSpd = P(kBowSpeed);
        const double pRate  = P(kPulseRate);
        const double pDecayG = std::max(0.01f, P(kPulseDecay));
        const int hardLen   = std::max(2, (int)std::lround(P(kPulseHard) * 0.001 * fs));
        const double fc     = std::min(20000.0, 0.45 * fs);   // anti-aliasing alla fonte

        // Smoothness: costante di tempo delle ampiezze; i rapporti scivolano in metà tempo
        const float kRatioGlide = 1.f - std::exp(-(float)n / (0.5f * morph * (float)fs));
        const float kAmpGlide   = 1.f - std::exp(-(float)n / (morph * (float)fs));

        float envBuf[kChunk];
        for (int i = 0; i < n; ++i) {
            env = gate ? std::min(1.f, env + atk) : std::max(0.f, env - rel);
            envBuf[i] = env;
        }
        if (env <= 0.f && !gate) {
            for (int c = 0; c < kCells; ++c) { gCur[c] = 0.f; meterSm[c] = 0.f; uiMeter[c].store(0.f, std::memory_order_relaxed); }
            uiNGusts.store(0, std::memory_order_relaxed);
            return;
        }

        // selezione: in Drone si segue la selezione corrente (i parametri agiscono dal vivo), altrimenti lo snapshot
        if (drone) rebuildSelection(false, d);
        const float* sel = drone ? selLive : selVoice;
        int nSel = 0;
        for (int c = 0; c < kCells; ++c) if (sel[c] > 0.f && d.gainRaw[c] > 1e-4f) ++nSel;
        const float selNorm = 1.f / std::sqrt((float)std::max(1, nSel));   // 1/√(celle attive selezionate)
        // maschera d'ascolto (SPEC §7.2): Global = selezione MIDI; Region = regione della cella scelta; Cell = cella scelta.
        // Poi mute e solo per cella (SPEC §10.1): se c'è almeno un solo, suonano solo le celle in solo.
        float lm[kCells], ms[kCells];
        {
            bool anySolo = false;
            for (int c = 0; c < kCells; ++c) anySolo = anySolo || ovSolo[c].load(std::memory_order_relaxed);
            for (int c = 0; c < kCells; ++c)
                ms[c] = (ovMute[c].load(std::memory_order_relaxed) || (anySolo && !ovSolo[c].load(std::memory_order_relaxed))) ? 0.f : 1.f;
        }
        {
            int nR = 0;
            if (listen == 1) for (int c = 0; c < kCells; ++c) if (d.region[c] == d.region[focus] && d.gainRaw[c] > 1e-4f) ++nR;
            const float rN = 1.f / std::sqrt((float)std::max(1, nR));
            for (int c = 0; c < kCells; ++c)
                lm[c] = listen == 2 ? (c == focus ? 1.f : 0.f)
                      : listen == 1 ? (d.region[c] == d.region[focus] ? rN : 0.f)
                      : sel[c] * selNorm;
            for (int c = 0; c < kCells; ++c) lm[c] *= ms[c];
        }

        // eventi di Poisson per regione in questo chunk (−1 = nessun colpo, altrimenti campione d'inizio)
        for (int r = 0; r < kCells; ++r) {
            regFire[r] = -1;
            if (r < d.numRegions && uRand() < (float)(pRate * n / fs)) regFire[r] = (int)(uRand() * (n - 1));
        }

        float x[kChunk];
        // primo blocco: gli stati di glide partono dal terreno, non da zero (niente salita di rumore all'avvio)
        const float gA = primed ? kAmpGlide : 1.f, gR = primed ? kRatioGlide : 1.f;
        primed = true;
        for (int c = 0; c < kCells; ++c) on[c] = false;
        for (int c = 0; c < kCells; ++c) {
            // override per cella (SPEC §10.1): offset su Bow e Body, Pulse Decay ± 2 ottave
            const float bowA = std::clamp(bowG + ovBow[c].load(std::memory_order_relaxed), 0.f, 1.f) * 1.5707963f;
            const float bowTon = std::cos(bowA), bowScr = std::sin(bowA);
            const float body = std::clamp(bodyG + ovBody[c].load(std::memory_order_relaxed), 0.f, 1.f);
            const double pDecay = pDecayG * std::exp2(2.0 * ovDecay[c].load(std::memory_order_relaxed));
            // anche altezza e volume della cella seguono il terreno con Morph Time (niente gradini a 10 Hz)
            hSm[c]   += gR * (d.peak[c] - hSm[c]);
            volSm[c] += gA * (d.gainRaw[c] - volSm[c]);
            const float h = hSm[c];                                        // altezza assoluta 0..1 -> chiarezza
            const float vol = volSm[c];                                    // volume (0 = canyon)
            const float raw = vol * lm[c];

            // banda relativa: da 1 ottava circa (h = 0) a 0,2 % (h = 1); curva di chiarezza γ
            const double windy = std::pow(1.0 - h, (double)gamma);        // quota "vento" della cella, 0..1
            const double bwRel = 0.002 + (1.0 - 0.002) * windy;

            wtSm[c] += gA * ((d.hasWt[c] ? 1.f : 0.f) - wtSm[c]);         // presenza della wavetable, con dissolvenza
            // percorso tonale: si spegne sulle pianure (windEx) e scende a kLowFloor per la quota "ventosa" delle celle
            // basse (stesso equilibrio di prima con Wind Level 0,05, ora indipendente dal vento)
            const bool isWind = d.windAbs[c];
            windEx[c]  += gA * ((isWind ? 1.f : 0.f) - windEx[c]);              // glide anche se la cella tace
            pulseSm[c] += gA * ((!isWind && d.pulse[c] ? 1.f : 0.f) - pulseSm[c]);
            windSm[c]  += gA * ((float)windy - windSm[c]);
            const float wE = windEx[c], pE = pulseSm[c];
            constexpr float kLowFloor = 0.05f;
            const float gT = (1.f - wE) * ((1.f - windSm[c]) + windSm[c] * kLowFloor);

            const float target = raw;                                      // volume: dopo, all'uscita (AGC · Mix · Gain)
            dbgE[c] = 0.f; dbgHF[c] = 0.f;
            if (target * gT < 1e-7f && gCur[c] * gTp[c] < 1e-7f) {
                gCur[c] = 0.f; gTp[c] = gT; continue;
            }
            // numero di risonatori adattivo: poche bande larghe in pianura, tutte in vetta
            const int npc = std::max(1, d.nPart[c]);
            const int K = std::clamp((int)std::lround(std::min(8, npc) + (npc - std::min(8, npc)) * h), 1, npc);
            const double fbase = freq0 * std::exp2(detCt * detU[c] / 1200.0);

            // ---- eccitatore (SPEC §5.1) ----
            // continuo: wavetable ad anello (forma della montagna) + un filo di rumore ("respiro") nei risonatori,
            //           più il corpo diretto; impulsivo: impulsi (Poisson ∝ rugosità e folate) nei risonatori;
            // pianura: solo rumore (vento).
            // i cambi d'eccitatore (continuo ↔ impulsivo ↔ vento) non sono interruttori: incrociano in Smoothness
            const bool pulseCell = !isWind && pE > 0.01f;                  // riceve colpi
            const float contAmt = (1.f - wE) * (1.f - pE);                 // quota d'eccitazione continua
            // la wavetable non si spegne di colpo quando la cella perde la tabella: resta congelata e sfuma con wtSm
            const bool useWt = contAmt > 1e-3f && wtSm[c] > 1e-3f && (d.hasWt[c] || wtL[c] >= 0);
            int L = 0;
            if (useWt && d.hasWt[c]) while (L < kWtLevels - 1 && (double)(kWtH >> L) * fbase >= fc) ++L;   // mip-map anti-aliasing
            // anche la forma d'onda scivola: tabella corrente → tabella del terreno (copiata se cambia il livello mip)
            const float* tab = nullptr;
            if (useWt) {
                float* cw = wtCur[c];
                if (d.hasWt[c]) {
                    const float* tt = d.wt[c][L];
                    if (wtL[c] != L) { std::memcpy(cw, tt, sizeof(float) * kWtN); wtL[c] = L; }
                    else for (int q = 0; q < kWtN; ++q) cw[q] += kAmpGlide * (tt[q] - cw[q]);
                }
                tab = cw;
            } else wtL[c] = -1;
            // archetto (SPEC §5.3): tabella del profilo per lo strisciamento, mip-map scelta sulla velocità dell'archetto
            const float* stab = nullptr;
            if (useWt) {
                int Ls = 0;
                while (Ls < kWtLevels - 1 && (double)(kWtH >> Ls) * bowSpd * 1.6 >= fc) ++Ls;   // margine per il jitter
                float* sw = wtScr[c];
                if (d.hasWt[c]) {
                    const float* tt = d.wt[c][Ls];
                    if (wsL[c] != Ls) { std::memcpy(sw, tt, sizeof(float) * kWtN); wsL[c] = Ls; }
                    else for (int q = 0; q < kWtN; ++q) sw[q] += kAmpGlide * (tt[q] - sw[q]);
                }
                if (wsL[c] >= 0) stab = sw;
            } else wsL[c] = -1;
            const double dphi = fbase / fs;
            // BLIT (Stilson & Smith 1996, BIBLIOGRAFIA L1): N armoniche sotto fc, ognuna ad ampiezza 1
            const int blN = std::max(1, (int)(fc / std::max(1.0, fbase)));
            const double blM = 2.0 * blN + 1.0;
            // velocità dell'archetto: fluttua con un rumore lento (≈ 3 Hz), di più dove il terreno è rugoso (L2)
            const float bowJit = 0.1f + 0.6f * d.roughN[c];
            bowLf[c] += 0.03f * (white(c) - bowLf[c]);
            const double sphi = bowSpd * (1.0 + bowJit * std::clamp(bowLf[c] * 6.f, -1.f, 1.f)) / fs;
            // normalizzazione dell'archetto calcolata dal profilo (non adattiva: niente raffiche al risveglio di una cella)
            double scrNorm = 1.0 / 0.57735;                                // senza profilo: rumore bianco, σ = 0,577
            if (stab) {
                double s2 = 0.0;
                for (int q = 0; q < kWtN; ++q) { const double dd = stab[(q + 1) & (kWtN - 1)] - stab[q]; s2 += dd * dd; }
                scrNorm = 1.0 / std::max(1e-6, std::sqrt(s2 / kWtN) * sphi * kWtN);
            }
            // celle impulsive: NESSUNA eccitazione continua. Anche poco rumore in risonatori a banda stretta
            // (B < 1 Hz) diventa un tono sostenuto con attacco lento, "a fiato": energia immessa di continuo.
            const float etAmt = contAmt * wtSm[c];                                // tono e corpo spariscono nelle celle impulsive
            const float tonAmt = contAmt * bowTon;                         // sorgente piatta a f0 (intonato)
            const float scrAmt = contAmt * bowScr;                         // archetto sul profilo (strofinato)

            // glide delle parziali: il terreno che evolve cambia rapporti e ampiezze; ogni slot scivola verso il nuovo
            // valore (Morph Time). Uno slot che si riaccende da spento parte dal nuovo rapporto.
            int act[kMaxPartials], nk = 0;
            bool birth = false;
            for (int k = 0; k < kWindSlot0; ++k) {                         // gli slot del vento (27..31) non suonano qui
                const float ta = k < K ? d.amp[c][k] : 0.f;
                const float tr = d.ratio[c][k];
                if (ta > 0.f && curAmp[c][k] < 1e-6f) { curRatio[c][k] = tr; birth = true; }
                else if (ta > 0.f) curRatio[c][k] += kRatioGlide * (tr - curRatio[c][k]);
                curAmp[c][k] += kAmpGlide * (ta - curAmp[c][k]);
                if (curAmp[c][k] < 1e-6f) { curAmp[c][k] = 0.f; continue; }

                const double f = fbase * curRatio[c][k];
                if (f >= fc || f <= 0.0) continue;                         // anti-aliasing alla fonte
                const double w0 = 2.0 * M_PI * f / fs;
                const double sw = std::sin(w0), cw = std::cos(w0);
                // banda relativa: cella impulsiva = dal tempo di decadimento (B = 1/(π·T)); altrimenti dalla chiarezza (altezza)
                // droni: banda minima 1 Hz (attacco ≤ ~0,3 s, SPEC §5.3)
                const double bwC = std::max(bwRel, 1.0 / f);
                const double bw = pE > 0.f ? std::exp((1.0 - pE) * std::log(bwC) + pE * std::log(std::max(1e-5, 1.0 / (M_PI * pDecay * f))))
                                : bwC;
                const double Q = 1.0 / bw;
                const double al = sw / (2.0 * Q);
                const double a0 = 1.0 + al;
                B0[k] = al / a0; A1[k] = -2.0 * cw / a0; A2[k] = (1.0 - al) / a0;
                // ingressi già moltiplicati per b0:
                //   rumore uniforme (σ² = 1/3): guadagno 1/(σ·√(π·B/fs)) -> RMS 1 in uscita
                //   tono (wavetable): un'armonica al centro passa con guadagno 1 (picco 0 dB)
                //   impulso: sommato direttamente (≡ guadagno 1/b0) -> oscillazione smorzata d'ampiezza ~1, durata ~1/(π·B)
                const double B = bw * f;
                const double nrm = B0[k] / (0.57735 * std::sqrt(M_PI * B / fs));   // rumore σ = 0,577 -> RMS 1 in uscita
                BN[k] = 0.0;                                               // niente rumore nelle montagne (Breath tolto)
                BS[k] = nrm * (double)scrAmt;
                AO[k] = curAmp[c][k] * 0.7071;
                // compensazione del martelletto: la finestra di Hann (durata T) è un passa-basso, W(f)/W(0) =
                // sinc(fT)/(1 − (fT)²). Si riporta ogni parziale verso guadagno 1 (al massimo +12 dB): il martelletto
                // ammorbidisce l'attacco senza spegnere le parziali sopra 1/T; resta più cupo solo molto in alto.
                {
                    const double xT = f * hardLen / fs;
                    double W = 1.0;
                    if (std::fabs(xT - 1.0) < 1e-6) W = 0.5;
                    else if (xT > 1e-6) W = std::sin(M_PI * xT) / (M_PI * xT) / (1.0 - xT * xT);
                    IC[k] = xT < 1.6 ? std::clamp(1.0 / std::max(1e-6, std::fabs(W)), 1.0, 4.0) : 4.0;
                }
                act[nk++] = k;
            }
            if (nk == 0 && !useWt) { gCur[c] = target; gTp[c] = gT; continue; }

            // colpi di questo chunk: note-on, nascita di un picco, oppure evento di Poisson.
            // Un colpo non è un impulso di un campione (click a banda piena, "gratto" elettrico) ma un "martelletto":
            // un impulso a finestra di Hann lungo Pulse Hardness ms, a somma unitaria, che filtra le alte e non clicca.
            // A rate alto l'ampiezza è compensata con 1/√(rate·decadimento): la densità cresce, il volume no.
            // Il colpo è per REGIONE (principio del pianoforte: una regione è uno strumento): tutte le celle impulsive
            // di una regione vengono colpite insieme. Con colpi indipendenti per cella (~80 celle × qualche Hz,
            // code di 0,5 s) gli eventi si fondevano in una nuvola sostenuta.
            if (!isWind) {
                float amp = 0.f; int start = 0;
                if (strike[c] > 0.f) amp = strike[c];
                else if (pulseCell && birth) amp = 0.7f * h * pE;
                else if (pulseCell && regFire[d.region[c]] >= 0) {
                    start = regFire[d.region[c]];
                    const float comp = 1.f / std::sqrt((float)std::max(1.0, pRate * pDecay));
                    amp = h * (0.6f + 0.2f * (white(c) + 1.f)) * comp * pE;
                }
                if (amp > 0.f) { burstPos[c] = -start; burstLen[c] = hardLen; burstAmp[c] = amp; }
            }
            strike[c] = 0.f;

            float g = gCur[c];
            const float dg = (target - g) / n;
            float gt = gTp[c];
            const float dgt = (gT - gt) / n;
            double* S1 = s1[c]; double* S2 = s2[c];
            double ph = wtPh[c], sp = scPh[c], sPrev = scPrev[c], sMs = scMs[c];
            const bool doBlit = tonAmt > 1e-4f, doScr = scrAmt > 1e-4f;
            // BLIT con due rotatori (sin πφ e sin Mπφ): niente trigonometria per campione. La fase non va
            // riavvolta: per M dispari sin(Mπ(φ−1))/sin(π(φ−1)) = sin(Mπφ)/sin(πφ).
            double r1c = 1, r1s = 0, rMc = 1, rMs = 0, q1c = 1, q1s = 0, qMc = 1, qMs = 0;
            if (doBlit) {
                r1s = std::sin(M_PI * ph); r1c = std::cos(M_PI * ph);
                rMs = std::sin(blM * M_PI * ph); rMc = std::cos(blM * M_PI * ph);
                q1s = std::sin(M_PI * dphi); q1c = std::cos(M_PI * dphi);
                qMs = std::sin(blM * M_PI * dphi); qMc = std::cos(blM * M_PI * dphi);
            }
            for (int i = 0; i < n; ++i) {
                const double en = white(c);
                double et = 0.0;
                if (tab) {
                    const double pos = ph * kWtN;
                    const int i0 = (int)pos;
                    const double fr = pos - i0;
                    et = (tab[i0 & (kWtN - 1)] * (1.0 - fr) + tab[(i0 + 1) & (kWtN - 1)] * fr) * etAmt;
                }
                // intonato: BLIT a f0 = 0,5·sin(Mπφ)/sin(πφ), stessa fase della wavetable
                double eb = 0.0;
                if (doBlit) {
                    eb = (std::fabs(r1s) < 1e-6 ? 0.5 * blM * rMc / r1c : 0.5 * rMs / r1s) * tonAmt;
                    double t = r1c * q1c - r1s * q1s; r1s = r1s * q1c + r1c * q1s; r1c = t;
                    t = rMc * qMc - rMs * qMs; rMs = rMs * qMc + rMc * qMs; rMc = t;
                }
                ph += dphi; ph -= std::floor(ph);
                // strofinato: derivata del profilo letto alla velocità dell'archetto, normalizzata in RMS (σ 0,577)
                double es = 0.0;
                if (doScr) {
                    double v;
                    if (stab) {
                        const double pos = sp * kWtN;
                        const int i0 = (int)pos;
                        const double fr = pos - i0;
                        v = stab[i0 & (kWtN - 1)] * (1.0 - fr) + stab[(i0 + 1) & (kWtN - 1)] * fr;
                        sp += sphi; sp -= std::floor(sp);
                    } else v = sPrev + en;                                  // senza profilo: rumore bianco
                    if (sMs == 0.0) { sPrev = v; sMs = 1.0; }                 // primo campione: nessun salto
                    const double dv = v - sPrev; sPrev = v;
                    es = std::clamp(dv * scrNorm, -4.0, 4.0) * 0.57735;
                }
                double ip = 0.0;
                if (burstLen[c] > 0) {
                    const int bp = burstPos[c]++;
                    if (bp >= 0) {
                        const double w = 0.5 * (1.0 - std::cos(2.0 * M_PI * (bp + 0.5) / burstLen[c]));
                        ip = burstAmp[c] * w * (2.0 / burstLen[c]);
                        if (bp + 1 >= burstLen[c]) burstLen[c] = 0;
                    }
                }
                double accT = 0.0;
                for (int j = 0; j < nk; ++j) {                              // TDF-II, b = [b0, 0, −b0]
                    const int k = act[j];
                    const double xin = BN[k] * en + BS[k] * es + B0[k] * eb + ip * IC[k];
                    const double yk = xin + S1[k];
                    S1[k] = -A1[k] * yk + S2[k];
                    S2[k] = -xin - A2[k] * yk;
                    accT += AO[k] * yk;
                }
                accT += body * et;                                          // corpo diretto: la montagna "suona"
                g += dg; gt += dgt;
                x[i] = (float)(accT * gt) * g * envBuf[i];
            }
            wtPh[c] = ph; scPh[c] = sp; scPrev[c] = sPrev; scMs[c] = sMs;
            gCur[c] = target; gTp[c] = gT;
            std::memcpy(xc[c], x, sizeof(float) * n); on[c] = true;
        }

        // ---- strato vento (SPEC §5.2): si somma per cella, poi un solo encoding ----
        {
            WindSettings ws;
            ws.level = P(kWindLevel); ws.gustMax = 1.f; ws.gustiness = P(kWind); ws.length = P(kWindLength);
            ws.sizeDeg = P(kWindSize); ws.travel = P(kWindTravel); ws.spread = P(kWindSpread); ws.turb = P(kWindTurb);
            ws.turbRate = P(kWindRate); ws.colour = P(kWindColour); ws.follow = P(kWindFollow);
            for (int c = 0; c < kCells; ++c) onW[c] = false;
            float wm[kCells];                                              // vento: tutto il pianeta in Global
            for (int c = 0; c < kCells; ++c) wm[c] = ((listen == 0 && ms[c] > 0.f) || lm[c] > 0.f) ? 1.f : 0.f;
            wind.render(d, ws, fs, n, envBuf, 1.f, wm, xw, onW);
            float gg[kUiGusts][4];
            const int ng = wind.gusts(gg, kUiGusts);
            for (int i = 0; i < ng; ++i) for (int q = 0; q < 4; ++q) uiGust[i][q].store(gg[i][q], std::memory_order_relaxed);
            uiNGusts.store(ng, std::memory_order_relaxed);
        }

        // ---- stessa SONORITÀ percepita per terreno e vento (SPEC §0, BIBLIOGRAFIA §N): sulla somma W di ciascuna
        //      sorgente, banco di 24 bande (50 Hz – 16 kHz), energia per banda pesata A, media lenta (τ 3 s) al netto
        //      dell'inviluppo e congelata nel silenzio; sonorità N = Σ_b (w·E_b)^0,3 con w = metà curva A (Stevens; somma per bande
        //      critiche alla Zwicker). Guadagno g tale che N(g·x) = N_ref: g = (N_ref/N)^(1/0,6). Poi Mix e Gain.
        {
            double env2 = 0.0;
            for (int i = 0; i < n; ++i) env2 += (double)envBuf[i] * envBuf[i];
            env2 /= n;
            float sG[kChunk] = {}, sW[kChunk] = {};
            for (int c = 0; c < kCells; ++c) {
                if (on[c])  for (int i = 0; i < n; ++i) sG[i] += xc[c][i];
                if (onW[c]) for (int i = 0; i < n; ++i) sW[i] += xw[c][i];
            }
            if (!ldInit) initLoudness();
            double eb[2][kLdBands] = {};
            for (int src = 0; src < 2; ++src) {
                const float* s = src == 0 ? sG : sW;
                for (int b = 0; b < kLdBands; ++b) {
                    double z1 = ldS1[src][b], z2 = ldS2[src][b], acc = 0.0;
                    const double b0 = ldB0[b], a1 = ldA1[b], a2 = ldA2[b];
                    for (int i = 0; i < n; ++i) {                          // TDF-II, b = [b0, 0, −b0]
                        const double xin = b0 * s[i];
                        const double y = xin + z1;
                        z1 = -a1 * y + z2; z2 = -xin - a2 * y;
                        acc += y * y;
                    }
                    ldS1[src][b] = z1; ldS2[src][b] = z2;
                    eb[src][b] = acc / n;
                }
            }
            const double kA = 1.0 - std::exp(-(double)n / (3.0 * fs));
            double N[2] = { 0.0, 0.0 };
            for (int src = 0; src < 2; ++src) {
                double tot = 0.0;
                for (int b = 0; b < kLdBands; ++b) tot += eb[src][b];
                const bool adapt = env2 >= 0.01 && tot / env2 > 1e-12;     // silenzio o attacco iniziale: non adattare
                for (int b = 0; b < kLdBands; ++b) {
                    double& ms = ldMs[src][b];
                    if (adapt) { const double v = eb[src][b] / env2; ms = ldPrimed[src] ? ms + kA * (v - ms) : v; }
                    if (ms > 1e-14) N[src] += std::pow(ldWA[b] * ms, 0.3);
                }
                if (adapt) ldPrimed[src] = true;
            }
            constexpr double kNref = 0.166;                                // = sonorità di un tono a 1 kHz con W rms 0,05
            auto agc = [&](int src) { return ldPrimed[src] && N[src] > 1e-12 ? (float)std::clamp(std::pow(kNref / N[src], 1.0 / 0.6), 1.0 / 128.0, 16.0) : 1.f; };
            const float aG = level * mixGeo * agc(0), aW = level * mixWind * agc(1);
            ldN[0] = N[0]; ldN[1] = N[1];
            const float dG = (aG - agcGp) / n, dW = (aW - agcWp) / n;
            for (int c = 0; c < kCells; ++c) {
                if (!on[c] && !onW[c]) continue;
                float* xo = xc[c];
                float g1 = agcGp, g2 = agcWp;
                for (int i = 0; i < n; ++i) {
                    g1 += dG; g2 += dW;
                    xo[i] = (on[c] ? xo[i] * g1 : 0.f) + (onW[c] ? xw[c][i] * g2 : 0.f);
                }
                on[c] = true;
            }
            agcGp = aG; agcWp = aW;
        }

        for (int c = 0; c < kCells; ++c) {
            if (!on[c]) {
                dbgE[c] = 0.f; dbgHF[c] = 0.f;
                meterSm[c] *= 0.97f; uiMeter[c].store(meterSm[c], std::memory_order_relaxed);
                continue;
            }
            const float* xo = xc[c];
            {   // diagnostica (tools/burst_probe): energia e quota d'alta frequenza della cella in questo chunk
                double e2 = 0, d2 = 0;
                for (int i = 0; i < n; ++i) { e2 += (double)xo[i] * xo[i]; if (i) { const double dd = xo[i] - xo[i - 1]; d2 += dd * dd; } }
                dbgE[c] = (float)(e2 / n); dbgHF[c] = (float)(d2 / std::max(1e-30, e2));
            }
            meterSm[c] += 0.03f * (dbgE[c] - meterSm[c]);                 // energia per la GUI (~30 ms)
            uiMeter[c].store(meterSm[c], std::memory_order_relaxed);
            for (int a = 0; a < kNumSH; ++a) {
                const float yv = Y[a][c];
                float* o = out[a] + offset;
                for (int i = 0; i < n; ++i) o[i] += yv * xo[i];
            }
        }
    }

    int debugGusts() const { return wind.numGusts(); }
    void debugAgc(double& nG, double& nW, float& aG, float& aW) const { nG = ldN[0]; nW = ldN[1]; aG = agcGp; aW = agcWp; }

    // ---- GUI (SPEC §10): da chiamare SOLO dal thread della GUI ----
    const UiSnap& uiSnap() { return uiTb.read(); }
    float uiCellEnergy(int c) const { return uiMeter[c].load(std::memory_order_relaxed); }   // media del quadrato
    int uiGusts(float (*o)[4]) const
    {
        const int n = std::min(kUiGusts, uiNGusts.load(std::memory_order_relaxed));
        for (int i = 0; i < n; ++i) for (int q = 0; q < 4; ++q) o[i][q] = uiGust[i][q].load(std::memory_order_relaxed);
        return n;
    }

    // diagnostica (solo lettura, non thread-safe: per i tool offline)
    float dbgE[kCells] = {}, dbgHF[kCells] = {};
    const CellData& debugData() { return tb.read(); }

private:
    Grid grid; bool gridOk = false;
    float Y[kNumSH][kCells];
    Terrain terrain;
    TripleBuffer<CellData> tb;
    std::thread worker;
    std::atomic<bool> running { true }, dirty { false };
    std::atomic<double> tau { 0.0 };
    double tauLocal = 0.0;
    float curRatio[kCells][kMaxPartials] = {}, curAmp[kCells][kMaxPartials] = {};   // parziali con glide
    float hSm[kCells] = {}, volSm[kCells] = {}, windSm[kCells] = {};
    float windEx[kCells] = {}, pulseSm[kCells] = {};
    float wtSm[kCells] = {};                                                         // glide della presenza della wavetable
    float gTp[kCells] = {}; bool primed = false;
    float xc[kCells][kChunk] = {}; bool on[kCells] = {};                             // uscita per cella (terreno + vento)
    float xw[kCells][kChunk] = {}; bool onW[kCells] = {};                            // vento per cella, prima del mix
    float agcGp = 0.f, agcWp = 0.f;                                                  // guadagni d'uscita (terreno, vento)
    // sonorità percepita: 24 bande log 50 Hz – 16 kHz, pesatura A, stati per sorgente (0 terreno, 1 vento)
    static constexpr int kLdBands = 24;
    bool ldInit = false, ldPrimed[2] = { false, false };
    double ldB0[kLdBands] = {}, ldA1[kLdBands] = {}, ldA2[kLdBands] = {}, ldWA[kLdBands] = {};
    double ldS1[2][kLdBands] = {}, ldS2[2][kLdBands] = {}, ldMs[2][kLdBands] = {}, ldN[2] = {};
    void initLoudness()
    {
        for (int b = 0; b < kLdBands; ++b) {
            const double f = std::min(50.0 * std::pow(320.0, b / (kLdBands - 1.0)), 0.45 * fs);
            const double w0 = 2.0 * M_PI * f / fs, al = std::sin(w0) / (2.0 * 4.0), a0 = 1.0 + al;   // Q 4 ≈ 0,36 ottave
            ldB0[b] = al / a0; ldA1[b] = -2.0 * std::cos(w0) / a0; ldA2[b] = (1.0 - al) / a0;
            // pesatura A (IEC 61672) a metà in dB, 0 dB a 1 kHz: la curva A piena (≈ 40 phon) esagera i bassi ai livelli
            // d'ascolto reali (curve ISO 226 a 60–80 phon), con −19 dB a 110 Hz spingerebbe troppo le montagne gravi
            auto ra = [](double x) {
                const double x2 = x * x;
                return 12194.0 * 12194.0 * x2 * x2 / ((x2 + 20.6 * 20.6) * std::sqrt((x2 + 107.7 * 107.7) * (x2 + 737.9 * 737.9)) * (x2 + 12194.0 * 12194.0));
            };
            const double r = ra(f) / ra(1000.0);
            ldWA[b] = r;                                                   // potenza × r = metà dei dB della curva A
        }
        ldInit = true;
    }
    WindLayer<kChunk> wind;
    std::atomic<float> ovMorph[kCells] = {}, ovBow[kCells] = {}, ovBody[kCells] = {}, ovDecay[kCells] = {};
    std::atomic<int>   ovExc[kCells] = {};
    std::atomic<bool>  ovMute[kCells] = {}, ovSolo[kCells] = {};
    // GUI: istantanea del terreno (worker → GUI), energia per cella e raffiche (audio → GUI, lettura senza lock)
    TripleBuffer<UiSnap> uiTb;
    uint32_t uiStamp = 0;
    float meterSm[kCells] = {};
    std::atomic<float> uiMeter[kCells] = {};
    std::atomic<float> uiGust[kUiGusts][4] = {};
    std::atomic<int> uiNGusts { 0 };
    void fillUi(const CellData& d)
    {
        UiSnap& u = uiTb.writeBuf();
        std::memcpy(u.type, d.type, sizeof(u.type)); std::memcpy(u.tile, d.tile, sizeof(u.tile));
        std::memcpy(u.pulse, d.pulse, sizeof(u.pulse)); std::memcpy(u.hasWt, d.hasWt, sizeof(u.hasWt));
        std::memcpy(u.windAbs, d.windAbs, sizeof(u.windAbs));
        std::memcpy(u.peak, d.peak, sizeof(u.peak)); std::memcpy(u.gainRaw, d.gainRaw, sizeof(u.gainRaw));
        std::memcpy(u.roughN, d.roughN, sizeof(u.roughN));
        std::memcpy(u.region, d.region, sizeof(u.region)); std::memcpy(u.regionSize, d.regionSize, sizeof(u.regionSize));
        std::memcpy(u.nPart, d.nPart, sizeof(u.nPart)); std::memcpy(u.nPeaks, d.nPeaks, sizeof(u.nPeaks));
        std::memcpy(u.amp, d.amp, sizeof(u.amp)); std::memcpy(u.ratio, d.ratio, sizeof(u.ratio));
        u.numRegions = d.numRegions;
        const std::vector<double>& h = terrain.sampleHeights();
        double lo = 1e30, hi = -1e30;
        for (int i = 0; i < kSamples; ++i) { lo = std::min(lo, h[i]); hi = std::max(hi, h[i]); }
        const double k = 1.0 / std::max(1e-12, hi - lo);
        for (int i = 0; i < kSamples; ++i) u.hs[i] = (float)((h[i] - lo) * k);
        u.stamp = ++uiStamp;
        uiTb.publish();
    }           // guadagni dei due percorsi                                 // incrocio degli eccitatori
    float wtCur[kCells][kWtN] = {}; int wtL[kCells];                                 // wavetable con glide
    float pS[kNumParams] = {}; bool pInit = false;                                   // parametri continui smussati
    static bool smoothable(int k) { const ParamDef& p = kDefs[k]; return !p.integer && !p.boolean && !p.terrain && k != kMorph && k != kAttack && k != kRelease; }                 // altezza, volume, quota vento con glide
    std::atomic<float> par[kNumParams];

    double fs = 48000.0;
    float detU[kCells], gCur[kCells] = {};
    uint32_t rng[kCells];
    double s1[kCells][kMaxPartials], s2[kCells][kMaxPartials];
    double B0[kMaxPartials], A1[kMaxPartials], A2[kMaxPartials], BN[kMaxPartials], AO[kMaxPartials], IC[kMaxPartials];
    double wtPh[kCells] = {};                 // fase della wavetable ad anello (e del BLIT)
    double scPh[kCells] = {}, scPrev[kCells] = {}, scMs[kCells] = {};   // archetto: fase, campione precedente, RMS²
    float  bowLf[kCells] = {};                // rumore lento della velocità dell'archetto
    float  wtScr[kCells][kWtN] = {}; int wsL[kCells];   // profilo per l'archetto (mip-map sulla velocità)
    double BS[kMaxPartials];                  // guadagno dell'archetto per risonatore
    float strike[kCells] = {};                // colpo in attesa (note-on)
    int   burstPos[kCells] = {}, burstLen[kCells] = {};   // martelletto in corso (burstLen = 0: nessuno)
    float burstAmp[kCells] = {};
    int   regFire[kCells] = {};               // colpo di regione nel chunk corrente
    uint32_t regRng = 0x1234567u;
    float uRand() { regRng ^= regRng << 13; regRng ^= regRng >> 17; regRng ^= regRng << 5; return (regRng >> 8) * (1.f / 16777216.f); }
    float env = 0.f, f0 = 110.f, vel = 1.f;
    int held[16] = {}, nHeld = 0;

    // selezione
    int   curMode = kSelPlanet, modeNote = -1;
    int   ring[kCells];
    float selLive[kCells], selVoice[kCells], randKey[kCells];
    uint64_t selRng = 0x5EEDull;

    // d va passato dal chiamante: una seconda read() durante render() potrebbe scambiare il buffer in uso
    void rebuildSelection(bool regenRandom, const CellData& d)
    {
        if (regenRandom) for (int c = 0; c < kCells; ++c) randKey[c] = (float)u01(selRng);
        for (int c = 0; c < kCells; ++c) selLive[c] = 0.f;
        switch (curMode) {
        case kSelSingle: selLive[0] = 1.f; break;
        case kSelCluster: {
            const int R = (int)std::lround(par[kClusterRings].load());
            for (int c = 0; c < kCells; ++c) if (ring[c] >= 0 && ring[c] <= R) selLive[c] = 1.f;
        } break;
        case kSelRandom: {
            // n celle casuali entro il raggio dal frontale (chiavi casuali rigenerate a ogni note-on)
            const int nWant = (int)std::lround(par[kRandomCount].load());
            const double cr = std::cos(par[kRandomRadius].load() * M_PI / 180.0);
            for (int pick = 0; pick < nWant; ++pick) {
                int best = -1; float bk = -1.f;
                for (int c = 0; c < kCells; ++c)
                    if (selLive[c] == 0.f && grid.centre[c].x >= cr && d.gainRaw[c] > 1e-4f && randKey[c] > bk) { bk = randKey[c]; best = c; }
                if (best < 0) break;
                selLive[best] = 1.f;
            }
        } break;
        case kSelRidge: {
            // dalla cella 0 si segue la cresta: ogni passo va alla vicina libera più alta, si ferma al mare
            const int len = (int)std::lround(par[kRidgeLength].load());
            int cur = 0; selLive[0] = 1.f;
            for (int step = 1; step < len; ++step) {
                int nx = -1; float bh = -1.f;
                for (int k = 0; k < grid.nNeigh[cur]; ++k) {
                    const int v = grid.neigh[cur][k];
                    if (selLive[v] == 0.f && d.gainRaw[v] > 1e-4f && d.peak[v] > bh) { bh = d.peak[v]; nx = v; }
                }
                if (nx < 0) break;
                selLive[nx] = 1.f; cur = nx;
            }
        } break;
        case kSelIso: {
            // isoipsa: celle con picco entro ± larghezza dall'altezza della cella 0
            const float h0 = d.peak[0], w = par[kIsoWidth].load();
            for (int c = 0; c < kCells; ++c) if (std::fabs(d.peak[c] - h0) <= w) selLive[c] = 1.f;
        } break;
        case kSelRegion: {
            // regione della cella 0 (celle contigue dello stesso tipo): il "macro-timbro"
            for (int c = 0; c < kCells; ++c) if (d.region[c] == d.region[0]) selLive[c] = 1.f;
        } break;
        case kSelBand: {
            // fascia lungo un cerchio massimo passante per il frontale; angolo 0 = orizzontale, 90 = verticale
            const double o = par[kBandAngle].load() * M_PI / 180.0;
            const double sw = std::sin(par[kBandWidth].load() * M_PI / 180.0);
            const V3 nrm { 0.0, -std::sin(o), std::cos(o) };
            for (int c = 0; c < kCells; ++c) if (std::fabs(dot(grid.centre[c], nrm)) <= sw) selLive[c] = 1.f;
        } break;
        case kSelHemi:
            for (int c = 0; c < kCells; ++c) if (grid.centre[c].x >= 0.0) selLive[c] = 1.f;
            break;
        default:
            for (int c = 0; c < kCells; ++c) selLive[c] = 1.f;
            break;
        }
    }

    static double u01(uint64_t& s) { return (splitmix64(s) >> 11) * (1.0 / 9007199254740992.0); }
    // rumore bianco uniforme ±1, xorshift32 per cella (deterministico)
    float white(int c)
    {
        uint32_t v = rng[c]; v ^= v << 13; v ^= v >> 17; v ^= v << 5; rng[c] = v;
        return (float)((int32_t)v) * (1.f / 2147483648.f);
    }
    static float mtof(int n) { return 440.f * std::exp2((n - 69) / 12.f); }
    void removeHeld(int note)
    {
        int j = 0;
        for (int i = 0; i < nHeld; ++i) if (held[i] != note) held[j++] = held[i];
        nHeld = j;
    }

    TerrainSettings settings() const
    {
        TerrainSettings s;
        s.seed     = (uint32_t)std::lround(par[kSeed].load());
        s.octaves  = (int)std::lround(par[kOctaves].load());
        s.scale    = par[kScale].load();
        s.rough    = par[kRough].load();
        s.ridged   = par[kRidged].load();
        s.sea      = par[kSea].load();
        s.contrast = par[kContrast].load();
        s.rotAzDeg = par[kRotAz].load();
        s.rotElDeg = par[kRotEl].load();
        // confini linkati: max Pianura = min Collina, ecc.; ordinati per costruzione (nessun buco, nessuna sovrapposizione)
        const float b1 = std::clamp(par[kBoundHill].load(), 0.f, 1.f);
        const float b2 = std::clamp(par[kBoundMount].load(), b1, 1.f);
        const float b3 = std::clamp(par[kBoundSummit].load(), b2, 1.f);
        s.typeMin[kPlain]    = 0.f; s.typeMax[kPlain]    = b1;
        s.typeMin[kHill]     = b1;  s.typeMax[kHill]     = b2;
        s.typeMin[kMountain] = b2;  s.typeMax[kMountain] = b3;
        s.typeMin[kSummit]   = b3;  s.typeMax[kSummit]   = 1.f;
        s.tilt     = par[kTilt].load();
        s.partials = (int)std::lround(par[kPartials].load());
        s.inharmonic = par[kInharmonic].load() > 0.5f;
        s.peakOct    = par[kPeakOct].load();
        s.peakThresh = par[kPeakThresh].load();
        s.peakRef    = par[kPeakRef].load();
        s.fundamental = par[kFundamental].load();
        s.beating   = par[kBeating].load();
        s.beatCents = par[kBeatCents].load();
        s.ringRadius = par[kRingRadius].load();
        s.exciter    = (int)std::lround(par[kExciter].load());
        s.pulseProb  = par[kPulseProb].load();
        s.fusion     = par[kFusion].load();
        s.ruleStrength = par[kRuleStrength].load();
        s.influence  = par[kInfluence].load();
        s.landMass   = par[kLandMass].load();
        s.relief     = par[kRelief].load();
        s.coherence  = par[kCoherence].load();
        s.chains     = par[kChains].load();
        s.cliffs     = par[kCliffs].load();
        s.tau       = tau.load();
        s.drift     = par[kDrift].load();
        s.tectonics = par[kTectonics].load();
        s.plates    = (int)std::lround(par[kPlates].load());
        s.erosion   = par[kErosion].load();
        s.morphology = par[kMorphology].load();
        for (int c = 0; c < kCells; ++c) { s.morphCell[c] = ovMorph[c].load(); s.excCell[c] = (int8_t)ovExc[c].load(); }
        return s;
    }

    // ricalcolo quando cambia un parametro del terreno, oppure quando tau cambia (al massimo Evo Update volte al secondo)
    void workerLoop()
    {
        using clk = std::chrono::steady_clock;
        auto last = clk::now();
        double lastTau = 0.0;
        while (running.load()) {
            const double t = tau.load();
            const double minDt = 1.0 / std::max(1.f, par[kEvoRate].load());
            const bool evolve = t != lastTau && std::chrono::duration<double>(clk::now() - last).count() >= minDt;
            if (dirty.exchange(false) || evolve || terrain.modalBacklog()) {
                TerrainSettings s = settings();
                s.tau = t;
                terrain.compute(s, tb.writeBuf()); fillUi(tb.writeBuf()); tb.publish();
                lastTau = t; last = clk::now();
            }
            else std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
};

} // namespace geo
