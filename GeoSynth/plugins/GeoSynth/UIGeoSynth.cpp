// GeoSynth — GUI, fase 1 (SPEC §10): pianeta (globo / mappa), cella o regione, controlli a schede G·L·T·W·P.
// Sola visualizzazione + controlli: l'editing del terreno (pennelli, override per regione/cella) è la fase 2.
// Grafica vettoriale NanoVG. I punti sono i 20480 campioni del terreno, raggruppati per colore (pochi fill per frame).
// Il motore si legge per accesso diretto: istantanea del terreno dal worker, energia e raffiche dall'audio (senza lock).
#include "DistrhoUI.hpp"
#include "Engine.h"
#include <cstdio>
#include <cstring>
#include <cmath>
#include <vector>
#include <algorithm>

START_NAMESPACE_DISTRHO

geo::Engine* geoEngineFromPlugin(void* plugin);   // PluginGeoSynth.cpp

namespace {
using geo::V3;
constexpr int   kW = 1200, kH = 800;
constexpr float kViewH = 560.f;                         // altezza dei due pannelli di vista
constexpr float kTabY = 564.f, kTabH = 24.f;
constexpr float kSlY = 596.f, kSlRowH = 33.f, kSlColW = 296.f;
constexpr int   kSlRows = 6;
constexpr int   kShades = 12;
constexpr int   kBins = geo::kNumTypes * kShades;
const char kGroups[5] = { 'G', 'L', 'T', 'W', 'P' };
const char* const kGroupNames[5] = { "G  globali", "L  locali", "T  tempo", "W  vento", "P  esecuzione" };
const int kGroupRGB[5][3] = { { 120, 170, 230 }, { 150, 200, 120 }, { 230, 180, 90 }, { 150, 210, 230 }, { 220, 130, 150 } };
// colori per tipo: Canyon (mare), Pianura, Collina, Montagna, Vetta
const int kTypeRGB[geo::kNumTypes][3] = { { 40, 70, 140 }, { 115, 150, 80 }, { 160, 140, 85 }, { 140, 115, 100 }, { 225, 228, 235 } };

inline float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
inline V3 tangentA(V3 C) { const V3 ref = std::fabs(C.z) < 0.9 ? V3 { 0, 0, 1 } : V3 { 1, 0, 0 }; return geo::normalize(geo::cross(C, ref)); }

float toNorm(int i, float v)
{
    const geo::ParamDef& d = geo::kDefs[i];
    v = clampf(v, d.min, d.max);
    if (d.log) return std::log(v / d.min) / std::log(d.max / d.min);
    return (v - d.min) / std::max(1e-9f, d.max - d.min);
}
float fromNorm(int i, float n)
{
    const geo::ParamDef& d = geo::kDefs[i];
    n = clampf(n, 0.f, 1.f);
    float v = d.log ? d.min * std::pow(d.max / d.min, n) : d.min + n * (d.max - d.min);
    if (d.integer || d.boolean) v = std::round(v);
    return clampf(v, d.min, d.max);
}
} // namespace

class UIGeoSynth : public UI {
public:
    UIGeoSynth() : UI(DISTRHO_UI_DEFAULT_WIDTH, DISTRHO_UI_DEFAULT_HEIGHT)
    {
        // finestra ridimensionabile: il disegno è fatto su 1200×800 e scalato (proporzioni bloccate)
        setGeometryConstraints(kW * 3 / 4, kH * 3 / 4, true, false);
        loadSharedResources();
        eng = geoEngineFromPlugin(getPluginInstancePointer());
        for (int i = 0; i < geo::kNumParams; ++i) {
            values[i] = geo::kDefs[i].def;
            groupOf[i] = -1;
            for (int g = 0; g < 5; ++g) if (geo::kDefs[i].name[0] == kGroups[g]) groupOf[i] = g;
        }
        gridOk = grid.build();
        if (gridOk) buildGeometry();
    }

protected:
    void parameterChanged(uint32_t i, float v) override
    {
        if (i >= (uint32_t)geo::kNumParams) return;
        values[i] = v;
        if (i == (uint32_t)geo::kFocus) sel = std::clamp((int)std::lround(v), 0, geo::kCells - 1);
        if (i == (uint32_t)geo::kListen) { const int l = (int)std::lround(v); if (l == 1) regionMode = true; else if (l == 2) regionMode = false; }
        repaint();
    }
    void uiIdle() override { repaint(); }
    void stateChanged(const char* key, const char* value) override
    {
        if (std::strcmp(key, "cells") == 0) { geo::parseOverrides(value, ov); repaint(); }
    }

    void onNanoDisplay() override
    {
        fontFace(NANOVG_DEJAVU_SANS_TTF);
        const float ww = (float)getWidth(), wh = (float)getHeight();
        beginPath(); rect(0, 0, ww, wh); fillColor(16, 18, 22); fill();
        vs_ = std::max(0.1f, std::min(ww / kW, wh / kH));
        vox = (ww - kW * vs_) * 0.5f; voy = (wh - kH * vs_) * 0.5f;
        save(); translate(vox, voy); scale(vs_, vs_);
        drawAll();
        restore();
    }

    void drawAll()
    {
        if (eng == nullptr || !gridOk) { label(20, 30, "GeoSynth: motore non raggiungibile", 230, 120, 120, 14, ALIGN_LEFT | ALIGN_MIDDLE); return; }

        const geo::UiSnap& s = eng->uiSnap();
        // energia per cella -> luminosità, con riferimento adattivo (il massimo recente)
        float eMax = 1e-9f;
        for (int c = 0; c < geo::kCells; ++c) { en[c] = std::sqrt(std::max(0.f, eng->uiCellEnergy(c))); eMax = std::max(eMax, en[c]); }
        eRef = std::max(eMax, eRef * 0.995f);
        for (int c = 0; c < geo::kCells; ++c) lit[c] = clampf(en[c] / eRef, 0.f, 1.f);
        nGust = eng->uiGusts(gust);
        if (sel < 0 || sel >= geo::kCells) sel = 0;
        selRegion = s.region[sel];

        drawPlanet(s);
        drawCellPanel(s);
        drawControls();
    }

