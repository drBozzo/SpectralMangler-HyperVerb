// GeoSynth — terreno sferico: fBm + ridged su Perlin 3D, campionato su 20480 punti di Fibonacci.
// Separazione spazio / timbro (SPEC §1): le prime kMacroOct ottave = rilievo MACRO (≈ l ≤ 7, scala delle celle)
// -> picco, valle, tipo di terreno, regioni. Le ottave successive = dettaglio MICRO -> rugosità (timbro).
// Tipi di terreno e regioni alla Civilization (SPEC §4.1). Rif.: Ebert et al. 2003 (BIBLIOGRAFIA C3).
// Gira SOLO nel worker thread.
#pragma once
#include <vector>
#include <cstdint>
#include <cstring>
#include <cmath>
#include <algorithm>
#include "Grid.h"
#include "Noise.h"

namespace geo {

constexpr int kMaxPartials = 32;
constexpr int kSamples     = 20480;   // ~220 campioni per cella
constexpr int kMacroOct    = 2;       // ottave del rilievo macro
constexpr int kWindSlot0   = kMaxPartials - 5;   // slot 27..31 = bande del vento in Hz assoluti; 0..26 = parziali × f0
constexpr int kWtN         = 128;     // campioni della wavetable ad anello
constexpr int kWtH         = 48;      // armoniche massime (livello 0)
constexpr int kWtLevels    = 6;       // mip-map: 48, 24, 12, 6, 3, 1 armoniche

enum TerrainType : uint8_t { kCanyon, kPlain, kHill, kMountain, kSummit, kNumTypes };
static const char* const kTypeNames[kNumTypes] = { "Canyon", "Pianura", "Collina", "Montagna", "Vetta" };
// Classificazione (SPEC §4.1): h = altezza del picco sopra il livello zero, 0..1.
// h = 0 -> Canyon. Altrimenti: tipo il cui range [min, max] contiene h; se più range si sovrappongono vince il
// tipo più alto; se h cade in un buco tra i range, vale il tipo con il range più vicino.

struct CellData {
    float   gainRaw[kCells] = {};              // volume 0..1 = picco^contrasto (× costa); 0 = canyon = silenzio
    float   peak[kCells] = {};                 // picco macro della cella, 0..1 (globale)
    float   valley[kCells] = {};               // valle macro della cella, 0..1 (globale)
    float   rough[kCells] = {};                // RMS del dettaglio micro (timbro)
    float   roughN[kCells] = {};               // rugosità normalizzata 0..1 (rispetto alla cella più rugosa)
    uint8_t type[kCells] = {};                 // TerrainType
    int     region[kCells] = {};               // id della regione (celle contigue dello stesso tipo)
    int     regionSize[kCells] = {};           // celle nella regione di questa cella
    int     numRegions = 0;
    float   amp[kCells][kMaxPartials] = {};    // ampiezze delle parziali, energia normalizzata (Σa² = 1)
    float   ratio[kCells][kMaxPartials] = {};  // rapporto di frequenza rispetto a f0 (≥ 1), ordinato crescente
    int     nPart[kCells] = {};                // parziali valide
    int     nPeaks[kCells] = {};               // picchi trovati nella cella (0 = cella piatta -> banco del vento)
    bool    windAbs[kCells] = {};              // true: ratio[] in Hz assoluti (vento, indipendente dal pitch MIDI)
    float   windQ[kCells] = {};                // Q delle bande del vento (alto vicino alle montagne = fischio)
    float   windFc[kCells] = {};               // frequenza centrale del vento (Hz)
    int     seaDist[kCells] = {};              // anelli dal mare più vicino (-1 = nessun mare)
    int     mountDist[kCells] = {};            // anelli dalla montagna più vicina (-1 = nessuna)
    bool    pulse[kCells] = {};                // eccitatore: true = impulsivo, false = continuo
    uint8_t tile[kCells] = {};                 // tipo scelto dallo strato di regole (prima del terreno finale)
    bool    hasWt[kCells] = {};                // wavetable ad anello valida
    float   wt[kCells][kWtLevels][kWtN] = {};  // wavetable ad anello, mip-map band-limited
    float   norm = 1.f;                        // 1/√(celle attive)
    int     active = 0;
};

struct TerrainSettings {
    uint32_t seed = 1; int octaves = 5;
    float scale = 2.f;                         // dimensione di continenti e catene (grande = feature più ampie)
    float rough = 0.5f, ridged = 0.4f, sea = 0.35f;
    float contrast = 2.f;                      // volume = picco^contrasto
    // range [min, max] per Pianura, Collina, Montagna, Vetta (indici kPlain..kSummit)
    float typeMin[kNumTypes] = { 0.f, 0.f,   0.25f, 0.5f, 0.8f };
    float typeMax[kNumTypes] = { 0.f, 0.25f, 0.5f,  0.8f, 1.0f };
    float rotAzDeg = 0.f, rotElDeg = 0.f;
    float tilt = 0.7f; int partials = 16;
    // picchi -> parziali (SPEC §6)
    bool  inharmonic = false;                  // false = armonica (istogramma), true = inarmonica continua
    float peakOct = 3.f;                       // inarmonica: ottave dal centro al bordo della cella
    float peakThresh = 0.02f;                  // prominenza minima (frazione del range)
    float peakRef = 0.f;                       // centro di riferimento: 0 = geometrico, 1 = baricentro dei picchi
    float fundamental = 0.f;                   // livello della fondamentale aggiunta (0 = nessuna)
    float beating = 0.5f;                      // inarmonica: ampiezza del gemello detunato di ogni picco (battimenti)
    float beatCents = 8.f;                     // inarmonica: detune del gemello (cent), × (0,3 + 0,7·rugosità)
    float ringRadius = 0.5f;                   // raggio dell'anello di lettura (frazione del raggio della cella)
    int   exciter = 0;                         // 0 continuo, 1 impulsivo, 2 random per regione
    float fusion = 0.6f;                       // Region Fusion: quanto le celle di una regione condividono lo spettro
    // strato di regole (SPEC §4.3, ibrido roguelike): tile per cella con regole di adiacenza (WFC morbido)
    float ruleStrength = 0.5f;                 // quanto le tile guidano il terreno continuo (0 = solo noise)
    float influence = 0.5f;                    // quanto il noise orienta la scelta delle tile (0 = solo regole)
    float landMass = 0.7f;                     // frazione di terre emerse
    float relief = 0.5f;                       // quota di montagne/vette tra le terre
    float coherence = 0.6f;                    // tendenza di celle vicine ad avere lo stesso tipo (regioni grandi)
    float chains = 0.5f;                       // affinità montagna–montagna (catene)
    float cliffs = 0.3f;                       // affinità montagna–mare (scogliere)
    float pulseProb = 0.5f;                    // Random: probabilità che una regione sia impulsiva
    // evoluzione in forma chiusa (SPEC §3.2): il terreno è funzione del tempo evolutivo tau (secondi)
    double tau = 0.0;
    float drift = 0.3f;                        // deriva del noise (morph)
    float tectonics = 0.5f;                    // forza della tettonica (moto delle placche + sollevamento)
    int   plates = 7;                          // numero di placche
    float erosion = 0.3f;                      // erosione = levigatura progressiva delle ottave alte
    float morphology = 0.5f;                   // risonatore morfologico: peso dei modi della superficie (SPEC §5.4)
    float morphCell[kCells] = {};              // override per cella: offset di Morphology (SPEC §10.1)
    int8_t excCell[kCells] = {};               // override per cella: 0 globale, 1 continuo, 2 impulsivo
};

class Terrain {
public:
    void init(const Grid& g)
    {
        P.resize(kSamples); T1.resize(kSamples); T2.resize(kSamples);
        cellOf.resize(kSamples); hb.assign(kSamples, 0.0); hm.resize(kSamples); hf.resize(kSamples); grad.resize(kSamples);
        const double ga = M_PI * (3.0 - std::sqrt(5.0));   // golden angle
        for (int i = 0; i < kSamples; ++i) {
            const double z = 1.0 - (2.0 * i + 1.0) / kSamples;
            const double r = std::sqrt(std::max(0.0, 1.0 - z * z));
            const V3 p { r * std::cos(i * ga), r * std::sin(i * ga), z };
            P[i] = p;
            const V3 ref = std::fabs(p.z) < 0.9 ? V3 { 0, 0, 1 } : V3 { 1, 0, 0 };
            T1[i] = normalize(cross(p, ref));
            T2[i] = cross(p, T1[i]);
            int best = 0; double bd = -2.0;
            for (int c = 0; c < kCells; ++c) {
                const double d = dot(p, g.centre[c]);
                if (d > bd) { bd = d; best = c; }
            }
            cellOf[i] = best;
        }
        for (int c = 0; c < kCells; ++c) {
            count[c] = 0;
            nNeigh[c] = g.nNeigh[c];
            for (int k = 0; k < g.nNeigh[c]; ++k) neigh[c][k] = g.neigh[c][k];
        }
        for (int i = 0; i < kSamples; ++i) ++count[cellOf[i]];
        for (int i = 0; i < kWtN; ++i) { cosT[i] = std::cos(2.0 * M_PI * i / kWtN); sinT[i] = std::sin(2.0 * M_PI * i / kWtN); }

        // per cella: centro, raggio angolare (campione più lontano), lista dei campioni
        for (int c = 0; c < kCells; ++c) { centre[c] = g.centre[c]; Rcell[c] = 1e-6; cellSamples[c].clear(); }
        // pesi di ogni campione verso la propria cella e le sue vicine (bias morbido delle tile, senza gradini)
        tw.assign((size_t)kSamples * 7, 0.f); ti.assign((size_t)kSamples * 7, 0);
        for (int i = 0; i < kSamples; ++i) {
            const int c0 = cellOf[i];
            int cand[7] = { c0 }; int nc = 1;
            for (int k = 0; k < g.nNeigh[c0]; ++k) cand[nc++] = g.neigh[c0][k];
            double ws = 0, w[7];
            for (int k = 0; k < nc; ++k) { const double a = angle(P[i], g.centre[cand[k]]) / 0.12; w[k] = std::exp(-a * a); ws += w[k]; }
            for (int k = 0; k < 7; ++k) { ti[(size_t)i * 7 + k] = k < nc ? cand[k] : c0; tw[(size_t)i * 7 + k] = k < nc ? (float)(w[k] / ws) : 0.f; }
        }
        for (int i = 0; i < kSamples; ++i) {
            const int c = cellOf[i];
            cellSamples[c].push_back(i);
            Rcell[c] = std::max(Rcell[c], angle(P[i], centre[c]));
        }
        buildModalSubsample();
        // intorno di ogni campione (raggio kRho), ordinato per distanza; i primi 6 = vicini più prossimi
        const double cr = std::cos(kRho);
        nbStart.assign(kSamples + 1, 0); nbIdx.clear();
        std::vector<std::pair<double, int>> cand;
        for (int i = 0; i < kSamples; ++i) {
            cand.clear();
            const int c = cellOf[i];
            auto scan = [&](int cc) {
                for (int j : cellSamples[cc]) {
                    if (j == i) continue;
                    const double d = dot(P[i], P[j]);
                    if (d > cr) cand.push_back({ -d, j });
                }
            };
            scan(c);
            for (int k = 0; k < g.nNeigh[c]; ++k) scan(g.neigh[c][k]);
            std::sort(cand.begin(), cand.end());
            nbStart[i] = (int)nbIdx.size();
            for (const auto& p : cand) nbIdx.push_back(p.second);
        }
        nbStart[kSamples] = (int)nbIdx.size();
    }