    bool onMouse(const MouseEvent& ev) override
    {
        if (ev.button != 1) return false;
        const float x = ux(ev.pos.getX()), y = uy(ev.pos.getY());
        if (!ev.press) {
            if (dragParam >= 0) { editParameter((uint32_t)dragParam, false); dragParam = -1; }
            dragOv = -1;
            if (dragPlanet) {
                dragPlanet = false;
                if (!dragMoved) pickCell(x, y);
            }
            return true;
        }
        // pulsanti delle viste
        if (inRect(x, y, 8, 6, 120, 20)) { mapMode = !mapMode; repaint(); return true; }
        for (int l = 0; l < 3; ++l)                                   // ascolto: Globale / Regione / Cella (P: Listen)
            if (inRect(x, y, 356 + l * 80.f, 6, 76, 20)) {
                editParameter(geo::kListen, true); setParam(geo::kListen, (float)l); editParameter(geo::kListen, false);
                if (l == 1) regionMode = true; else if (l == 2) regionMode = false;
                repaint(); return true;
            }
        if (inRect(x, y, 608, 6, 70, 20)) { regionMode = false; repaint(); return true; }
        if (inRect(x, y, 682, 6, 80, 20)) { regionMode = true; repaint(); return true; }
        if (ovMouse(x, y, ev.time)) return true;                       // pannello override (cella / regione)
        // pianeta: trascina = ruota (globo), click = seleziona
        if (x < 600.f && y > 30.f && y < kViewH) { dragPlanet = true; dragMoved = false; lastX = x; lastY = y; return true; }
        // schede
        if (y >= kTabY && y < kTabY + kTabH) {
            for (int g = 0; g < 5; ++g) if (inRect(x, y, 8 + g * 150.f, kTabY, 144, kTabH)) { activeGroup = g; repaint(); return true; }
        }
        // cursori
        float bx, bw;
        const int i = sliderAt(x, y, bx, bw);
        if (i >= 0) {
            const geo::ParamDef& d = geo::kDefs[i];
            const bool dbl = (i == lastClickParam && ev.time - lastClickTime < 350);
            lastClickParam = i; lastClickTime = ev.time;
            if (d.boolean) { editParameter(i, true); setParam(i, values[i] > 0.5f ? 0.f : 1.f); editParameter(i, false); return true; }
            if (dbl) { editParameter(i, true); setParam(i, d.def); editParameter(i, false); return true; }
            dragParam = i; dragBarX = bx; dragBarW = bw; dragStartX = x; dragStartN = toNorm(i, values[i]);
            dragFine = (ev.mod & DGL_NAMESPACE::kModifierShift) != 0;
            editParameter(i, true);
            if (!dragFine) setParam(i, fromNorm(i, (x - bx) / bw));
            return true;
        }
        return false;
    }

    bool onMotion(const MotionEvent& ev) override
    {
        const float x = ux(ev.pos.getX()), y = uy(ev.pos.getY());
        if (dragOv >= 0) { ovSetRow(dragOv, (x - kOvBarX) / kOvBarW * 2.f - 1.f); return true; }
        if (dragParam >= 0) {
            const float n = dragFine ? dragStartN + (x - dragStartX) / (dragBarW * 8.f) : (x - dragBarX) / dragBarW;
            setParam(dragParam, fromNorm(dragParam, n));
            return true;
        }
        if (dragPlanet) {
            const float dx = x - lastX, dy = y - lastY;
            if (std::fabs(x - lastX) + std::fabs(y - lastY) > 0.f) {
                if (std::fabs(dx) + std::fabs(dy) > 2.f || dragMoved) dragMoved = true;
                if (dragMoved && !mapMode) {
                    yaw -= dx * 0.008;
                    pitch = std::clamp(pitch + dy * 0.008, -1.45, 1.45);
                }
                lastX = x; lastY = y;
                repaint();
            }
            return true;
        }
        return false;
    }

    bool onScroll(const ScrollEvent& ev) override
    {
        float bx, bw;
        const int i = sliderAt(ux(ev.pos.getX()), uy(ev.pos.getY()), bx, bw);
        if (i < 0) return false;
        const geo::ParamDef& d = geo::kDefs[i];
        const float dir = ev.delta.getY() > 0 ? 1.f : -1.f;
        const float v = (d.integer || d.boolean) ? clampf(values[i] + dir, d.min, d.max) : fromNorm(i, toNorm(i, values[i]) + 0.01f * dir);
        editParameter(i, true); setParam(i, v); editParameter(i, false);
        return true;
    }

private:
    geo::Engine* eng = nullptr;
    float vs_ = 1.f, vox = 0.f, voy = 0.f;                // scala e offset della vista (finestra -> 1200×800)
    float ux(double x) const { return ((float)x - vox) / vs_; }
    float uy(double y) const { return ((float)y - voy) / vs_; }
    geo::Grid grid; bool gridOk = false;
    float values[geo::kNumParams];
    int   groupOf[geo::kNumParams];

    // geometria statica
    V3  vert[geo::kCells][geo::kMaxNeigh];
    int nVert[geo::kCells] = {};
    double cellR[geo::kCells] = {};
    std::vector<V3> P; std::vector<int> cellOf;

    // stato della vista
    int   sel = 0, selRegion = 0, activeGroup = 0;
    bool  mapMode = false, regionMode = false;
    double yaw = 0.0, pitch = 0.25;
    bool  dragPlanet = false, dragMoved = false; float lastX = 0, lastY = 0;
    int   dragParam = -1; bool dragFine = false; float dragBarX = 0, dragBarW = 1, dragStartX = 0, dragStartN = 0;
    int   lastClickParam = -1; uint lastClickTime = 0;

    // override per cella (stato "cells")
    geo::CellOverride ov[geo::kCells];
    int dragOv = -1, lastOvRow = -1; uint lastOvTime = 0;
    static constexpr float kOvY = 270.f, kOvRowH = 19.f, kOvBarX = 1062.f, kOvBarW = 86.f;

    // celle a cui si applica la modifica: la cella scelta, o tutta la sua regione nella vista Regione
    template <class F> void ovApply(const geo::UiSnap& s, F f)
    {
        for (int c = 0; c < geo::kCells; ++c) if (regionMode ? s.region[c] == selRegion : c == sel) f(ov[c]);
        const std::string str = geo::serializeOverrides(ov);
        setState("cells", str.c_str());
        repaint();
    }
    void ovSetRow(int row, float v)
    {
        v = clampf(v, -1.f, 1.f);
        if (std::fabs(v) < 0.03f) v = 0.f;                              // aggancio allo zero
        ovApply(eng->uiSnap(), [&](geo::CellOverride& o) { (row == 0 ? o.morph : row == 1 ? o.bow : row == 2 ? o.body : o.decay) = v; });
    }
    bool ovMouse(float x, float y, uint t)
    {
        if (x < 988.f || x > 1192.f || y < kOvY || y > kOvY + 7 * kOvRowH) return false;
        const int row = (int)((y - kOvY) / kOvRowH);
        const geo::UiSnap& s = eng->uiSnap();
        if (row <= 3) {
            if (row == lastOvRow && t - lastOvTime < 350) { ovSetRow(row, 0.f); lastOvRow = -1; return true; }   // doppio click = 0
            lastOvRow = row; lastOvTime = t;
            dragOv = row; ovSetRow(row, (x - kOvBarX) / kOvBarW * 2.f - 1.f);
            return true;
        }
        if (row == 4) {                                                  // eccitatore: globale / continuo / impulsivo
            for (int k = 0; k < 3; ++k) if (inRect(x, y, 1062.f + k * 43.f, kOvY + 4 * kOvRowH, 41.f, kOvRowH - 2.f)) {
                ovApply(s, [&](geo::CellOverride& o) { o.exc = k; });
                return true;
            }
            return true;
        }
        if (row == 5) {                                                  // mute / solo / reset
            const bool m = !ov[sel].mute, so = !ov[sel].solo;
            if (x < 1056.f) ovApply(s, [&](geo::CellOverride& o) { o.mute = m; });
            else if (x < 1124.f) ovApply(s, [&](geo::CellOverride& o) { o.solo = so; });
            else ovApply(s, [&](geo::CellOverride& o) { o = geo::CellOverride {}; });
            return true;
        }
        return true;
    }
    void drawOverrides(const geo::UiSnap& s)
    {
        int n = 0;
        for (int c = 0; c < geo::kCells; ++c) if (regionMode ? s.region[c] == selRegion : c == sel) ++n;
        char buf[64];
        if (regionMode) std::snprintf(buf, sizeof buf, "override regione (%d celle)", n); else std::snprintf(buf, sizeof buf, "override cella %d", sel);
        label(988, kOvY - 9, buf, 255, 220, 120, 11, ALIGN_LEFT | ALIGN_MIDDLE);
        const geo::CellOverride& o = ov[sel];
        static const char* const names[4] = { "Morphology", "Bow", "Body", "Decay" };
        const float vals[4] = { o.morph, o.bow, o.body, o.decay };
        for (int r = 0; r < 4; ++r) {
            const float y = kOvY + r * kOvRowH;
            label(988, y + kOvRowH * 0.5f, names[r], 160, 168, 180, 10, ALIGN_LEFT | ALIGN_MIDDLE);
            beginPath(); rect(kOvBarX, y + 5, kOvBarW, 8); fillColor(36, 40, 48); fill();
            const float cxb = kOvBarX + kOvBarW * 0.5f, w = kOvBarW * 0.5f * vals[r];
            beginPath(); rect(std::min(cxb, cxb + w), y + 5, std::fabs(w), 8); fillColor(255, 200, 110, 220); fill();
            beginPath(); rect(cxb - 0.5f, y + 3, 1.f, 12); fillColor(200, 200, 210, 160); fill();
            if (r == 3) std::snprintf(buf, sizeof buf, "x%.2f", std::exp2(2.0 * vals[r]));
            else std::snprintf(buf, sizeof buf, "%+.2f", vals[r]);
            label(1190, y + kOvRowH * 0.5f, buf, 225, 230, 236, 10, ALIGN_RIGHT | ALIGN_MIDDLE);
        }
        const float ye = kOvY + 4 * kOvRowH;
        label(988, ye + kOvRowH * 0.5f, "Eccitatore", 160, 168, 180, 10, ALIGN_LEFT | ALIGN_MIDDLE);
        static const char* const en3[3] = { "glob", "cont", "puls" };
        for (int k = 0; k < 3; ++k) button(1062.f + k * 43.f, ye, 41.f, kOvRowH - 2.f, en3[k], o.exc == k);
        const float yb = kOvY + 5 * kOvRowH + 2;
        button(988, yb, 64, kOvRowH - 2.f, "Mute", o.mute);
        button(1056, yb, 64, kOvRowH - 2.f, "Solo", o.solo);
        button(1124, yb, 64, kOvRowH - 2.f, "Reset", false);
        label(988, yb + kOvRowH + 6, "doppio click = 0", 110, 116, 128, 9, ALIGN_LEFT | ALIGN_MIDDLE);
    }

    // dati live
    float en[geo::kCells] = {}, lit[geo::kCells] = {}, eRef = 1e-6f;
    float gust[geo::kUiGusts][4] = {}; int nGust = 0;

    // punti raggruppati per colore
    std::vector<float> ptX, ptY; std::vector<int> ptBin, binCount, binStart, order;