    void compute(const TerrainSettings& s, CellData& out)
    {
        noise.reseed(s.seed);
        const double az = s.rotAzDeg * M_PI / 180.0, el = s.rotElDeg * M_PI / 180.0;
        const double ca = std::cos(az), sa = std::sin(az), ce = std::cos(el), se = std::sin(el);
        // q = Rz(az)·Ry(-el)·p : il punto del terreno a (az, el) arriva sul frontale (cella 0)
        auto rot = [&](V3 p) {
            const V3 a { p.x * ce - p.z * se, p.y, p.x * se + p.z * ce };   // Ry(-el)
            return V3 { a.x * ca - a.y * sa, a.x * sa + a.y * ca, a.z };   // Rz(az)
        };

        setupPlates(s);
        double mmin = 1e9, mmax = -1e9, fmin = 1e9, fmax = -1e9;
        for (int i = 0; i < kSamples; ++i) {
            sample(rot(P[i]), s, hm[i], hf[i]);
            mmin = std::min(mmin, hm[i]); mmax = std::max(mmax, hm[i]);
            fmin = std::min(fmin, hf[i]); fmax = std::max(fmax, hf[i]);
        }
        // tile calcolate sul terreno a tau = 0 e messe in cache: l'evoluzione non le fa ricollassare a cascata
        // (un WFC ricalcolato a ogni passo cambiava molte tile di colpo → salti e raffiche)
        if (!tilesValid || !sameExceptTau(s, tileKey)) {
            TerrainSettings s0 = s; s0.tau = 0.0;
            double pk0[kCells], lo = 1e9, hi = -1e9;
            for (int c = 0; c < kCells; ++c) pk0[c] = -1e9;
            for (int i = 0; i < kSamples; ++i) {
                double m0, f0;
                if (s.tau == 0.0) m0 = hm[i]; else sample(rot(P[i]), s0, m0, f0);
                pk0[cellOf[i]] = std::max(pk0[cellOf[i]], m0);
                lo = std::min(lo, m0); hi = std::max(hi, m0);
            }
            for (int c = 0; c < kCells; ++c) pk0[c] = (pk0[c] - lo) / std::max(1e-9, hi - lo);
            collapseTiles(s, pk0);
            tileKey = s; tilesValid = true; ++tileStamp;
        }
        // evoluzione temporale delle tile (SPEC §3.5): automa cellulare deterministico dalle tile a tau = 0;
        // tra la generazione n e n+1 i bersagli d'altezza si mediano (frac), così un tipo "scivola" nel successivo
        const double frac = evolveTiles(s);
        for (int c = 0; c < kCells; ++c) out.tile[c] = frac < 0.5 ? caA[c] : caB[c];
        applyRules(s, out, mmin, mmax, frac);
        // pendenza dai 6 campioni più vicini (niente valutazioni extra del noise)
        for (int i = 0; i < kSamples; ++i) {
            double g = 0.0;
            const int b = nbStart[i], e = std::min(nbStart[i + 1], nbStart[i] + 6);
            for (int q = b; q < e; ++q) {
                const int j = nbIdx[q];
                g = std::max(g, std::fabs(hf[j] - hf[i]) / std::max(1e-6, angle(P[i], P[j])));
            }
            grad[i] = g;
        }
        const double range = std::max(1e-9, mmax - mmin);
        const double sea = std::clamp((double)s.sea, 0.0, 0.95);

        // per cella: picco e valle effettivi del rilievo macro (0..1 globale), pendenza, rugosità micro
        double pk[kCells], vl[kCells], sumSlope[kCells] = {}, sumMicro2[kCells] = {};
        for (int c = 0; c < kCells; ++c) { pk[c] = 0.0; vl[c] = 1.0; }
        for (int i = 0; i < kSamples; ++i) {
            const double hn = (hm[i] - mmin) / range;
            const double micro = (hf[i] - (hm[i] - hb[i])) / range;          // il bias delle tile non è rugosità
            const int c = cellOf[i];
            pk[c] = std::max(pk[c], hn);
            vl[c] = std::min(vl[c], hn);
            sumSlope[c] += grad[i] / range;
            sumMicro2[c] += micro * micro;
        }

        double slope[kCells], maxSlope = 1e-9;
        int active = 0;
        for (int c = 0; c < kCells; ++c) {
            const double n = std::max(1, count[c]);
            out.peak[c] = (float)pk[c];
            out.valley[c] = (float)vl[c];
            out.rough[c] = (float)std::sqrt(sumMicro2[c] / n);
            // Altezza ASSOLUTA del picco (0..1): decide tipo e chiarezza; il mare decide solo cosa tace.
            // picco ≤ Sea -> canyon = silenzio; dissolvenza costiera sui primi 0,05 sopra il mare.
            // volume = picco^contrasto: le cime dominano sulle pianure.
            const double above = pk[c] - sea;
            const double t = std::clamp(above / 0.05, 0.0, 1.0);
            const double coast = t * t * (3.0 - 2.0 * t);
            // i TIPI si misurano sopra il mare (le pianure sono la terra appena emersa); la chiarezza resta assoluta
            const float hRel = above > 0.0 ? (float)(above / (1.0 - sea)) : 0.f;
            out.gainRaw[c] = (float)(std::pow(pk[c], (double)s.contrast) * coast);
            out.type[c] = classify(hRel, s);
            slope[c] = sumSlope[c] / n;
            maxSlope = std::max(maxSlope, slope[c]);
            if (out.gainRaw[c] > 1e-4f) ++active;
        }
        out.active = active;
        out.norm = 1.f / std::sqrt((float)std::max(1, active));
        float maxRough = 1e-9f;
        for (int c = 0; c < kCells; ++c) maxRough = std::max(maxRough, out.rough[c]);
        for (int c = 0; c < kCells; ++c) out.roughN[c] = out.rough[c] / maxRough;

        // regioni: componenti connesse di celle adiacenti con lo stesso tipo (flood fill sul grafo)
        for (int c = 0; c < kCells; ++c) out.region[c] = -1;
        int rid = 0, size[kCells] = {};
        for (int c = 0; c < kCells; ++c) {
            if (out.region[c] >= 0) continue;
            int stack[kCells], sp = 0;
            stack[sp++] = c; out.region[c] = rid;
            while (sp > 0) {
                const int u = stack[--sp]; ++size[rid];
                for (int k = 0; k < nNeigh[u]; ++k) {
                    const int v = neigh[u][k];
                    if (out.region[v] < 0 && out.type[v] == out.type[u]) { out.region[v] = rid; stack[sp++] = v; }
                }
            }
            ++rid;
        }
        out.numRegions = rid;
        for (int c = 0; c < kCells; ++c) out.regionSize[c] = size[out.region[c]];

        // ---- distanze sul grafo delle celle: dal mare e dalle montagne (BFS multi-sorgente) ----
        auto bfs = [&](auto isSource, int* dist) {
            int q[kCells], qh = 0, qt = 0;
            for (int c = 0; c < kCells; ++c) { dist[c] = -1; if (isSource(c)) { dist[c] = 0; q[qt++] = c; } }
            while (qh < qt) {
                const int u = q[qh++];
                for (int k = 0; k < nNeigh[u]; ++k) { const int v = neigh[u][k]; if (dist[v] < 0) { dist[v] = dist[u] + 1; q[qt++] = v; } }
            }
        };
        bfs([&](int c) { return out.type[c] == kCanyon; }, out.seaDist);
        bfs([&](int c) { return out.type[c] >= kMountain; }, out.mountDist);

        // ---- picchi -> parziali (SPEC §6) ----
        // picco = massimo locale del terreno completo (vs 6 vicini) con prominenza locale ≥ soglia
        // prominenza locale = h − min dell'intorno di raggio kRho (approssimazione di Kirmse & de Ferranti 2017)
        const double frange = std::max(1e-9, fmax - fmin);
        // risonatore morfologico: tutte le celle cambiate, ogni volta (deterministico: lo stesso tau dà gli stessi modi,
        // come richiede la riproducibilità di SPEC §3.3; un budget per calcolo faceva dipendere i modi dalla storia)
        bool anyMorph = false;
        for (int c = 0; c < kCells; ++c) anyMorph = anyMorph || s.morphology + s.morphCell[c] > 0.f;
        if (anyMorph) {
            bool any = false;
            for (int c = 0; c < kCells; ++c) any = any || modValid[c];
            (void)any;
            updateModes(fmin, frange, kCells);
        } else modPending = false;
        const int np = std::clamp(s.partials, 1, kWindSlot0);
        struct Pk { int i; double prom; };
        std::vector<Pk> peaks;
        V3 refC[kCells];                                   // centro di riferimento per la lettura ad anello
        for (int c = 0; c < kCells; ++c) refC[c] = centre[c];
        for (int c = 0; c < kCells; ++c) {
            // pendenza -> tilt, più dolce di prima (α 1,5 → 0): le parziali alte dei picchi restano udibili
            const double alpha = 1.5 - 1.5 * s.tilt * (slope[c] / maxSlope);
            out.windAbs[c] = false; out.windQ[c] = 0.f; out.windFc[c] = 0.f;
            peaks.clear();
            for (int i : cellSamples[c]) {
                const int b = nbStart[i], e = nbStart[i + 1];
                bool isMax = e > b;
                for (int q = b; q < std::min(e, b + 6) && isMax; ++q) if (hf[nbIdx[q]] >= hf[i]) isMax = false;
                if (!isMax) continue;
                double lo = hf[i];
                for (int q = b; q < e; ++q) lo = std::min(lo, hf[nbIdx[q]]);
                const double prom = (hf[i] - lo) / frange;
                if (prom >= s.peakThresh) peaks.push_back({ i, prom });
            }
            // nessun massimo interno ma cella non piatta (il rilievo sale verso il bordo):
            // il punto più alto della cella vale come picco, con prominenza = dislivello della cella
            if (peaks.empty() && !cellSamples[c].empty()) {
                int top = cellSamples[c][0]; double lo = hf[top];
                for (int i : cellSamples[c]) { if (hf[i] > hf[top]) top = i; lo = std::min(lo, hf[i]); }
                const double relief = (hf[top] - lo) / frange;
                if (relief >= kFlatRelief) peaks.push_back({ top, relief });
            }
            std::sort(peaks.begin(), peaks.end(), [](const Pk& a, const Pk& b) { return a.prom > b.prom; });
            if ((int)peaks.size() > kWindSlot0) peaks.resize(kWindSlot0);
            out.nPeaks[c] = (int)peaks.size();

            // nascita morbida: un picco appena sopra la soglia parte da ampiezza ~0 (smoothstep tra soglia e 2×soglia)
            auto soft = [](double p, double thr) {
                if (thr <= 0.0) return p;
                const double t = std::clamp((p - thr) / thr, 0.0, 1.0);
                return p * t * t * (3.0 - 2.0 * t);
            };
            float r[kMaxPartials] = {}, a[kMaxPartials] = {};
            int n = 0;
            double rawE = 1e9;                     // energia dei picchi (senza tilt); riserva armonica = piena
            if (peaks.empty() || out.type[c] == kPlain) {
                // PIANURA (per tipo) o cella piatta (dislivello < kFlatRelief) = PIANURA VENTOSA: banco di 5 bande in Hz assoluti
                // (il vento non segue il pitch MIDI). Il colore dipende dalla geografia:
                //   vicino al mare -> centro alto (fruscio), entroterra -> centro basso (rombo);
                //   vicino alle montagne -> bande strette (fischio); rugosità -> più brillante.
                const double coast = out.seaDist[c] >= 0 ? std::exp(-std::max(0, out.seaDist[c] - 1) / 2.0) : 0.0;
                const double mount = out.mountDist[c] >= 0 ? std::exp(-std::max(0, out.mountDist[c] - 1) / 1.5) : 0.0;
                uint64_t hs = (uint64_t)s.seed * 0x9E37ull + (uint64_t)c * 0x85EBCA6Bull;
                const double jitter = ((splitmix64(hs) >> 11) * (1.0 / 9007199254740992.0) - 0.5);   // ±0,5 ottave
                const double fcw = 150.0 * std::exp2(3.5 * coast + 0.7 * out.roughN[c] + 0.6 * jitter);   // max ≈ 3,5 kHz
                out.windAbs[c] = true;
                out.windFc[c] = (float)fcw;
                out.windQ[c] = (float)(1.5 + 5.0 * mount);
                for (int k = 0; k < 5; ++k) {
                    const double o = 0.75 * (k - 2.0);                          // ±1,5 ottave
                    r[k] = (float)(fcw * std::exp2(o));
                    a[k] = (float)(std::exp(-o * o / 2.0) * std::exp2(-o * 0.5));
                }
                n = 5;
            } else {
                // centro di riferimento: geometrico -> baricentro dei picchi (pesato sulla prominenza)
                V3 bary {}; double wsum = 0;
                for (const auto& p : peaks) { bary = bary + P[p.i] * p.prom; wsum += p.prom; }
                bary = normalize(bary * (1.0 / wsum));
                const V3 ref = normalize(centre[c] * (1.0 - s.peakRef) + bary * s.peakRef);
                refC[c] = ref;
                // base tangente per l'angolo attorno al centro (detune dei picchi equidistanti)
                const V3 up = std::fabs(ref.z) < 0.9 ? V3 { 0, 0, 1 } : V3 { 1, 0, 0 };
                const V3 e1 = normalize(cross(ref, up)), e2 = cross(ref, e1);

                if (!s.inharmonic) {
                    // armonica: k = 1 + round(dN·(P−1)); accumulo a istogramma (energia), indipendente dall'ordine.
                    // Slot fissi = numero d'armonica: durante l'evoluzione una parziale non salta mai di slot.
                    double bin[kMaxPartials] = {};
                    rawE = 0.0;
                    for (const auto& p : peaks) {
                        const double dN = std::min(1.0, angle(P[p.i], ref) / Rcell[c]);
                        const int k = (int)std::lround(dN * (np - 1));
                        const double w = soft(p.prom, s.peakThresh > 0 ? s.peakThresh : kFlatRelief);
                        bin[k] += w * w; rawE += w * w;
                    }
                    for (int k = 0; k < np; ++k) { r[k] = (float)(k + 1); a[k] = (float)(std::sqrt(bin[k]) * std::pow(k + 1.0, -alpha)); }
                    n = np;
                } else {
                    // inarmonica: r = 2^(ottave·dN); angolo attorno al centro -> detune ±5 cent
                    rawE = 0.0;
                    for (const auto& p : peaks) {
                        const double dN = std::min(1.0, angle(P[p.i], ref) / Rcell[c]);
                        const V3 v = P[p.i];
                        const double th = std::atan2(dot(v, e2), dot(v, e1));
                        const double ratio = std::exp2(s.peakOct * dN + (5.0 * th / M_PI) / 1200.0);
                        const double w = soft(p.prom, s.peakThresh > 0 ? s.peakThresh : kFlatRelief);
                        r[n] = (float)ratio; a[n] = (float)(w * std::pow(ratio, -alpha)); ++n; rawE += w * w;
                    }
                    // battimenti: ogni picco riceve un gemello detunato; detune ∝ rugosità della cella
                    if (s.beating > 0.f) {
                        const int base = n;
                        const double ct = s.beatCents * (0.3 + 0.7 * out.roughN[c]);
                        for (int k = 0; k < base && n < kWindSlot0; ++k) {
                            r[n] = (float)(r[k] * std::exp2(ct / 1200.0));
                            a[n] = a[k] * s.beating;
                            ++n;
                        }
                    }
                }
            }
            // risonatore morfologico (SPEC §5.4): i modi della superficie si mescolano ai picchi con peso Morphology.
            // Armonico: ogni modo va nell'armonica più vicina (energia); inarmonico: rapporti esatti.
            if (s.morphology + s.morphCell[c] > 0.f && !out.windAbs[c] && modValid[c] && modCount[c] > 0 && n > 0) {
                const double mo = std::clamp((double)s.morphology + s.morphCell[c], 0.0, 1.0);
                double ep = 0.0;
                for (int k = 0; k < n; ++k) ep += (double)a[k] * a[k];
                const double kp = std::sqrt((1.0 - mo) / std::max(ep, 1e-12));
                for (int k = 0; k < n; ++k) a[k] = (float)(a[k] * kp);
                double am[kModK], em = 0.0;
                for (int j = 0; j < modCount[c]; ++j) { am[j] = modA[c][j] * std::pow((double)modR[c][j], -alpha); em += am[j] * am[j]; }
                const double km = std::sqrt(mo / std::max(em, 1e-12));
                double amax = 0.0;
                for (int j = 0; j < modCount[c]; ++j) amax = std::max(amax, am[j]);
                for (int j = 0; j < modCount[c]; ++j) {
                    if (am[j] < 1e-3 * amax) continue;                        // modi quasi fermi nel punto di contatto: −60 dB, si scartano
                    const double aj = am[j] * km;
                    if (!s.inharmonic) {
                        const int k = (int)std::lround(modR[c][j]) - 1;
                        if (k >= 0 && k < n) a[k] = (float)std::sqrt((double)a[k] * a[k] + aj * aj);
                    } else if (n < kWindSlot0) { r[n] = modR[c][j]; a[n] = (float)aj; ++n; }
                    else {
                        int w = 0;
                        for (int k = 1; k < n; ++k) if (a[k] < a[w]) w = k;
                        if (aj > a[w]) { r[w] = modR[c][j]; a[w] = (float)aj; }
                    }
                }
                rawE = std::max(rawE, (double)kEnergyFloor * mo);          // i modi bastano a far suonare la cella
            }
            // fondamentale opzionale: rapporto 1 con ampiezza = livello × parziale più forte
            if (s.fundamental > 0.f && n > 0 && !out.windAbs[c]) {
                int has = -1, weakest = 0; float amax = 0.f;
                for (int k = 0; k < n; ++k) {
                    if (std::fabs(r[k] - 1.f) < 1e-3f) has = k;
                    amax = std::max(amax, a[k]);
                    if (a[k] < a[weakest]) weakest = k;
                }
                const float af = s.fundamental * amax;
                if (has >= 0) a[has] = std::max(a[has], af);
                else if (n < kWindSlot0) { r[n] = 1.f; a[n] = af; ++n; }
                else { r[weakest] = 1.f; a[weakest] = af; }
            }
            // ordina per frequenza crescente, normalizza l'energia
            int idx[kMaxPartials];
            for (int k = 0; k < n; ++k) idx[k] = k;
            std::sort(idx, idx + n, [&](int x, int y) { return r[x] < r[y]; });
            double en = 0.0;
            for (int k = 0; k < n; ++k) en += (double)a[idx[k]] * a[idx[k]];
            // energia normalizzata a 1 (il tilt resta relativo), ma scalata da L = √(energia dei picchi / pavimento) ≤ 1:
            // una cella con soli picchi deboli o nascenti resta piano, così la nascita morbida non viene annullata
            const double L = std::min(1.0, std::sqrt(rawE / kEnergyFloor));
            const double gn = L / std::sqrt(std::max(en, 1e-12));
            // parziali negli slot 0..26 (× f0), vento negli slot 27..31 (Hz): una cella che passa da picchi a vento
            // (o viceversa) sfuma tra slot diversi invece di far scivolare un rapporto in Hz verso un'armonica
            const int off = out.windAbs[c] ? kWindSlot0 : 0;
            for (int k = 0; k < kMaxPartials; ++k) { out.ratio[c][k] = 0.f; out.amp[c][k] = 0.f; }
            for (int k = 0; k < n; ++k) {
                const float av = (float)(a[idx[k]] * gn);
                out.ratio[c][off + k] = r[idx[k]];
                out.amp[c][off + k]   = av > 1e-5f ? av : 0.f;               // sotto −100 dB = nulla (niente parziali "fantasma")
            }
            out.nPart[c] = n;
        }

        // ---- eccitatore per cella: continuo / impulsivo (SPEC §5.1) ----
        // Random: ogni regione è impulsiva con probabilità Pulse Probability. La scelta usa la cella con indice minimo
        // della regione (ancora), così resta stabile anche se gli id delle regioni cambiano durante l'evoluzione.
        {
            int anchor[kCells];
            for (int c = 0; c < kCells; ++c) anchor[c] = kCells;
            for (int c = 0; c < kCells; ++c) anchor[out.region[c]] = std::min(anchor[out.region[c]], c);
            for (int c = 0; c < kCells; ++c) {
                if (s.exciter == 0) out.pulse[c] = false;
                else if (s.exciter == 1) out.pulse[c] = true;
                else {
                    uint64_t hs = (uint64_t)s.seed * 0xD1B54A32D192ED03ull + (uint64_t)anchor[out.region[c]] * 0x9E3779B97F4A7C15ull;
                    out.pulse[c] = (splitmix64(hs) >> 11) * (1.0 / 9007199254740992.0) < s.pulseProb;
                }
                if (s.excCell[c] == 1) out.pulse[c] = false;               // override per cella
                else if (s.excCell[c] == 2) out.pulse[c] = true;
            }
        }

        // ---- lettura ad anello -> wavetable (SPEC §5): la forma della montagna diventa forma d'onda ----
        // anello di raggio Ring Radius × raggio della cella attorno al centro di riferimento; altezze del terreno completo
        // -> media tolta -> DFT -> mip-map band-limited (48, 24, 12, 6, 3, 1 armoniche); RMS del livello 0 = 0,707
        for (int c = 0; c < kCells; ++c) {
            out.hasWt[c] = false;
            if (out.windAbs[c]) continue;
            const V3 ref = refC[c];
            const V3 upv = std::fabs(ref.z) < 0.9 ? V3 { 0, 0, 1 } : V3 { 1, 0, 0 };
            const V3 e1 = normalize(cross(ref, upv)), e2 = cross(ref, e1);
            const double rho = std::clamp((double)s.ringRadius, 0.05, 1.0) * Rcell[c];
            double v[kWtN], mean = 0.0, m, f;
            for (int i = 0; i < kWtN; ++i) {
                const double th = 2.0 * M_PI * i / kWtN;
                const V3 p = normalize(ref * std::cos(rho) + (e1 * std::cos(th) + e2 * std::sin(th)) * std::sin(rho));
                sample(rot(p), s, m, f);
                v[i] = (f - fmin) / frange; mean += v[i];
            }
            mean /= kWtN;
            double re[kWtH + 1], im[kWtH + 1], en = 0.0;
            for (int h = 1; h <= kWtH; ++h) {
                double a = 0, b = 0;
                for (int i = 0; i < kWtN; ++i) {
                    const int t = (h * i) & (kWtN - 1);
                    a += (v[i] - mean) * cosT[t]; b += (v[i] - mean) * sinT[t];
                }
                re[h] = a * 2.0 / kWtN; im[h] = b * 2.0 / kWtN;
                en += 0.5 * (re[h] * re[h] + im[h] * im[h]);
            }
            if (en < 1e-10) { for (int h = 1; h <= kWtH; ++h) re[h] = im[h] = 0.0; re[1] = 1.0; en = 0.5; }   // anello piatto: seno
            const double g = 0.7071 / std::sqrt(en);
            for (int L = 0; L < kWtLevels; ++L) {
                const int H = kWtH >> L;
                for (int i = 0; i < kWtN; ++i) {
                    double y = 0.0;
                    for (int h = 1; h <= std::max(1, H); ++h) {
                        const int t = (h * i) & (kWtN - 1);
                        y += re[h] * cosT[t] + im[h] * sinT[t];
                    }
                    out.wt[c][L][i] = (float)(y * g);
                }
            }
            out.hasWt[c] = true;
        }

        regionFusion(s, out);
    }