    // ------------------------------------------------------------------ geometria
    void buildGeometry()
    {
        // vertici del poligono di cella = baricentri dei triangoli (centro, vicina k, vicina k+1), in ordine angolare
        for (int c = 0; c < geo::kCells; ++c) {
            const V3 C = grid.centre[c];
            const V3 t1 = tangentA(C), t2 = geo::cross(C, t1);
            const int nn = grid.nNeigh[c];
            int idx[geo::kMaxNeigh]; double ang[geo::kMaxNeigh];
            for (int k = 0; k < nn; ++k) {
                idx[k] = grid.neigh[c][k];
                const V3 d = grid.centre[idx[k]] - C;
                ang[k] = std::atan2(geo::dot(d, t2), geo::dot(d, t1));
            }
            for (int a = 1; a < nn; ++a)
                for (int b = a; b > 0 && ang[b] < ang[b - 1]; --b) { std::swap(ang[b], ang[b - 1]); std::swap(idx[b], idx[b - 1]); }
            nVert[c] = nn;
            double r = 0.0;
            for (int k = 0; k < nn; ++k) {
                vert[c][k] = geo::normalize(C + grid.centre[idx[k]] + grid.centre[idx[(k + 1) % nn]]);
                r = std::max(r, geo::angle(C, vert[c][k]));
            }
            cellR[c] = r;
        }
        // campioni di Fibonacci: stessa formula e stessa assegnazione di Terrain::init
        P.resize(geo::kSamples); cellOf.resize(geo::kSamples);
        const double ga = M_PI * (3.0 - std::sqrt(5.0));
        for (int i = 0; i < geo::kSamples; ++i) {
            const double z = 1.0 - (2.0 * i + 1.0) / geo::kSamples;
            const double r = std::sqrt(std::max(0.0, 1.0 - z * z));
            P[i] = V3 { r * std::cos(i * ga), r * std::sin(i * ga), z };
            int best = 0; double bd = -2.0;
            for (int c = 0; c < geo::kCells; ++c) { const double d = geo::dot(P[i], grid.centre[c]); if (d > bd) { bd = d; best = c; } }
            cellOf[i] = best;
        }
        ptX.reserve(geo::kSamples); ptY.reserve(geo::kSamples); ptBin.reserve(geo::kSamples); order.resize(geo::kSamples);
        binCount.resize(kBins); binStart.resize(kBins + 1);
    }

    // ------------------------------------------------------------------ helper di disegno
    static bool inRect(float x, float y, float rx, float ry, float rw, float rh) { return x >= rx && x < rx + rw && y >= ry && y < ry + rh; }

    void label(float x, float y, const char* t, int r, int g, int b, float size, int align, int a = 255)
    {
        fontSize(size); textAlign(align); fillColor(r, g, b, a); text(x, y, t, nullptr);
    }
    void panel(float x, float y, float w, float h)
    {
        beginPath(); rect(x + 0.5f, y + 0.5f, w - 1.f, h - 1.f); fillColor(23, 26, 32); fill();
        strokeColor(48, 53, 62); strokeWidth(1.f); stroke();
    }
    void button(float x, float y, float w, float h, const char* t, bool on)
    {
        beginPath(); rect(x, y, w, h);
        if (on) fillColor(60, 70, 88); else fillColor(34, 38, 46);
        fill(); strokeColor(70, 78, 92); strokeWidth(1.f); stroke();
        label(x + w * 0.5f, y + h * 0.5f, t, 220, 225, 232, 12, ALIGN_CENTER | ALIGN_MIDDLE);
    }
    void typeColour(int type, float bright, int a = 255)
    {
        const int* c = kTypeRGB[std::min(type, geo::kNumTypes - 1)];
        fillColor((int)(c[0] * bright), (int)(c[1] * bright), (int)(c[2] * bright), a);
    }
    int binOf(int type, float b) const { return std::min(type, geo::kNumTypes - 1) * kShades + std::min(kShades - 1, (int)(clampf(b, 0.f, 0.999f) * kShades)); }

    // disegna i punti accumulati in ptX/ptY/ptBin: un solo fill per colore
    void flushPoints(float size, int alpha)
    {
        const int n = (int)ptX.size();
        std::fill(binCount.begin(), binCount.end(), 0);
        for (int i = 0; i < n; ++i) ++binCount[ptBin[i]];
        binStart[0] = 0;
        for (int b = 0; b < kBins; ++b) binStart[b + 1] = binStart[b] + binCount[b];
        std::vector<int> fillPos(binStart.begin(), binStart.end() - 1);
        for (int i = 0; i < n; ++i) order[fillPos[ptBin[i]]++] = i;
        const float h = size * 0.5f;
        for (int b = 0; b < kBins; ++b) {
            if (binCount[b] == 0) continue;
            const int type = b / kShades;
            const float bright = (b % kShades + 0.5f) / kShades;
            beginPath();
            for (int k = binStart[b]; k < binStart[b + 1]; ++k) { const int i = order[k]; rect(ptX[i] - h, ptY[i] - h, size, size); }
            typeColour(type, 0.25f + 0.85f * bright, alpha);
            fill();
        }
        ptX.clear(); ptY.clear(); ptBin.clear();
    }

    // ------------------------------------------------------------------ pianeta
    void camera(V3& D, V3& R, V3& U) const
    {
        D = V3 { std::cos(pitch) * std::cos(yaw), std::cos(pitch) * std::sin(yaw), std::sin(pitch) };
        R = geo::normalize(geo::cross(D * -1.0, V3 { 0, 0, 1 }));
        U = geo::cross(R, D * -1.0);
    }
    static constexpr float gcx = 300.f, gcy = 296.f, grad = 238.f;
    void projG(const V3& v, const V3& R, const V3& U, float& x, float& y) const
    {
        x = gcx + grad * (float)geo::dot(v, R);
        y = gcy - grad * (float)geo::dot(v, U);
    }
    static constexpr float mx0 = 10.f, mw = 580.f, mh = 290.f, my0 = 150.f;
    void projM(const V3& v, float& x, float& y) const
    {
        const double az = std::atan2(v.y, v.x), el = std::asin(std::clamp(v.z, -1.0, 1.0));
        x = mx0 + mw * (float)(0.5 - az / (2.0 * M_PI));     // azimuth positivo = sinistra dell'ascoltatore
        y = my0 + mh * (float)(0.5 - el / M_PI);
    }

    void drawPlanet(const geo::UiSnap& s)
    {
        panel(0, 0, 600, kViewH);
        button(8, 6, 120, 20, mapMode ? "Vista: mappa" : "Vista: globo", true);
        label(136, 16, mapMode ? "mappa: come lo senti" : "trascina = ruota, click = cella", 140, 148, 160, 10, ALIGN_LEFT | ALIGN_MIDDLE);
        label(352, 16, "ascolto", 140, 148, 160, 10, ALIGN_RIGHT | ALIGN_MIDDLE);
        static const char* const ln[3] = { "Globale", "Regione", "Cella" };
        const int li = std::clamp((int)std::lround(values[geo::kListen]), 0, 2);
        for (int l = 0; l < 3; ++l) button(356 + l * 80.f, 6, 76, 20, ln[l], l == li);
        if (mapMode) drawMap(s); else drawGlobe(s);
    }

    void drawGlobe(const geo::UiSnap& s)
    {
        V3 D, R, U; camera(D, R, U);
        beginPath(); circle(gcx, gcy, grad); fillColor(12, 14, 18); fill();
        for (int c = 0; c < geo::kCells; ++c) {
            if (geo::dot(grid.centre[c], D) < 0.02) continue;
            beginPath();
            for (int k = 0; k < nVert[c]; ++k) {
                float x, y; projG(vert[c][k], R, U, x, y);
                if (k == 0) moveTo(x, y); else lineTo(x, y);
            }
            closePath();
            typeColour(s.type[c], 0.35f + 0.75f * lit[c]);
            fill();
            strokeColor(0, 0, 0, 110); strokeWidth(1.f); stroke();
            if (s.pulse[c] && !s.windAbs[c]) {
                float x, y; projG(grid.centre[c], R, U, x, y);
                beginPath(); circle(x, y, 2.5f); fillColor(20, 20, 20, 160); fill();
            }
            // override (SPEC §10.1): muta = velata, solo = bordo giallo, timbro modificato = anellino bianco
            if (ov[c].mute || ov[c].solo) {
                beginPath();
                for (int k = 0; k < nVert[c]; ++k) { float x, y; projG(vert[c][k], R, U, x, y); if (k == 0) moveTo(x, y); else lineTo(x, y); }
                closePath();
                if (ov[c].mute) { fillColor(10, 10, 12, 190); fill(); }
                if (ov[c].solo) { strokeColor(255, 210, 80, 230); strokeWidth(2.f); stroke(); }
            }
            if (ov[c].timbral()) {
                float x, y; projG(grid.centre[c], R, U, x, y);
                beginPath(); circle(x, y, 4.f); strokeColor(255, 255, 255, 200); strokeWidth(1.2f); stroke();
            }
        }
        // regione e cella selezionate
        for (int c = 0; c < geo::kCells; ++c) {
            const bool isSel = c == sel, inReg = s.region[c] == selRegion;
            if (!(isSel || inReg) || geo::dot(grid.centre[c], D) < 0.02) continue;
            beginPath();
            for (int k = 0; k < nVert[c]; ++k) { float x, y; projG(vert[c][k], R, U, x, y); if (k == 0) moveTo(x, y); else lineTo(x, y); }
            closePath();
            if (isSel) { strokeColor(255, 255, 255, 240); strokeWidth(2.5f); }
            else { strokeColor(255, 255, 255, 90); strokeWidth(1.2f); }
            stroke();
        }
        // raffiche
        const float gr = grad * (float)std::sin(std::min(1.4, values[geo::kWindSize] * M_PI / 180.0));
        for (int i = 0; i < nGust; ++i) {
            const V3 v { gust[i][0], gust[i][1], gust[i][2] };
            if (geo::dot(v, D) < 0.05) continue;
            float x, y; projG(v, R, U, x, y);
            const int a = (int)(clampf(gust[i][3], 0.f, 1.f) * 150.f);
            beginPath(); circle(x, y, gr * 0.6f);
            fillColor(190, 225, 255, a / 3); fill(); strokeColor(190, 225, 255, a); strokeWidth(1.5f); stroke();
        }
        beginPath(); circle(gcx, gcy, grad); strokeColor(80, 88, 100); strokeWidth(1.f); stroke();
        // orientamento dell'ascoltatore
        static const char* const names[6] = { "F", "B", "L", "R", "U", "D" };
        static const V3 axes[6] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
        for (int k = 0; k < 6; ++k) {
            const double f = geo::dot(axes[k], D);
            if (f < -0.35) continue;
            float x, y; projG(axes[k] * 1.1, R, U, x, y);
            label(x, y, names[k], 255, 220, 120, 14, ALIGN_CENTER | ALIGN_MIDDLE, f > 0 ? 255 : 110);
        }
    }

    void drawMap(const geo::UiSnap& s)
    {
        beginPath(); rect(mx0, my0, mw, mh); fillColor(12, 14, 18); fill();
        for (int i = 0; i < geo::kSamples; ++i) {
            const int c = cellOf[i];
            float x, y; projM(P[i], x, y);
            ptX.push_back(x); ptY.push_back(y);
            ptBin.push_back(binOf(s.type[c], (0.3f + 0.7f * s.hs[i]) * (0.35f + 0.65f * lit[c])));
        }
        flushPoints(3.2f, 255);
        // reticolo e orientamento
        strokeColor(255, 255, 255, 40); strokeWidth(1.f);
        for (int k = -2; k <= 2; ++k) { const float x = mx0 + mw * (0.5f - k * 0.25f); beginPath(); moveTo(x, my0); lineTo(x, my0 + mh); stroke(); }
        beginPath(); moveTo(mx0, my0 + mh * 0.5f); lineTo(mx0 + mw, my0 + mh * 0.5f); stroke();
        static const char* const az[5] = { "B", "L", "F", "R", "B" };
        for (int k = 0; k < 5; ++k) label(mx0 + mw * k * 0.25f, my0 - 10, az[k], 255, 220, 120, 13, ALIGN_CENTER | ALIGN_MIDDLE);
        label(mx0 + mw + 2, my0 + 6, "U", 255, 220, 120, 11, ALIGN_RIGHT | ALIGN_TOP);
        label(mx0 + mw + 2, my0 + mh - 6, "D", 255, 220, 120, 11, ALIGN_RIGHT | ALIGN_BOTTOM);
        // override
        for (int c = 0; c < geo::kCells; ++c) {
            if (!ov[c].mute && !ov[c].solo && !ov[c].timbral()) continue;
            float x, y; projM(grid.centre[c], x, y);
            beginPath(); circle(x, y, 6.f);
            if (ov[c].mute) { fillColor(10, 10, 12, 200); fill(); }
            if (ov[c].solo) { strokeColor(255, 210, 80, 230); strokeWidth(2.f); stroke(); }
            else if (ov[c].timbral()) { strokeColor(255, 255, 255, 160); strokeWidth(1.f); stroke(); }
        }
        // selezione
        for (int c = 0; c < geo::kCells; ++c) {
            if (c != sel && s.region[c] != selRegion) continue;
            float x, y; projM(grid.centre[c], x, y);
            beginPath(); circle(x, y, c == sel ? 9.f : 5.f);
            strokeColor(255, 255, 255, c == sel ? 240 : 100); strokeWidth(c == sel ? 2.f : 1.f); stroke();
        }
        // raffiche
        const float gr = mw * (float)(values[geo::kWindSize] / 360.0);
        for (int i = 0; i < nGust; ++i) {
            float x, y; projM(V3 { gust[i][0], gust[i][1], gust[i][2] }, x, y);
            const int a = (int)(clampf(gust[i][3], 0.f, 1.f) * 150.f);
            beginPath(); circle(x, y, gr * 0.6f); strokeColor(190, 225, 255, a); strokeWidth(1.5f); stroke();
        }
    }