    // ---- Region Fusion (SPEC §4.2, principio del pianoforte) ----
    // Le celle (non pianura) di una regione condividono l'inviluppo spettrale (formante) e in parte la wavetable,
    // ma tengono i propri picchi: la regione diventa una famiglia di timbri. Peso per cella f = Fusion × (1 − 1/dimensione regione):
    // una montagna isolata (regione di 1 cella) resta con il proprio spettro, cioè sorgente puntiforme.
    // Le voci restano decorrelate (rumore, fase e detune per cella), quindi la regione resta larga.
    // ---- strato di regole (SPEC §4.3): WFC morbido sul grafo delle celle ----
    // 1. il noise suggerisce un tipo per cella (dal picco macro), con peso Influence;
    // 2. frequenze globali dei tipi (Land Mass, Relief) e matrice di adiacenza W (Coherence, Chains, Cliffs);
    // 3. collasso: si fissa la cella a entropia minima, si sceglie il tipo, si propagano i pesi alle vicine;
    // 4. il terreno continuo viene spinto verso l'altezza tipica della tile (Rule Strength), con pesi morbidi
    //    tra centri vicini: i picchi, l'anello e l'evoluzione restano sul campo continuo.
    // WFC morbido (vedi SPEC §4.3); pk0 = picco macro normalizzato di ogni cella a tau = 0
    void collapseTiles(const TerrainSettings& s, const double* pk0)
    {
        const double sea = std::clamp((double)s.sea, 0.0, 0.95);
        uint8_t nType[kCells];
        for (int c = 0; c < kCells; ++c) nType[c] = classify(pk0[c] > sea ? (float)((pk0[c] - sea) / (1.0 - sea)) : 0.f, s);
        // frequenze globali
        const double L = std::clamp((double)s.landMass, 0.0, 1.0), R = std::clamp((double)s.relief, 0.0, 1.0);
        double fq[kNumTypes] = { 1.0 - L, L * 0.45 * (1.0 - R), L * 0.30, L * (0.15 + 0.2 * R), L * (0.10 + 0.25 * R) };
        // matrice di adiacenza
        double W[kNumTypes][kNumTypes];
        for (int a = 0; a < kNumTypes; ++a) for (int b = 0; b < kNumTypes; ++b) W[a][b] = 1.0;
        for (int a = 0; a < kNumTypes; ++a) W[a][a] += 6.0 * s.coherence;
        W[kMountain][kMountain] += 4.0 * s.chains; W[kMountain][kSummit] += 3.0 * s.chains; W[kSummit][kMountain] += 3.0 * s.chains;
        const double cl = 0.05 + 1.5 * s.cliffs;
        W[kMountain][kCanyon] = W[kCanyon][kMountain] = cl; W[kSummit][kCanyon] = W[kCanyon][kSummit] = cl * 0.7;
        W[kPlain][kCanyon] = W[kCanyon][kPlain] = 2.0;                                   // coste
        W[kSummit][kPlain] = W[kPlain][kSummit] = 0.3;                                   // le vette salgono per colline
        W[kHill][kMountain] = W[kMountain][kHill] = 1.5;

        double p[kCells][kNumTypes]; bool done[kCells] = {};
        for (int c = 0; c < kCells; ++c)
            for (int t = 0; t < kNumTypes; ++t) p[c][t] = std::max(1e-9, fq[t]) * std::exp(4.0 * s.influence * (t == nType[c] ? 1.0 : 0.0));
        uint64_t rs = (uint64_t)s.seed * 0xBF58476D1CE4E5B9ull + 0x94D049BB133111EBull;
        auto rnd = [&]() { return (splitmix64(rs) >> 11) * (1.0 / 9007199254740992.0); };
        for (int step = 0; step < kCells; ++step) {
            int best = -1; double be = 1e9;
            for (int c = 0; c < kCells; ++c) {
                if (done[c]) continue;
                double sum = 0, h = 0;
                for (int t = 0; t < kNumTypes; ++t) sum += p[c][t];
                for (int t = 0; t < kNumTypes; ++t) { const double q = p[c][t] / sum; if (q > 0) h -= q * std::log(q); }
                h += 1e-6 * rnd();                                                       // spareggio deterministico
                if (h < be) { be = h; best = c; }
            }
            double sum = 0; for (int t = 0; t < kNumTypes; ++t) sum += p[best][t];
            double u = rnd() * sum; int pick = kNumTypes - 1;
            for (int t = 0; t < kNumTypes; ++t) { u -= p[best][t]; if (u <= 0) { pick = t; break; } }
            tileCache[best] = (uint8_t)pick; done[best] = true;
            for (int k = 0; k < nNeigh[best]; ++k) {
                const int v = neigh[best][k];
                if (!done[v]) for (int t = 0; t < kNumTypes; ++t) p[v][t] *= W[pick][t];
            }
        }
    }

    // ---- evoluzione delle tile nel tempo (SPEC §3.5) ----
    // generazione n = floor(tau / kTileStep); ogni passo, per cella (dado = hash(seed, n, c)):
    //   deriva    : la cella prende il tipo della vicina "a monte" rispetto a una rotazione globale (asse dal seed):
    //               le regioni scorrono sulla sfera, i confini migrano (prob. ∝ Drift)
    //   erosione  : un tipo ≥ Hill con ≥ 2 vicine più basse scende di uno   (prob. ∝ Erosion)
    //   tettonica : Plain..Mountain accanto a Mountain/Summit sale; raro sollevamento spontaneo (prob. ∝ Tectonics)
    //   mare      : pianura costiera sommersa / canyon con ≥ 3 vicine di terra emerge (prob. ∝ Drift)
    // Ritorna frac ∈ [0,1): smoothstep della posizione tra la generazione n (caA) e n+1 (caB).
    double evolveTiles(const TerrainSettings& s)
    {
        const double ev = s.erosion, tc = s.tectonics, dr = s.drift;
        if (caKeyE != ev || caKeyT != tc || caKeyD != dr || caSeed != tileStamp) {
            caKeyE = ev; caKeyT = tc; caKeyD = dr; caSeed = tileStamp; caGen = -1;
            // asse di deriva dal seed; per ogni cella la vicina a monte (opposta alla velocità ω × p)
            uint64_t h = (uint64_t)s.seed * 0x2545F4914F6CDD1Dull + 7;
            auto r = [&]() { return (splitmix64(h) >> 11) * (2.0 / 9007199254740992.0) - 1.0; };
            V3 ax { r(), r(), r() }; if (len(ax) < 1e-6) ax = { 0, 0, 1 }; ax = normalize(ax);
            for (int c = 0; c < kCells; ++c) {
                const V3 v = cross(ax, centre[c]);
                int best = -1; double bd = 0.0;
                for (int k = 0; k < nNeigh[c]; ++k) {
                    const double dd = -dot(centre[neigh[c][k]] - centre[c], v);
                    if (dd > bd) { bd = dd; best = neigh[c][k]; }
                }
                upstream[c] = best;
            }
        }
        const double g = std::max(0.0, s.tau) / kTileStep;
        const int64_t n = (int64_t)std::floor(g);
        if (caGen < 0 || n < caGen) { std::memcpy(caA, tileCache, kCells); caGen = 0; caStep(s, caA, caB, 0); }
        while (caGen < n) { std::memcpy(caA, caB, kCells); ++caGen; caStep(s, caA, caB, caGen); }
        const double f = g - (double)n;
        return f * f * (3.0 - 2.0 * f);
    }
    void caStep(const TerrainSettings& s, const uint8_t* a, uint8_t* b, int64_t gen) const
    {
        const double pD = 0.6 * s.drift, pE = 0.3 * s.erosion, pT = 0.25 * s.tectonics, pS = 0.1 * s.drift, pV = 0.02 * s.tectonics;
        for (int c = 0; c < kCells; ++c) {
            uint64_t h = (uint64_t)s.seed * 0x9E3779B97F4A7C15ull ^ (uint64_t)gen * 0xD1B54A32D192ED03ull ^ (uint64_t)(c + 1) * 0xBF58476D1CE4E5B9ull;
            const double u = (splitmix64(h) >> 11) * (1.0 / 9007199254740992.0);
            const int t = a[c];
            int lower = 0, high = 0, land = 0, sea = 0;
            for (int k = 0; k < nNeigh[c]; ++k) {
                const int v = a[neigh[c][k]];
                lower += v < t; high += v >= kMountain; land += v != kCanyon; sea += v == kCanyon;
            }
            int nt = t;
            double acc = 0.0;
            if (upstream[c] >= 0 && a[upstream[c]] != t && u < (acc += pD)) nt = a[upstream[c]];
            else if (t >= kHill && lower >= 2 && u < (acc += pE)) nt = t - 1;
            else if (t >= kPlain && t <= kMountain && high >= 1 && u < (acc += pT)) nt = t + 1;
            else if (t == kPlain && sea >= 1 && u < (acc += pS)) nt = kCanyon;
            else if (t == kCanyon && land >= 3 && u < (acc += pS)) nt = kPlain;
            else if (t >= kPlain && t <= kHill && u < (acc += pV)) nt = t + 1;
            b[c] = (uint8_t)nt;
        }
    }