    void pickCell(float x, float y)
    {
        if (x >= 600.f || y < 30.f || y >= kViewH) return;
        int best = -1; float bd = 1e9f;
        V3 D, R, U; camera(D, R, U);
        for (int c = 0; c < geo::kCells; ++c) {
            float px, py;
            if (mapMode) projM(grid.centre[c], px, py);
            else { if (geo::dot(grid.centre[c], D) < 0.02) continue; projG(grid.centre[c], R, U, px, py); }
            const float d = (px - x) * (px - x) + (py - y) * (py - y);
            if (d < bd) { bd = d; best = c; }
        }
        if (best >= 0 && bd < 40.f * 40.f) {
            sel = best;                                                 // la cella scelta è P: Focus Cell (ascolto Cella/Regione)
            editParameter(geo::kFocus, true); setParam(geo::kFocus, (float)best); editParameter(geo::kFocus, false);
            repaint();
        }
    }

    // ------------------------------------------------------------------ cella / regione
    void drawCellPanel(const geo::UiSnap& s)
    {
        panel(600, 0, 600, kViewH);
        button(608, 6, 70, 20, "Cella", !regionMode);
        button(682, 6, 80, 20, "Regione", regionMode);
        char buf[160];
        if (regionMode) std::snprintf(buf, sizeof buf, "regione %d  -  %d celle  -  %s", selRegion, s.regionSize[sel], geo::kTypeNames[std::min<int>(s.type[sel], geo::kNumTypes - 1)]);
        else std::snprintf(buf, sizeof buf, "cella %d  -  %s  -  regione %d", sel, geo::kTypeNames[std::min<int>(s.type[sel], geo::kNumTypes - 1)], selRegion);
        label(774, 16, buf, 220, 225, 232, 12, ALIGN_LEFT | ALIGN_MIDDLE);

        // ---- vista a punti (proiezione gnomonica sul piano tangente) ----
        const float vx = 610.f, vy = 34.f, vs = 368.f, half = vs * 0.5f, cx = vx + half, cy = vy + half;
        beginPath(); rect(vx, vy, vs, vs); fillColor(12, 14, 18); fill();
        V3 C = grid.centre[sel];
        double ext = cellR[sel] * 2.3;
        if (regionMode) {
            V3 acc {};
            for (int c = 0; c < geo::kCells; ++c) if (s.region[c] == selRegion) acc = acc + grid.centre[c];
            C = geo::normalize(acc);
            double m = 0.0;
            for (int c = 0; c < geo::kCells; ++c) if (s.region[c] == selRegion) m = std::max(m, geo::angle(C, grid.centre[c]) + cellR[c]);
            ext = std::min(1.3, m * 1.15);
        }
        const V3 t1 = tangentA(C), t2 = geo::cross(C, t1);
        const double scale = half / std::tan(ext);
        const double cosLim = std::cos(std::min(1.45, ext * 1.45));
        auto proj = [&](const V3& p, float& x, float& y) {
            const double k = 1.0 / std::max(1e-6, geo::dot(p, C));
            x = cx + (float)(geo::dot(p, t1) * k * scale);
            y = cy - (float)(geo::dot(p, t2) * k * scale);
        };
        const float ptSize = clampf((float)(std::sqrt(4.0 * M_PI / geo::kSamples) * scale * 0.75), 1.5f, 9.f);
        scissor(vx, vy, vs, vs);
        for (int pass = 0; pass < 2; ++pass) {                   // prima le celle attorno (sbiadite), poi la selezione
            for (int i = 0; i < geo::kSamples; ++i) {
                if (geo::dot(P[i], C) < cosLim) continue;
                const int c = cellOf[i];
                const bool member = regionMode ? s.region[c] == selRegion : c == sel;
                if (member != (pass == 1)) continue;
                float x, y; proj(P[i], x, y);
                if (x < vx - 5 || x > vx + vs + 5 || y < vy - 5 || y > vy + vs + 5) continue;
                ptX.push_back(x); ptY.push_back(y);
                ptBin.push_back(binOf(s.type[c], (0.25f + 0.75f * s.hs[i]) * (pass == 1 ? 0.55f + 0.45f * lit[c] : 1.f)));
            }
            flushPoints(ptSize, pass == 1 ? 255 : 70);
        }
        // contorni delle celle
        for (int c = 0; c < geo::kCells; ++c) {
            if (geo::dot(grid.centre[c], C) < std::cos(std::min(1.45, ext * 1.6))) continue;
            const bool member = regionMode ? s.region[c] == selRegion : c == sel;
            beginPath();
            for (int k = 0; k < nVert[c]; ++k) { float x, y; proj(vert[c][k], x, y); if (k == 0) moveTo(x, y); else lineTo(x, y); }
            closePath();
            strokeColor(255, 255, 255, member ? 170 : 35); strokeWidth(member ? 1.5f : 1.f); stroke();
        }
        // anello di lettura della wavetable (L: Ring Radius)
        if (!regionMode && s.hasWt[sel]) {
            const float rr = (float)(std::tan(values[geo::kRingRadius] * cellR[sel]) * scale);
            beginPath(); circle(cx, cy, rr); strokeColor(255, 200, 120, 150); strokeWidth(1.2f); stroke();
        }
        resetScissor();
        beginPath(); rect(vx, vy, vs, vs); strokeColor(48, 53, 62); strokeWidth(1.f); stroke();

        drawInfo(s);
        drawSpectrum(s);
    }