    void applyRules(const TerrainSettings& s, CellData& out, double mmin, double mmax, double frac)
    {
        for (int i = 0; i < kSamples; ++i) hb[i] = 0.0;
        const double sea = std::clamp((double)s.sea, 0.0, 0.95);
        const double range = std::max(1e-9, mmax - mmin);
        if (s.ruleStrength <= 0.f) return;

        // altezza tipica di ogni tipo (centro del suo range sopra il mare; canyon sotto il mare)
        double target[kNumTypes];
        target[kCanyon] = std::max(0.0, sea - 0.15);
        for (int t = kPlain; t < kNumTypes; ++t) target[t] = sea + 0.5 * (s.typeMin[t] + s.typeMax[t]) * (1.0 - sea);
        const double S = std::clamp((double)s.ruleStrength, 0.0, 1.0);
        // la normalizzazione resta quella originale: tile e noise stanno entrambi in 0..1, quindi la miscela anche
        // (rinormalizzare stirerebbe le altezze e sposterebbe i tipi)
        for (int i = 0; i < kSamples; ++i) {
            double b = 0.0;
            for (int k = 0; k < 7; ++k) {
                const int c = ti[(size_t)i * 7 + k];
                b += tw[(size_t)i * 7 + k] * ((1.0 - frac) * target[caA[c]] + frac * target[caB[c]]);
            }
            const double hn = (hm[i] - mmin) / range;
            const double delta = S * (b - hn) * range;                                   // in unità grezze
            hm[i] += delta; hb[i] = delta;     // SOLO il macro: volume e tipo seguono le tile; picchi e timbro restano del noise
        }
    }

    // ---- template di regione per Region Fusion: "strumento" generato dalle regole ----
    // parziali comuni scelte dal tipo della regione e dal seed (stabili, caratteristiche), non medie delle celle
    void regionTemplate(const TerrainSettings& s, int type, uint64_t key, float* r, float* e, int& n) const
    {
        uint64_t h = key;
        auto rnd = [&]() { return (splitmix64(h) >> 11) * (1.0 / 9007199254740992.0); };
        const int np = std::clamp(s.partials, 1, kWindSlot0);
        double lo = 0.0, hi = 0.4;                                                       // frazione del range
        if (type == kMountain) { lo = 0.2; hi = 0.7; } else if (type >= kSummit) { lo = 0.4; hi = 1.0; }
        n = 3 + (int)(rnd() * 4);                                                        // 3..6 parziali comuni
        for (int k = 0; k < n; ++k) {
            const double u = lo + (hi - lo) * rnd();
            r[k] = s.inharmonic ? (float)std::exp2(s.peakOct * u) : (float)(1 + std::lround(u * (np - 1)));
            e[k] = (float)(0.3 + 0.7 * rnd());
        }
    }

    void regionFusion(const TerrainSettings& s, CellData& out)
    {
        if (s.fusion <= 0.f) return;
        int cnt[kCells] = {};
        for (int c = 0; c < kCells; ++c) if (!out.windAbs[c]) ++cnt[out.region[c]];

        // energia originale di ogni cella (da conservare)
        double Ec[kCells];
        for (int c = 0; c < kCells; ++c) { Ec[c] = 0; for (int k = 0; k < kWindSlot0; ++k) Ec[c] += (double)out.amp[c][k] * out.amp[c][k]; }

        // Terza versione. Ogni cella TIENE le proprie parziali e AGGIUNGE le parziali comuni della regione
        // ("accordo" della regione), con energia f rispetto alle proprie:
        //   energia = proprie + f · comuni, poi normalizzata all'energia originale della cella.
        // f = 1 → metà energia propria, metà comune: timbri diversi con caratteristiche comuni.
        // (v1 sostituiva le parziali → celle identiche; v2 fondeva solo l'inviluppo → con 2–3 picchi per cella
        //  la normalizzazione annullava l'effetto, inudibile.)
        struct Pt { float r; double e; };
        auto addPt = [](std::vector<Pt>& v, float r, double e) {
            for (auto& p : v) if (std::fabs(p.r / r - 1.f) < 0.005f) { p.e += e; return; }
            v.push_back({ r, e });
        };
        int anchorR[kCells];
        for (int c = 0; c < kCells; ++c) anchorR[c] = kCells;
        for (int c = 0; c < kCells; ++c) anchorR[out.region[c]] = std::min(anchorR[out.region[c]], c);
        for (int c = 0; c < kCells; ++c) {
            if (out.windAbs[c] || Ec[c] <= 0) continue;
            const int r = out.region[c];
            const double f = s.fusion * (1.0 - 1.0 / std::max(1, cnt[r]));
            if (f <= 0) continue;
            // parziali comuni = template della regione (tipo + seed + cella-ancora), energia totale 1
            std::vector<Pt> com;
            {
                float tr[8], te[8]; int tn = 0;
                regionTemplate(s, out.type[c], (uint64_t)s.seed * 0x9E3779B97F4A7C15ull + (uint64_t)anchorR[r] * 0xD6E8FEB86659FD93ull, tr, te, tn);
                for (int k = 0; k < tn; ++k) com.push_back({ tr[k], (double)te[k] });
            }
            double ce = 0; for (const auto& p : com) ce += p.e;
            std::vector<Pt> mix;
            for (int k = 0; k < kWindSlot0; ++k) if (out.amp[c][k] > 0) addPt(mix, out.ratio[c][k], (double)out.amp[c][k] * out.amp[c][k] / Ec[c]);
            for (const auto& p : com) addPt(mix, p.r, f * p.e / std::max(1e-12, ce));
            if (!s.inharmonic) {
                // armonica: slot fissi = numero d'armonica
                double e2 = 0, slot[kWindSlot0] = {};
                for (const auto& p : mix) { const int k = std::clamp((int)std::lround(p.r) - 1, 0, kWindSlot0 - 1); slot[k] += p.e; e2 += p.e; }
                const double g = e2 > 0 ? Ec[c] / e2 : 0.0;
                for (int k = 0; k < kWindSlot0; ++k) { out.amp[c][k] = (float)std::sqrt(slot[k] * g); out.ratio[c][k] = (float)(k + 1); }
            } else {
                std::sort(mix.begin(), mix.end(), [](const Pt& x, const Pt& y) { return x.e > y.e; });
                if ((int)mix.size() > kWindSlot0) mix.resize(kWindSlot0);
                std::sort(mix.begin(), mix.end(), [](const Pt& x, const Pt& y) { return x.r < y.r; });
                double e2 = 0; for (const auto& p : mix) e2 += p.e;
                const double g = e2 > 0 ? Ec[c] / e2 : 0.0;
                for (int k = 0; k < kWindSlot0; ++k) {
                    out.ratio[c][k] = k < (int)mix.size() ? mix[k].r : 0.f;
                    out.amp[c][k]   = k < (int)mix.size() ? (float)std::sqrt(mix[k].e * g) : 0.f;
                }
                out.nPart[c] = (int)mix.size();
            }
        }

        // wavetable: template = wavetable della cella più alta della regione ("punto di riferimento").
        // (la media delle wavetable si annullava in parte: forme diverse, fasi diverse → corpo sottile)
        int land[kCells];
        for (int r = 0; r < kCells; ++r) land[r] = -1;
        for (int c = 0; c < kCells; ++c) if (out.hasWt[c]) { const int r = out.region[c]; if (land[r] < 0 || out.peak[c] > out.peak[land[r]]) land[r] = c; }
        int wcnt[kCells] = {};
        for (int c = 0; c < kCells; ++c) if (out.hasWt[c]) ++wcnt[out.region[c]];
        regWt.assign((size_t)kCells * kWtLevels * kWtN, 0.f);
        for (int r = 0; r < kCells; ++r) if (land[r] >= 0)
            for (int L = 0; L < kWtLevels; ++L) for (int i = 0; i < kWtN; ++i) regWt[((size_t)r * kWtLevels + L) * kWtN + i] = out.wt[land[r]][L][i];
        for (int c = 0; c < kCells; ++c) {
            if (!out.hasWt[c]) continue;
            const int r = out.region[c];
            if (land[r] < 0 || land[r] == c) continue;
            const double f = 0.5 * s.fusion * (1.0 - 1.0 / std::max(1, wcnt[r]));   // corpo: al massimo metà
            if (f <= 0) continue;
            for (int L = 0; L < kWtLevels; ++L) for (int i = 0; i < kWtN; ++i)
                out.wt[c][L][i] = (float)((1.0 - f) * out.wt[c][L][i] + f * regWt[((size_t)r * kWtLevels + L) * kWtN + i]);
            double e = 0; for (int i = 0; i < kWtN; ++i) e += (double)out.wt[c][0][i] * out.wt[c][0][i];
            const double rms = std::sqrt(e / kWtN);
            if (rms > 1e-9) { const float g = (float)(0.7071 / rms); for (int L = 0; L < kWtLevels; ++L) for (int i = 0; i < kWtN; ++i) out.wt[c][L][i] *= g; }
        }
    }

    bool modalBacklog() const { return modPending; }                     // celle con modi ancora da ricalcolare
    // per la GUI (solo dal thread del worker, subito dopo compute): altezze complete dei campioni
    const std::vector<double>& sampleHeights() const { return hf; }

    // ---- risonatore morfologico (SPEC §5.4, BIBLIOGRAFIA §M) ----
    // La cella come membrana: ≤ kModN campioni (sottocampionati), grafo dei 6 vicini più prossimi.
    // Rigidezza k_ij = (1 + 3·g_ij)/d_ij² (g = salto d'altezza relativo: il ripido è rigido), massa m_i = 0,5 + 1,5·h_i
    // (le cime pesano), bordo vincolato a terra (molla verso zero per i nodi oltre 0,8·raggio). Si risolve
    // M^−½ K M^−½ v = λ v (Householder + QL), modi u = M^−½ v. Rapporti √(λ_j/λ_1); ampiezze |u_j(punto più alto)|
    // (van den Doel & Pai 1998: il timbro dipende dal punto di contatto).
    static constexpr int kModN = 48, kModK = 16;
    std::vector<int> modIdx[kCells];
    float modH[kCells][kModN] = {};
    float modR[kCells][kModK] = {}, modA[kCells][kModK] = {};
    int   modCount[kCells] = {};
    bool  modValid[kCells] = {};
    int   modCursor = 0;
    bool  modPending = false;
    int   modFail = 0, modNonPos = 0;                                      // diagnostica (test_core)

    void buildModalSubsample()
    {
        for (int c = 0; c < kCells; ++c) {
            modIdx[c].clear();
            const int n = (int)cellSamples[c].size();
            const int stride = std::max(1, (n + kModN - 1) / kModN);
            for (int k = 0; k < n && (int)modIdx[c].size() < kModN; k += stride) modIdx[c].push_back(cellSamples[c][k]);
            modValid[c] = false;
        }
    }