    void drawInfo(const geo::UiSnap& s)
    {
        float y = 44.f;
        char buf[96];
        auto line = [&](const char* k, const char* v) {
            label(988, y, k, 140, 148, 160, 11, ALIGN_LEFT | ALIGN_MIDDLE);
            label(1188, y, v, 225, 230, 236, 12, ALIGN_RIGHT | ALIGN_MIDDLE);
            y += 19.f;
        };
        if (!regionMode) {
            const int c = sel;
            line("tipo", geo::kTypeNames[std::min<int>(s.type[c], geo::kNumTypes - 1)]);
            line("tile (regole)", geo::kTypeNames[std::min<int>(s.tile[c], geo::kNumTypes - 1)]);
            std::snprintf(buf, sizeof buf, "%.3f", s.peak[c]); line("altezza picco", buf);
            std::snprintf(buf, sizeof buf, "%.3f", s.gainRaw[c]); line("volume", buf);
            std::snprintf(buf, sizeof buf, "%.2f", s.roughN[c]); line("rugosità", buf);
            std::snprintf(buf, sizeof buf, "%d", s.nPeaks[c]); line("picchi", buf);
            std::snprintf(buf, sizeof buf, "%d", s.windAbs[c] ? 0 : s.nPart[c]); line("parziali", buf);
            line("eccitatore", s.windAbs[c] ? "pianura (tace)" : s.gainRaw[c] < 1e-4f ? "mare (tace)" : s.pulse[c] ? "impulsivo" : "continuo");
            line("wavetable", s.hasWt[c] ? "sì" : "no");
            std::snprintf(buf, sizeof buf, "%d (%d celle)", s.region[c], s.regionSize[c]); line("regione", buf);
            const float e = eng->uiCellEnergy(c);
            if (e > 1e-12f) std::snprintf(buf, sizeof buf, "%.1f dB", 10.0 * std::log10(e)); else std::snprintf(buf, sizeof buf, "-");
            line("energia", buf);
        } else {
            int n = 0, np = 0; float pk = 0, vol = 0, ro = 0, e = 0;
            for (int c = 0; c < geo::kCells; ++c) {
                if (s.region[c] != selRegion) continue;
                ++n; pk = std::max(pk, s.peak[c]); vol += s.gainRaw[c]; ro += s.roughN[c]; e += eng->uiCellEnergy(c);
                if (s.pulse[c] && !s.windAbs[c]) ++np;
            }
            n = std::max(1, n);
            line("tipo", geo::kTypeNames[std::min<int>(s.type[sel], geo::kNumTypes - 1)]);
            std::snprintf(buf, sizeof buf, "%d", n); line("celle", buf);
            std::snprintf(buf, sizeof buf, "%.3f", pk); line("picco massimo", buf);
            std::snprintf(buf, sizeof buf, "%.3f", vol / n); line("volume medio", buf);
            std::snprintf(buf, sizeof buf, "%.2f", ro / n); line("rugosità media", buf);
            std::snprintf(buf, sizeof buf, "%d / %d", np, n); line("impulsive", buf);
            std::snprintf(buf, sizeof buf, "%d", s.numRegions); line("regioni totali", buf);
            if (e > 1e-12f) std::snprintf(buf, sizeof buf, "%.1f dB", 10.0 * std::log10(e)); else std::snprintf(buf, sizeof buf, "-");
            line("energia", buf);
        }
        drawOverrides(s);
    }

    void drawSpectrum(const geo::UiSnap& s)
    {
        const float x0 = 610.f, y0 = 412.f, w = 580.f, h = 128.f, oct = 6.f;   // rapporti 1 … 64
        beginPath(); rect(x0, y0, w, h); fillColor(12, 14, 18); fill();
        strokeColor(255, 255, 255, 30); strokeWidth(1.f);
        char buf[16];
        for (int k = 0; k <= 6; ++k) {
            const float x = x0 + w * k / oct;
            beginPath(); moveTo(x, y0); lineTo(x, y0 + h); stroke();
            std::snprintf(buf, sizeof buf, "x%d", 1 << k);
            label(x + 2, y0 + h + 9, buf, 120, 126, 138, 10, ALIGN_LEFT | ALIGN_MIDDLE);
        }
        label(x0 + 4, y0 + 10, regionMode ? "spettro della regione (energia media)" : "parziali (rapporto con f0)", 140, 148, 160, 10, ALIGN_LEFT | ALIGN_MIDDLE);
        const int* tc = kTypeRGB[std::min<int>(s.type[sel], geo::kNumTypes - 1)];
        if (!regionMode) {
            if (s.windAbs[sel] || s.gainRaw[sel] < 1e-4f) {
                label(x0 + w * 0.5f, y0 + h * 0.5f, s.windAbs[sel] ? "pianura: qui suona solo il vento (W)" : "mare: silenzio", 160, 168, 180, 12, ALIGN_CENTER | ALIGN_MIDDLE);
                return;
            }
            for (int k = 0; k < geo::kWindSlot0; ++k) {
                const float a = s.amp[sel][k], r = s.ratio[sel][k];
                if (a <= 0.f || r < 1.f) continue;
                const float x = x0 + w * std::min(1.f, std::log2(r) / oct);
                const float bh = (h - 18.f) * clampf(a, 0.f, 1.f);
                beginPath(); rect(x - 1.5f, y0 + h - bh, 3.f, bh); fillColor(tc[0], tc[1], tc[2], 230); fill();
            }
        } else {
            constexpr int kNb = 144;                           // 24 bin per ottava
            float e[kNb] = {}; int n = 0;
            for (int c = 0; c < geo::kCells; ++c) {
                if (s.region[c] != selRegion || s.windAbs[c] || s.gainRaw[c] < 1e-4f) continue;
                ++n;
                for (int k = 0; k < geo::kWindSlot0; ++k) {
                    const float a = s.amp[c][k], r = s.ratio[c][k];
                    if (a <= 0.f || r < 1.f) continue;
                    e[std::min(kNb - 1, (int)(std::log2(r) / oct * kNb))] += a * a;
                }
            }
            if (n == 0) { label(x0 + w * 0.5f, y0 + h * 0.5f, "regione senza parziali (pianura o mare)", 160, 168, 180, 12, ALIGN_CENTER | ALIGN_MIDDLE); return; }
            float m = 1e-9f;
            for (int b = 0; b < kNb; ++b) { e[b] = std::sqrt(e[b] / n); m = std::max(m, e[b]); }
            for (int b = 0; b < kNb; ++b) {
                if (e[b] <= 0.f) continue;
                const float x = x0 + w * b / kNb, bh = (h - 18.f) * e[b] / m;
                beginPath(); rect(x, y0 + h - bh, w / kNb - 1.f, bh); fillColor(tc[0], tc[1], tc[2], 230); fill();
            }
        }
    }

    // ------------------------------------------------------------------ controlli
    int paramsOf(int g, int* out) const { int n = 0; for (int i = 0; i < geo::kNumParams; ++i) if (groupOf[i] == g) out[n++] = i; return n; }

    void sliderRect(int slot, float& x, float& y, float& w) const
    {
        x = 8.f + (slot / kSlRows) * kSlColW;
        y = kSlY + (slot % kSlRows) * kSlRowH;
        w = kSlColW - 18.f;
    }
    int sliderAt(float px, float py, float& bx, float& bw) const
    {
        int list[geo::kNumParams];
        const int n = paramsOf(activeGroup, list);
        for (int j = 0; j < n; ++j) {
            float x, y, w; sliderRect(j, x, y, w);
            if (inRect(px, py, x, y, w, kSlRowH - 2.f)) { bx = x; bw = w - 84.f; return list[j]; }
        }
        return -1;
    }
    void valueText(int i, char* buf, size_t sz) const
    {
        const geo::ParamDef& d = geo::kDefs[i];
        const float v = values[i];
        if (i == geo::kEvoMode) { static const char* const m[3] = { "Live", "Project", "Manual" }; std::snprintf(buf, sz, "%s", m[std::clamp((int)std::lround(v), 0, 2)]); return; }
        if (i == geo::kExciter) { static const char* const m[3] = { "Continuous", "Pulse", "Random" }; std::snprintf(buf, sz, "%s", m[std::clamp((int)std::lround(v), 0, 2)]); return; }
        if (i == geo::kListen) { static const char* const m[3] = { "Global", "Region", "Cell" }; std::snprintf(buf, sz, "%s", m[std::clamp((int)std::lround(v), 0, 2)]); return; }
        if (d.boolean) { std::snprintf(buf, sz, "%s", v > 0.5f ? "on" : "off"); return; }
        if (d.integer) { std::snprintf(buf, sz, "%d %s", (int)std::lround(v), d.unit); return; }
        const float a = std::fabs(v);
        std::snprintf(buf, sz, a >= 100.f ? "%.0f %s" : a >= 10.f ? "%.1f %s" : "%.2f %s", v, d.unit);
    }

    void drawControls()
    {
        for (int g = 0; g < 5; ++g) {
            const float x = 8 + g * 150.f;
            beginPath(); rect(x, kTabY, 144, kTabH);
            if (g == activeGroup) fillColor(kGroupRGB[g][0] / 3, kGroupRGB[g][1] / 3, kGroupRGB[g][2] / 3); else fillColor(30, 33, 40);
            fill();
            if (g == activeGroup) { beginPath(); rect(x, kTabY + kTabH - 2, 144, 2); fillColor(kGroupRGB[g][0], kGroupRGB[g][1], kGroupRGB[g][2]); fill(); }
            label(x + 72, kTabY + kTabH * 0.5f, kGroupNames[g], 225, 230, 236, 12, ALIGN_CENTER | ALIGN_MIDDLE);
        }
        label(1190, kTabY + kTabH * 0.5f, "doppio click = default   shift = fine   rotella = passo", 120, 126, 138, 10, ALIGN_RIGHT | ALIGN_MIDDLE);

        int list[geo::kNumParams];
        const int n = paramsOf(activeGroup, list);
        const int* gc = kGroupRGB[activeGroup];
        char buf[48];
        for (int j = 0; j < n; ++j) {
            const int i = list[j];
            float x, y, w; sliderRect(j, x, y, w);
            const float bw = w - 84.f;
            label(x, y + 9, geo::kDefs[i].name + 3, 200, 205, 215, 11, ALIGN_LEFT | ALIGN_MIDDLE);
            beginPath(); rect(x, y + 17, bw, 9); fillColor(36, 40, 48); fill();
            const float nrm = toNorm(i, values[i]);
            beginPath(); rect(x, y + 17, bw * nrm, 9); fillColor(gc[0], gc[1], gc[2], i == dragParam ? 255 : 200); fill();
            valueText(i, buf, sizeof buf);
            label(x + w, y + 21, buf, 230, 234, 240, 12, ALIGN_RIGHT | ALIGN_MIDDLE);
        }
    }

    void setParam(int i, float v)
    {
        if (values[i] == v) return;
        values[i] = v;
        setParameterValue((uint32_t)i, v);
        repaint();
    }

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(UIGeoSynth)
};

UI* createUI() { return new UIGeoSynth(); }

END_NAMESPACE_DISTRHO