    // a (n×n, righe di lunghezza kModN) simmetrica -> d autovalori, a colonne = autovettori (Numerical Recipes tred2 + tqli)
    static void eigSym(int n, double a[][kModN], double* d)
    {
        double e[kModN] = {};
        for (int i = n - 1; i > 0; --i) {
            const int l = i - 1;
            double h = 0.0, scale = 0.0;
            if (l > 0) {
                for (int k = 0; k <= l; ++k) scale += std::fabs(a[i][k]);
                if (scale == 0.0) e[i] = a[i][l];
                else {
                    for (int k = 0; k <= l; ++k) { a[i][k] /= scale; h += a[i][k] * a[i][k]; }
                    double f = a[i][l];
                    double g = f >= 0.0 ? -std::sqrt(h) : std::sqrt(h);
                    e[i] = scale * g; h -= f * g; a[i][l] = f - g; f = 0.0;
                    for (int j = 0; j <= l; ++j) {
                        a[j][i] = a[i][j] / h;
                        g = 0.0;
                        for (int k = 0; k <= j; ++k) g += a[j][k] * a[i][k];
                        for (int k = j + 1; k <= l; ++k) g += a[k][j] * a[i][k];
                        e[j] = g / h; f += e[j] * a[i][j];
                    }
                    const double hh = f / (h + h);
                    for (int j = 0; j <= l; ++j) {
                        f = a[i][j]; e[j] = g = e[j] - hh * f;
                        for (int k = 0; k <= j; ++k) a[j][k] -= (f * e[k] + g * a[i][k]);
                    }
                }
            } else e[i] = a[i][l];
            d[i] = h;
        }
        d[0] = 0.0; e[0] = 0.0;
        for (int i = 0; i < n; ++i) {
            const int l = i - 1;
            if (d[i] != 0.0) {
                for (int j = 0; j <= l; ++j) {
                    double g = 0.0;
                    for (int k = 0; k <= l; ++k) g += a[i][k] * a[k][j];
                    for (int k = 0; k <= l; ++k) a[k][j] -= g * a[k][i];
                }
            }
            d[i] = a[i][i]; a[i][i] = 1.0;
            for (int j = 0; j <= l; ++j) a[j][i] = a[i][j] = 0.0;
        }
        // tqli
        for (int i = 1; i < n; ++i) e[i - 1] = e[i];
        e[n - 1] = 0.0;
        for (int l = 0; l < n; ++l) {
            int iter = 0, m;
            do {
                for (m = l; m < n - 1; ++m) {
                    const double dd = std::fabs(d[m]) + std::fabs(d[m + 1]);
                    if (std::fabs(e[m]) <= 1e-13 * dd) break;
                }
                if (m != l) {
                    if (iter++ == 60) break;
                    double g = (d[l + 1] - d[l]) / (2.0 * e[l]);
                    double r = std::hypot(g, 1.0);
                    g = d[m] - d[l] + e[l] / (g + (g >= 0.0 ? std::fabs(r) : -std::fabs(r)));
                    double s = 1.0, c = 1.0, p = 0.0;
                    int i;
                    for (i = m - 1; i >= l; --i) {
                        double f = s * e[i];
                        const double b = c * e[i];
                        e[i + 1] = (r = std::hypot(f, g));
                        if (r == 0.0) { d[i + 1] -= p; e[m] = 0.0; break; }
                        s = f / r; c = g / r; g = d[i + 1] - p; r = (d[i] - g) * s + 2.0 * c * b;
                        d[i + 1] = g + (p = s * r); g = c * r - b;
                        for (int k = 0; k < n; ++k) {
                            f = a[k][i + 1];
                            a[k][i + 1] = s * a[k][i] + c * f;
                            a[k][i] = c * a[k][i] - s * f;
                        }
                    }
                    if (r == 0.0 && i >= l) continue;
                    d[l] -= p; e[l] = g; e[m] = 0.0;
                }
            } while (m != l);
        }
    }

    void modalCell(int c, const double* hn)
    {
        const std::vector<int>& id = modIdx[c];
        const int n = (int)id.size();
        modValid[c] = true; modCount[c] = 0;
        if (n < 8) return;
        double hlo = 1e9, hhi = -1e9;
        for (int k = 0; k < n; ++k) { hlo = std::min(hlo, hn[k]); hhi = std::max(hhi, hn[k]); }
        const double hr = std::max(1e-6, hhi - hlo);
        // vicini: 6 più prossimi nel sottocampione (simmetrizzati)
        static thread_local double K[kModN][kModN];
        for (int i = 0; i < n; ++i) for (int j = 0; j < n; ++j) K[i][j] = 0.0;
        double gmax = 1e-9;
        int nb[kModN][6]; double nd[kModN][6];
        for (int i = 0; i < n; ++i) {
            for (int q = 0; q < 6; ++q) { nb[i][q] = -1; nd[i][q] = 1e9; }
            for (int j = 0; j < n; ++j) {
                if (j == i) continue;
                const double d = angle(P[id[i]], P[id[j]]);
                if (d < nd[i][5]) {
                    int q = 5;
                    while (q > 0 && nd[i][q - 1] > d) { nd[i][q] = nd[i][q - 1]; nb[i][q] = nb[i][q - 1]; --q; }
                    nd[i][q] = d; nb[i][q] = j;
                }
            }
            for (int q = 0; q < 6; ++q) if (nb[i][q] >= 0) gmax = std::max(gmax, std::fabs(hn[i] - hn[nb[i][q]]));
        }
        for (int i = 0; i < n; ++i)
            for (int q = 0; q < 6; ++q) {
                const int j = nb[i][q];
                if (j < 0) continue;
                const double d = std::max(1e-4, nd[i][q]);
                const double kij = (1.0 + 3.0 * std::fabs(hn[i] - hn[j]) / gmax) / (d * d);
                if (K[i][j] == 0.0) { K[i][j] = K[j][i] = -kij; K[i][i] += kij; K[j][j] += kij; }
            }
        // bordo vincolato: molla verso terra per i nodi esterni
        double kmean = 0.0;
        for (int i = 0; i < n; ++i) kmean += K[i][i];
        kmean /= n;
        for (int i = 0; i < n; ++i) if (angle(P[id[i]], centre[c]) > 0.8 * Rcell[c]) K[i][i] += kmean;
        double msq[kModN];
        for (int i = 0; i < n; ++i) msq[i] = 1.0 / std::sqrt(0.5 + 1.5 * (hn[i] - hlo) / hr);
        for (int i = 0; i < n; ++i) for (int j = 0; j < n; ++j) K[i][j] *= msq[i] * msq[j];
        double lam[kModN];
        eigSym(n, K, lam);
        for (int i = 0; i < n; ++i) if (!std::isfinite(lam[i])) { ++modFail; return; }   // autovalori non validi: cella senza modi
        int ord[kModN];
        for (int i = 0; i < n; ++i) ord[i] = i;
        std::sort(ord, ord + n, [&](int x, int y) { return lam[x] < lam[y]; });
        int top = 0;
        for (int i = 1; i < n; ++i) if (hn[i] > hn[top]) top = i;
        const double l1 = std::max(1e-12, lam[ord[0]]);
        if (lam[ord[0]] <= 0.0) ++modNonPos;                                // diagnostica: dovrebbe essere definita positiva
        const int K2 = std::min(kModK, n);
        for (int j = 0; j < K2; ++j) {
            const double lj = std::max(l1, lam[ord[j]]);
            modR[c][j] = (float)std::sqrt(lj / l1);
            modA[c][j] = (float)(std::fabs(K[top][ord[j]]) * msq[top]);   // u = M^−½ v nel punto più alto
            if (!std::isfinite(modR[c][j]) || !std::isfinite(modA[c][j])) { ++modFail; modCount[c] = 0; return; }
        }
        modCount[c] = K2;
    }

    // ricalcola i modi delle celle cambiate (altezze del sottocampione), al massimo 'budget' celle per chiamata
    void updateModes(double fmin, double frange, int budget)
    {
        int done = 0;
        bool pending = false;
        const int start = modCursor;                                      // l'inizio non deve spostarsi durante il giro
        for (int q = 0; q < kCells; ++q) {
            const int c = (start + q) % kCells;
            const std::vector<int>& id = modIdx[c];
            double hn[kModN];
            double dmax = 0.0;
            for (int k = 0; k < (int)id.size(); ++k) { hn[k] = (hf[id[k]] - fmin) / frange; dmax = std::max(dmax, std::fabs(hn[k] - modH[c][k])); }
            if (modValid[c] && dmax < 1e-6) continue;                     // esatto: il risultato non dipende dalla storia
            if (done >= budget) { pending = true; continue; }
            for (int k = 0; k < (int)id.size(); ++k) modH[c][k] = (float)hn[k];
            modalCell(c, hn);
            ++done;
            modCursor = (c + 1) % kCells;
        }
        modPending = pending;
    }

private:
    Perlin3 noise;
    std::vector<V3> P, T1, T2;
    std::vector<int> cellOf;
    std::vector<double> hm, hf, grad;
    int count[kCells] = {};
    int nNeigh[kCells] = {}, neigh[kCells][kMaxNeigh] = {};
    static constexpr double kRho = 4.0 * M_PI / 180.0;   // raggio dell'intorno per i picchi
    static constexpr double kFlatRelief = 0.05;          // sotto questo dislivello la cella è "piatta"
    static constexpr double kEnergyFloor = 0.01;         // ≈ un picco di prominenza 0,1 a piena energia
    double cosT[kWtN] = {}, sinT[kWtN] = {};             // tabelle per DFT / sintesi della wavetable
    std::vector<double> regE;                            // Region Fusion: energie per regione e slot
    std::vector<float> regWt;                            // Region Fusion: wavetable di riferimento per regione
    std::vector<float> tw; std::vector<int> ti;          // strato di regole: pesi campione -> celle vicine
    std::vector<double> hb;                              // bias delle tile per campione (solo macro)
    bool tilesValid = false; TerrainSettings tileKey; uint8_t tileCache[kCells] = {};
    static constexpr double kTileStep = 10.0;            // tau tra due generazioni dell'automa delle tile
    uint8_t caA[kCells] = {}, caB[kCells] = {}; int upstream[kCells] = {}; int64_t caGen = -1; uint64_t tileStamp = 0, caSeed = ~0ull;
    double caKeyE = -1, caKeyT = -1, caKeyD = -1;
    static bool sameExceptTau(const TerrainSettings& a, const TerrainSettings& b)
    {
        bool same = a.seed == b.seed && a.octaves == b.octaves && a.scale == b.scale && a.rough == b.rough && a.ridged == b.ridged
                 && a.sea == b.sea && a.rotAzDeg == b.rotAzDeg && a.rotElDeg == b.rotElDeg && a.influence == b.influence
                 && a.landMass == b.landMass && a.relief == b.relief && a.coherence == b.coherence && a.chains == b.chains && a.cliffs == b.cliffs;
        for (int t = 0; t < kNumTypes; ++t) same = same && a.typeMin[t] == b.typeMin[t] && a.typeMax[t] == b.typeMax[t];
        return same;
    }
    V3 centre[kCells];
    double Rcell[kCells] = {};
    std::vector<int> cellSamples[kCells];
    std::vector<int> nbStart, nbIdx;

    static uint8_t classify(float h, const TerrainSettings& s)
    {
        if (h <= 0.f) return kCanyon;
        int best = -1;
        for (int t = kPlain; t < kNumTypes; ++t)
            if (h >= s.typeMin[t] && h <= s.typeMax[t]) best = t;          // sovrapposizione: vince il più alto
        if (best >= 0) return (uint8_t)best;
        float bd = 1e9f;                                                    // buco: range più vicino
        for (int t = kPlain; t < kNumTypes; ++t) {
            const float d = h < s.typeMin[t] ? s.typeMin[t] - h : h - s.typeMax[t];
            if (d < bd) { bd = d; best = t; }
        }
        return (uint8_t)best;
    }

    // ---- tettonica procedurale (ispirata a Cortial et al. 2019, BIBLIOGRAFIA C7) ----
    // placche = regioni di Voronoi di centri che ruotano attorno al proprio polo di Eulero.
    // Il terreno di base è "trasportato" dalla placca; sui fronti convergenti si solleva una catena,
    // su quelli divergenti si apre un rift. Tutto è funzione di tau, quindi riproducibile.
    static constexpr int kMaxPlates = 16;
    // velocità di base (rallentate dopo il primo ascolto: troppo "scattoso")
    static constexpr double kPlateW  = 0.006;    // rad/s di tau a Tectonics = 1
    static constexpr double kDriftV  = 0.015;    // unità di noise/s di tau a Drift = 1
    static constexpr double kErodeK  = 0.003;    // costante di diffusione a Erosion = 1
    int nPl = 0;
    V3 plC[kMaxPlates], plA[kMaxPlates];        // centro a tau, asse del polo di Eulero
    double plW[kMaxPlates] = {};                // velocità angolare (rad/s di tau)
    V3 driftV[8];                               // direzione della deriva per ottava

    void setupPlates(const TerrainSettings& s)
    {
        uint64_t st = (uint64_t)s.seed * 0xA24BAED4963EE407ull + 0x9E3779B97F4A7C15ull;
        auto rnd = [&]() { return (splitmix64(st) >> 11) * (1.0 / 9007199254740992.0); };
        auto rndDir = [&]() {
            const double z = 2.0 * rnd() - 1.0, ph = 2.0 * M_PI * rnd(), r = std::sqrt(std::max(0.0, 1.0 - z * z));
            return V3 { r * std::cos(ph), r * std::sin(ph), z };
        };
        nPl = std::clamp(s.plates, 2, kMaxPlates);
        const double wMax = kPlateW * s.tectonics;  // rad per secondo di tau
        for (int k = 0; k < nPl; ++k) {
            const V3 c0 = rndDir();
            plA[k] = rndDir();
            plW[k] = (2.0 * rnd() - 1.0) * wMax;
            plC[k] = rotateAxis(c0, plA[k], plW[k] * s.tau);
        }
        for (int o = 0; o < 8; ++o) driftV[o] = rndDir();
    }

    void sample(V3 q, const TerrainSettings& s, double& macro, double& full) const
    {
        if (s.tectonics <= 0.f || s.tau == 0.0) { field(q, s, macro, full); return; }
        // le due placche più vicine
        int k1 = 0, k2 = 1; double d1 = -2, d2 = -2;
        for (int k = 0; k < nPl; ++k) {
            const double d = dot(q, plC[k]);
            if (d > d1) { d2 = d1; k2 = k1; d1 = d; k1 = k; }
            else if (d > d2) { d2 = d; k2 = k; }
        }
        // terreno trasportato: si campiona nella posizione "a riposo" di ciascuna placca, con fusione morbida al confine
        double m1, f1, m2, f2;
        field(rotateAxis(q, plA[k1], -plW[k1] * s.tau), s, m1, f1);
        field(rotateAxis(q, plA[k2], -plW[k2] * s.tau), s, m2, f2);
        const double delta = d1 - d2;                               // ≥ 0, 0 sul confine
        const double w1 = 1.0 / (1.0 + std::exp(-delta * 60.0));    // 0,5 sul confine
        macro = w1 * m1 + (1.0 - w1) * m2;
        full  = w1 * f1 + (1.0 - w1) * f2;
        // sollevamento / rift: componente della velocità relativa lungo la normale al confine
        const V3 v1 = cross(plA[k1], q) * plW[k1], v2 = cross(plA[k2], q) * plW[k2];
        V3 n = plC[k2] - plC[k1]; n = n - q * dot(q, n);
        const double ln = len(n);
        if (ln > 1e-9) {
            n = n * (1.0 / ln);
            const double conv = dot(v1 - v2, n) / std::max(1e-9, 2.0 * kPlateW * s.tectonics);   // ~ -1..1
            const double band = std::exp(-(delta / 0.06) * (delta / 0.06));
            // il rilievo cresce con lo spostamento accumulato (~0,1 rad): niente catene istantanee a tau ≈ 0
            const double grow = std::min(1.0, std::fabs(s.tau) * kPlateW * s.tectonics / 0.1);
            const double up = (conv > 0 ? 0.6 * conv : 0.3 * conv) * band * s.tectonics * grow;
            macro += up; full += up;
        }
    }

    // macro = prime kMacroOct ottave, full = tutte; stessa normalizzazione, quindi micro = full − macro
    // deriva: ogni ottava scorre nel dominio del noise (morph); erosione: le ottave alte si attenuano
    // come in una diffusione, ampiezza × exp(−k·tau·4^o)
    void field(V3 q, const TerrainSettings& s, double& macro, double& full) const
    {
        double f = 0.9 / std::max(0.05f, s.scale), a = 1.0, nrm = 0.0, w = 1.0;
        double fbM = 0, riM = 0, fbA = 0, riA = 0;
        const double gain = 0.3 + 0.4 * s.rough;
        const double dr = kDriftV * s.drift * s.tau;
        const double ek = kErodeK / 16.0 * s.erosion * s.tau;
        double e4 = 1.0;
        for (int o = 0; o < s.octaves; ++o) {
            const double off = 17.31 * o;                       // decorrela le ottave
            const V3 dv = driftV[o & 7] * dr;
            const double n = noise(q.x * f + off + dv.x, q.y * f - off + dv.y, q.z * f + 0.5 * off + dv.z);
            const double ae = a * std::exp(-ek * e4);           // ampiezza erosa
            double r = 1.0 - std::fabs(n); r *= r; r *= w;      // ridged multifractal
            w = std::clamp(r * 2.0, 0.0, 1.0);
            fbA += ae * n; riA += ae * r;
            if (o < kMacroOct) { fbM += ae * n; riM += ae * r; }
            nrm += a; a *= gain; f *= 2.0; e4 *= 4.0;
        }
        const double rd = s.ridged;
        macro = (1.0 - rd) * (fbM / nrm * 0.5 + 0.5) + rd * riM / nrm;
        full  = (1.0 - rd) * (fbA / nrm * 0.5 + 0.5) + rd * riA / nrm;
    }
};

} // namespace geo
