#include "DistrhoUI.hpp"
#include "PluginHyperVerb.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

USE_NAMESPACE_DGL;

START_NAMESPACE_DISTRHO

namespace hvui {
constexpr float BW = DISTRHO_UI_DEFAULT_WIDTH, BH = DISTRHO_UI_DEFAULT_HEIGHT;
constexpr float COLW = 230, COLGAP = 10, COLY = 20, COLH = BH - 150;
constexpr float BOT = BH - 120;                                     // bottom bar (global controls)
constexpr int NCOL = hv::kSpectral ? 3 : 2;                         // reverb-only: no EXPLOSION column
constexpr float VX = 20 + NCOL * (COLW + COLGAP), VW = BW - 20 - VX;
constexpr float SPX = 20 + 2 * (COLW + COLGAP) + 12, SPY = 392, SPW = COLW - 24, SPH = 104;   // spectrum box
constexpr float DBY = BH - 236, DBH = 96;                                                          // delay-line bars (viz)
constexpr bool kAmbi = DISTRHO_PLUGIN_NUM_OUTPUTS > 2;
enum Col { cSpace, cSilence, cExpl, cHarm, cPerc, cNoise, cForm, cGlobal };
enum CType { kSlider, kMenu, kSegment, kMini };
constexpr bool kDirGrid = hv::kSpectral && BH >= 700;            // per-stream direction grid (taller UI)
enum { kPresetCtrl = -100 };                     // pseudo parameter id for the preset menu
struct Ctrl { CType type; int id, col; float x, y, w, h; const char* label; };
}
using namespace hvui;

class UIHyperVerb : public UI {
public:
    UIHyperVerb() : UI(DISTRHO_UI_DEFAULT_WIDTH, DISTRHO_UI_DEFAULT_HEIGHT) {
        loadSharedResources();
        for (int i = 0; i < hv::kNumParams; ++i) values[i] = hv::kDefs[i].def;
        build();
        updateGeom();
        const double sf = getScaleFactor();
        if (sf != 1.0) setSize(uint(BW * sf), uint(BH * sf));
        setGeometryConstraints(uint(BW * 0.5 * sf), uint(BH * 0.5 * sf), true);
    }

protected:
    void parameterChanged(uint32_t i, float v) override {
        if (i >= (uint32_t)hv::kNumParams) return;
        values[i] = v;
        if (i == hv::kShape) updateGeom();
        repaint();
    }

    void programLoaded(uint32_t index) override { preset = (int)index; repaint(); }

    void onNanoDisplay() override {
        const float s = sc();
        scale(s, s);
        fontFace(NANOVG_DEJAVU_SANS_TTF);

        beginPath(); rect(0, 0, BW, BH); fillColor(Color(22, 22, 26)); fill();

        static const char* titles[3] = {"SPACE", "SILENCE", "EXPLOSION"};
        for (int c = 0; c < NCOL; ++c) {
            const float cx = 20 + c * (COLW + COLGAP);
            beginPath(); roundedRect(cx, COLY, COLW, COLH, 8); fillColor(Color(34, 34, 40)); fill();
            fontSize(17); textAlign(ALIGN_LEFT | ALIGN_MIDDLE); fillColor(ccol(c));
            text(cx + 12, 38, titles[c], nullptr);
        }
        fontSize(10); textAlign(ALIGN_LEFT | ALIGN_MIDDLE); fillColor(Color(120, 120, 128));
        text(20 + (COLW + COLGAP) + 12, 236, "ROTATION (Hz, segno = verso)", nullptr);
        if (hv::kSpectral) text(SPX, 190, "STREAMS", nullptr);
        if (kDirGrid) {
            text(SPX, 512, "DIRECTION", nullptr);
            static const char* hd[3] = {"Az", "El", "W"};
            static const char* sn[4] = {"H", "T", "N", "F"};
            textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
            for (int k = 0; k < 3; ++k) text(SPX + 18 + k * 66.f + 28, 512, hd[k], nullptr);
            fontSize(12);
            for (int r = 0; r < 4; ++r) { fillColor(ccol(cHarm + r)); text(SPX + 6, 542.f + r * 28.f, sn[r], nullptr); }
        }

        beginPath(); roundedRect(20, BOT, BW - 40, 100, 8); fillColor(Color(34, 34, 40)); fill();
        textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
        fontSize(kAmbi ? 17 : 21); fillColor(Color(90, 90, 100));
        text(36, BOT + 38, !hv::kSpectral ? "Reverb4D" : (kAmbi ? "HyperVerbAmbi" : "HyperVerb"), nullptr);
        fontSize(9); text(36, BOT + 60, "4D FDN reverb", nullptr);
        text(36, BOT + 73, hv::kSpectral ? "spectral explosion" : "mono / stereo / ambi", nullptr);

        for (size_t i = 0; i < ctrls.size(); ++i) {
            const Ctrl& c = ctrls[i];
            if (!visible(c)) continue;
            if (c.type == kSlider) drawSlider(c);
            else if (c.type == kMini) drawMini(c);
            else if (c.type == kMenu) drawMenu(c);
            else drawSegment(c);
        }
        drawRotationDials();
        if (hv::kSpectral) { drawStreamMeters(); drawSpectrum(); }
        drawViz();
        if (openMenu >= 0) drawPopup();
        else if (tipShown && hover >= 0) drawTip();
    }

    void uiIdle() override {
        repaint();                                     // live view: meters, rotation, spectrum
        if (hover < 0 || tipShown || drag >= 0 || openMenu >= 0) return;
        if (std::chrono::steady_clock::now() - hoverT > std::chrono::milliseconds(1500)) tipShown = true;
    }

    bool onMouse(const MouseEvent& ev) override {
        const float s = sc();
        const float px = ev.pos.getX() / s, py = ev.pos.getY() / s;
        tipShown = false;
        hoverT = std::chrono::steady_clock::now();
        if (!ev.press) {
            if (drag >= 0) { editParameter(ctrls[drag].id, false); drag = -1; return true; }
            return false;
        }
        if (openMenu >= 0) {                           // popup open: pick an item or close
            const int item = popupItem(px, py);
            if (item >= 0) choose(ctrls[openMenu], item);
            openMenu = -1; repaint();
            return true;
        }
        const int ci = hit(px, py);
        if (ci < 0) return false;
        const Ctrl& c = ctrls[ci];
        if (c.type == kMenu) { if (ev.button == 1) openMenu = ci; repaint(); return true; }
        if (ev.button != 1) { setOne(c.id, hv::kDefs[c.id].def); return true; }
        if (c.type == kSegment) {
            const int nseg = segCount(c.id);
            const int k = std::clamp((int)((px - c.x) / (c.w / nseg)), 0, nseg - 1);
            setOne(c.id, segValue(c.id, k));
            return true;
        }
        drag = ci;
        editParameter(c.id, true);
        dragTo(px);
        return true;
    }

    bool onMotion(const MotionEvent& ev) override {
        const float s = sc();
        mx = ev.pos.getX() / s; my = ev.pos.getY() / s;
        if (drag >= 0) { dragTo(mx); return true; }
        const int h = hit(mx, my);
        if (h != hover) { hover = h; hoverT = std::chrono::steady_clock::now(); tipShown = false; }
        return false;
    }

    bool onScroll(const ScrollEvent& ev) override {
        const float s = sc();
        const int ci = hit(ev.pos.getX() / s, ev.pos.getY() / s);
        if (ci < 0 || (ctrls[ci].type != kSlider && ctrls[ci].type != kMini)) return false;
        const int id = ctrls[ci].id;
        const float step = hv::kDefs[id].integer ? 1.f / (hv::kDefs[id].max - hv::kDefs[id].min) : 0.01f;
        setOne(id, fromN(id, std::clamp(toN(id, values[id]) + (ev.delta.getY() > 0 ? step : -step), 0.f, 1.f)));
        return true;
    }

private:
    float values[hv::kNumParams];
    std::vector<Ctrl> ctrls;
    int drag = -1, hover = -1, openMenu = -1, preset = -1;
    bool tipShown = false;
    float mx = 0, my = 0;
    std::chrono::steady_clock::time_point hoverT = std::chrono::steady_clock::now();

    hv::Engine geo;                                   // shape geometry only (no audio)
    std::vector<std::pair<int, int>> edges;

    const hv::Engine* eng() const {
        const PluginHyperVerb* p = static_cast<const PluginHyperVerb*>(getPluginInstancePointer());
        return p ? &p->getEngine() : nullptr;
    }

    // ---------------------------------------------------------------- layout
    void build() {
        const float x1 = 32, x2 = 20 + (COLW + COLGAP) + 12, W = COLW - 24;
        ctrls.push_back({kMenu, hv::kShape, cSpace, x1, 56, W, 44, "Shape"});
        ctrls.push_back({kMenu, kPresetCtrl, cSpace, x1, 104, W, 44, "Preset"});
        const int sp[7] = {hv::kSizeX, hv::kSizeY, hv::kSizeZ, hv::kSizeW, hv::kRT60, hv::kDamp, hv::kDiffusion};
        const char* sl[7] = {"Size X", "Size Y", "Size Z", "Size W", "RT60", "Damping", "Diffusion"};
        for (int r = 0; r < 7; ++r) ctrls.push_back({kSlider, sp[r], cSpace, x1, 152.f + r * 48.f, W, 44, sl[r]});

        ctrls.push_back({kSlider, hv::kSilence, cSilence, x2, 58, W, 48, "Silence W"});
        ctrls.push_back({kSlider, hv::kSoft,    cSilence, x2, 110, W, 48, "Silence Soft"});
        ctrls.push_back({kSlider, hv::kAbsorb,  cSilence, x2, 162, W, 48, "Absorb W"});
        const int rp[6] = {hv::kSpdXW, hv::kSpdYW, hv::kSpdZW, hv::kSpdXY, hv::kSpdXZ, hv::kSpdYZ};
        const char* rl[6] = {"XW", "YW", "ZW", "XY", "XZ", "YZ"};
        for (int r = 0; r < 6; ++r) ctrls.push_back({kSlider, rp[r], cSilence, x2, 248.f + r * 42.f, W - 34, 40, rl[r]});

        if (hv::kSpectral) {
        ctrls.push_back({kSlider, hv::kExplode,    cExpl, SPX, 54, W, 44, "Explode"});
        ctrls.push_back({kSlider, hv::kSeparation, cExpl, SPX, 98, W, 44, "Separation"});
        ctrls.push_back({kSegment, hv::kLatMode,   cExpl, SPX, 140, W, 44, "Latency (wet)"});
        const int lp[4] = {hv::kLvlHarm, hv::kLvlPerc, hv::kLvlNoise, hv::kLvlForm};
        const char* ll[4] = {"Harmonic (H)", "Transient (T)", "Noise (N)", "Formant (F)"};
        for (int r = 0; r < 4; ++r) ctrls.push_back({kSlider, lp[r], cHarm + r, SPX, 198.f + r * 47.f, W - 18, 44, ll[r]});
        if (kDirGrid)                         // explosion direction per stream: Azimuth, Elevation, W
            for (int r = 0; r < 4; ++r)
                for (int k = 0; k < 3; ++k)
                    ctrls.push_back({kMini, hv::kDir + 3 * r + k, cHarm + r, SPX + 18 + k * 66.f, 524.f + r * 28.f, 56, 26, ""});
        }

        if (hv::kIOLinked) {                 // separate input / output formats
            ctrls.push_back({kSegment, hv::kInMode,  cGlobal, 215, BOT + 20, 150, 48, "Input"});
            ctrls.push_back({kSegment, hv::kOutMode, cGlobal, 380, BOT + 20, 150, 48, "Output"});
            ctrls.push_back({kSlider,  hv::kPredelay, cGlobal, 550, BOT + 20, 120, 48, "Predelay"});
            ctrls.push_back({kSegment, hv::kOrder,   cGlobal, 690, BOT + 20, 170, 48, "Ambi Order"});
            ctrls.push_back({kSlider,  hv::kWidth,   cGlobal, 690, BOT + 20, 170, 48, "Width"});
            ctrls.push_back({kSlider,  hv::kWetGain, cGlobal, 880, BOT + 20, 115, 48, "Wet Gain"});
            ctrls.push_back({kSlider,  hv::kMix,     cGlobal, 1015, BOT + 20, 125, 48, "Mix"});
        } else {
        ctrls.push_back({kSegment, hv::kInMode, cGlobal, 225, BOT + 20, kAmbi ? 165.f : 115.f, 48, "Input"});
        ctrls.push_back({kSlider, hv::kPredelay, cGlobal, 410, BOT + 20, 140, 48, "Predelay"});
        if (kAmbi) ctrls.push_back({kSegment, hv::kOrder, cGlobal, 570, BOT + 20, 190, 48, "Ambi Order"});
        else       ctrls.push_back({kSlider,  hv::kWidth, cGlobal, 570, BOT + 20, 190, 48, "Width"});
        ctrls.push_back({kSlider, hv::kWetGain, cGlobal, 780, BOT + 20, 150, 48, "Wet Gain"});
        ctrls.push_back({kSlider, hv::kMix, cGlobal, 950, BOT + 20, 190, 48, "Mix"});
        }
    }

    static Color ccol(int c, int a = 255) {
        switch (c) {
            case cSpace:   return Color(80, 200, 255, a);
            case cSilence: return Color(170, 130, 255, a);
            case cExpl:    return Color(230, 230, 235, a);
            case cHarm:    return Color(240, 205, 60, a);
            case cPerc:    return Color(255, 150, 60, a);
            case cNoise:   return Color(220, 90, 200, a);
            case cForm:    return Color(120, 220, 120, a);
            default:       return Color(200, 200, 205, a);
        }
    }
    float expl() const { return hv::kSpectral ? values[hv::kExplode] : 0.f; }
    Color lineCol(int i, int a) const {
        return expl() < 0.02f ? ccol(cSpace, a) : ccol(cHarm + geo.groupOf(i), a);
    }

    // separate I/O: Order when input or output is ambi, Width only for stereo out
    bool visible(const Ctrl& c) const {
        if (!hv::kIOLinked) return true;
        const int mi = (int)std::lround(values[hv::kInMode]), mo = (int)std::lround(values[hv::kOutMode]);
        if (c.id == hv::kOrder) return mi == 2 || mo == 2;
        if (c.id == hv::kWidth) return mo == 1;
        return true;
    }

    float sc() const { return std::min(getWidth() / BW, getHeight() / BH); }

    // ---------------------------------------------------------------- values
    static float toN(int id, float v) {
        const hv::ParamDef& d = hv::kDefs[id];
        const float n = d.log ? std::log(v / d.min) / std::log(d.max / d.min) : (v - d.min) / (d.max - d.min);
        return std::clamp(n, 0.f, 1.f);
    }
    static float fromN(int id, float n) {
        const hv::ParamDef& d = hv::kDefs[id];
        n = std::clamp(n, 0.f, 1.f);
        float v = d.log ? d.min * std::pow(d.max / d.min, n) : d.min + n * (d.max - d.min);
        if (d.integer) v = std::round(v);
        return v;
    }
    int hit(float px, float py) const {
        for (size_t i = 0; i < ctrls.size(); ++i) {
            const Ctrl& c = ctrls[i];
            if (!visible(c)) continue;
            const float m = c.type == kMini ? 4.f : 8.f;
            if (px >= c.x - m && px <= c.x + c.w + m && py >= c.y && py <= c.y + c.h) return (int)i;
        }
        return -1;
    }
    void dragTo(float px) {
        const Ctrl& c = ctrls[drag];
        const float v = fromN(c.id, (px - c.x) / c.w);
        values[c.id] = v; setParameterValue(c.id, v);
    }
    void setOne(int id, float v) {
        editParameter(id, true);
        values[id] = v; setParameterValue(id, v);
        editParameter(id, false);
        if (id == hv::kShape) updateGeom();
        repaint();
    }
    void applyPreset(int k) {
        preset = k;
        for (int i = 0; i < hv::kNumInParams; ++i) {
            if (i == hv::kMix || i == hv::kWidth || i == hv::kOrder || i == hv::kWetGain || i == hv::kInMode || i == hv::kOutMode || i == hv::kLatMode) continue;   // output settings stay
            setOne(i, (i >= hv::kDir && i < hv::kDir + 12) ? hv::kDefs[i].def : hv::kPresets[k].v[i]);   // presets: default directions
        }
    }

    // ---------------------------------------------------------------- menus
    int menuCount(const Ctrl& c) const { return c.id == kPresetCtrl ? hv::kNumPresets : hv::kNumShapes; }
    const char* menuName(const Ctrl& c, int k) const { return c.id == kPresetCtrl ? hv::kPresets[k].name : hv::kShapeNames[k]; }
    int menuCurrent(const Ctrl& c) const {
        return c.id == kPresetCtrl ? preset : std::clamp((int)std::lround(values[hv::kShape]), 0, hv::kNumShapes - 1);
    }
    void choose(const Ctrl& c, int k) {
        if (c.id == kPresetCtrl) applyPreset(k);
        else setOne(hv::kShape, (float)k);
    }
    int popupItem(float px, float py) const {
        const Ctrl& c = ctrls[openMenu];
        const float y0 = c.y + c.h;
        if (px < c.x || px > c.x + c.w || py < y0) return -1;
        const int k = (int)((py - y0) / 22.f);
        return k < menuCount(c) ? k : -1;
    }
    void drawMenu(const Ctrl& c) {
        fontSize(12); textAlign(ALIGN_LEFT | ALIGN_MIDDLE); fillColor(Color(200, 200, 205));
        text(c.x, c.y + 9, c.label, nullptr);
        beginPath(); roundedRect(c.x, c.y + 18, c.w, 24, 5); fillColor(Color(50, 50, 58)); fill();
        strokeColor(ccol(c.col, 160)); strokeWidth(1); stroke();
        const int cur = menuCurrent(c);
        fillColor(Color(230, 230, 235));
        text(c.x + 8, c.y + 30, cur >= 0 ? menuName(c, cur) : "-", nullptr);
        beginPath(); moveTo(c.x + c.w - 16, c.y + 27); lineTo(c.x + c.w - 8, c.y + 27); lineTo(c.x + c.w - 12, c.y + 33);
        closePath(); fillColor(ccol(c.col)); fill();
    }
    void drawPopup() {
        const Ctrl& c = ctrls[openMenu];
        const int n = menuCount(c), cur = menuCurrent(c);
        const float y0 = c.y + c.h;
        beginPath(); roundedRect(c.x, y0, c.w, n * 22.f + 4, 5); fillColor(Color(16, 16, 20, 245)); fill();
        strokeColor(ccol(c.col, 200)); strokeWidth(1); stroke();
        const int hv_ = (mx >= c.x && mx <= c.x + c.w && my >= y0) ? (int)((my - y0) / 22.f) : -1;
        fontSize(12); textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
        for (int k = 0; k < n; ++k) {
            if (k == hv_) { beginPath(); rect(c.x + 2, y0 + 2 + k * 22.f, c.w - 4, 22); fillColor(ccol(c.col, 60)); fill(); }
            fillColor(k == cur ? ccol(c.col) : Color(210, 210, 215));
            text(c.x + 10, y0 + 13 + k * 22.f, menuName(c, k), nullptr);
        }
    }
    static int segCount(int id) { return id == hv::kOrder ? 7 : (id == hv::kLatMode ? 4 : (kAmbi ? 3 : 2)); }   // kInMode / kOutMode: Mono Stereo (Ambi)
    static float segValue(int id, int k) { return id == hv::kOrder ? (float)(k + 1) : (float)k; }
    static void segLabel(int id, int k, char* b, size_t n) {
        static const char* in[3] = {"Mono", "Stereo", "Ambi"};
        static const char* lat[4] = {"5ms", "11ms", "21ms", "HQ"};
        if (id == hv::kOrder) std::snprintf(b, n, "%d", k + 1);
        else if (id == hv::kLatMode) std::snprintf(b, n, "%s", lat[k]);
        else std::snprintf(b, n, "%s", in[k]);
    }
    void drawSegment(const Ctrl& c) {
        fontSize(12); textAlign(ALIGN_LEFT | ALIGN_MIDDLE); fillColor(Color(200, 200, 205));
        text(c.x, c.y + 10, c.label, nullptr);
        const int cur = (int)std::lround(values[c.id]);
        if (c.id == hv::kOrder) {
            char t[32]; std::snprintf(t, sizeof t, "%d ch", (cur + 1) * (cur + 1));
            textAlign(ALIGN_RIGHT | ALIGN_MIDDLE); fillColor(Color(150, 150, 155)); text(c.x + c.w, c.y + 10, t, nullptr);
        } else if (cur == 2 && c.id == hv::kInMode && !hv::kIOLinked) {
            textAlign(ALIGN_RIGHT | ALIGN_MIDDLE); fillColor(Color(150, 150, 155)); text(c.x + c.w, c.y + 10, "FOA in", nullptr);
        }
        const int nseg = segCount(c.id);
        const float bw = c.w / nseg;
        fontSize(nseg > 3 ? 12 : 11);
        for (int k = 0; k < nseg; ++k) {
            const bool on = std::lround(segValue(c.id, k)) == cur;
            beginPath(); roundedRect(c.x + k * bw + 1, c.y + 20, bw - 2, 22, 4);
            fillColor(on ? ccol(cSpace) : Color(55, 55, 62)); fill();
            char b[16]; segLabel(c.id, k, b, sizeof b);
            textAlign(ALIGN_CENTER | ALIGN_MIDDLE); fillColor(on ? Color(20, 20, 24) : Color(170, 170, 175));
            text(c.x + k * bw + bw / 2, c.y + 31, b, nullptr);
        }
    }

    // ---------------------------------------------------------------- sliders
    static void fmt(int id, float v, char* buf, size_t n) {
        const hv::ParamDef& d = hv::kDefs[id];
        if (!std::strcmp(d.unit, "Hz") && v >= 1000) std::snprintf(buf, n, "%.1fk Hz", v / 1000);
        else if (d.integer) std::snprintf(buf, n, "%d", (int)std::lround(v));
        else if (d.min < 0) std::snprintf(buf, n, "%+.2f %s", v, d.unit);
        else if (std::fabs(v) < 10) std::snprintf(buf, n, "%.2f %s", v, d.unit);
        else std::snprintf(buf, n, "%.0f %s", v, d.unit);
    }
    void drawSlider(const Ctrl& c) {
        const hv::ParamDef& d = hv::kDefs[c.id];
        const Color col = ccol(c.col);
        char t[48];
        fmt(c.id, values[c.id], t, sizeof t);
        fontSize(12);
        textAlign(ALIGN_LEFT | ALIGN_MIDDLE); fillColor(Color(200, 200, 205)); text(c.x, c.y + 10, c.label, nullptr);
        textAlign(ALIGN_RIGHT | ALIGN_MIDDLE); fillColor(Color(150, 150, 155)); text(c.x + c.w, c.y + 10, t, nullptr);
        const float ty = c.y + 28;
        beginPath(); roundedRect(c.x, ty - 3, c.w, 6, 3); fillColor(Color(55, 55, 62)); fill();
        const float xv = c.x + toN(c.id, values[c.id]) * c.w;
        const bool bip = d.min < 0 && d.max > 0;
        const float x0 = bip ? c.x + toN(c.id, 0.f) * c.w : c.x;
        if (bip) { beginPath(); rect(x0 - 0.5f, ty - 6, 1, 12); fillColor(Color(120, 120, 128)); fill(); }
        const float lo = std::min(x0, xv), hi = std::max(x0, xv);
        beginPath(); roundedRect(lo, ty - 3, std::max(hi - lo, 1.f), 6, 3); fillColor(col); fill();
        beginPath(); circle(xv, ty, 7); fillColor(Color(230, 230, 235)); fill();
        strokeColor(col); strokeWidth(2); stroke();
    }

    void drawMini(const Ctrl& c) {
        const hv::ParamDef& d = hv::kDefs[c.id];
        const Color col = ccol(c.col);
        char t[16];
        if (!std::strcmp(d.unit, "deg")) std::snprintf(t, sizeof t, "%+.0f\xC2\xB0", values[c.id]);
        else std::snprintf(t, sizeof t, "%+.2f", values[c.id]);
        fontSize(9); textAlign(ALIGN_CENTER | ALIGN_MIDDLE); fillColor(Color(150, 150, 155));
        text(c.x + c.w / 2, c.y + 6, t, nullptr);
        const float ty = c.y + 18;
        beginPath(); roundedRect(c.x, ty - 2, c.w, 4, 2); fillColor(Color(55, 55, 62)); fill();
        const float xv = c.x + toN(c.id, values[c.id]) * c.w, x0 = c.x + toN(c.id, 0.f) * c.w;
        beginPath(); roundedRect(std::min(x0, xv), ty - 2, std::max(std::fabs(xv - x0), 1.f), 4, 2); fillColor(col); fill();
        beginPath(); circle(xv, ty, 5); fillColor(Color(230, 230, 235)); fill();
        strokeColor(col); strokeWidth(1.5f); stroke();
    }

    // ---------------------------------------------------------------- live widgets
    void drawRotationDials() {
        const float x = 20 + (COLW + COLGAP) + 12 + (COLW - 24) - 12;
        for (int k = 0; k < 6; ++k) {
            const float cy = 248 + k * 42 + 26;
            const float an = values[hv::kOutAngle + k];
            const bool moving = std::fabs(values[hv::kSpdXW + k]) > 1e-4f;
            beginPath(); circle(x, cy, 11); strokeColor(Color(80, 80, 90)); strokeWidth(1.5f); stroke();
            beginPath(); moveTo(x, cy); lineTo(x + 10 * std::cos(an), cy - 10 * std::sin(an));
            strokeColor(moving ? ccol(cSilence) : Color(100, 100, 110)); strokeWidth(2); stroke();
        }
    }

    static float meter(float v) { return std::clamp(1.f + 20.f * std::log10(v + 1e-9f) / 60.f, 0.f, 1.f); }   // 60 dB scale

    void drawStreamMeters() {
        for (int s = 0; s < 4; ++s) {
            const float x = SPX + COLW - 24 - 8, y = 198 + s * 47 + 6, h = 34;
            beginPath(); rect(x, y, 6, h); fillColor(Color(50, 50, 58)); fill();
            const float m = meter(values[hv::kOutStream + s] * values[hv::kLvlHarm + s]);
            beginPath(); rect(x, y + h * (1 - m), 6, h * m); fillColor(ccol(cHarm + s)); fill();
        }
    }

    // spectrum of the last analysed frame, each bin split into its H/T/N/F share
    void drawSpectrum() {
        beginPath(); roundedRect(SPX, SPY, SPW, SPH, 5); fillColor(Color(26, 26, 32)); fill();
        fontSize(9); textAlign(ALIGN_LEFT | ALIGN_TOP); fillColor(Color(110, 110, 118));
        text(SPX + 4, SPY + 3, "SPECTRUM  H/T/N/F", nullptr);
        const hv::Engine* e = eng();
        if (!e) {
            fontSize(9); textAlign(ALIGN_CENTER | ALIGN_MIDDLE); fillColor(Color(150, 90, 90));
            text(SPX + SPW / 2, SPY + SPH / 2, "spettro live non disponibile", nullptr);
            return;
        }
        const hv::Splitter& sp = e->splitter(0);
        const float* mag = sp.magnitude();
        const int cols = 70, B = hv::Splitter::BINS;
        const float bw = SPW / cols, y1 = SPY + SPH - 4, hmax = SPH - 18;
        for (int c = 0; c < cols; ++c) {
            const int k0 = std::max(1, (int)(2.f * std::pow(B / 2.f, (float)c / cols)));
            const int k1 = std::max(k0 + 1, (int)(2.f * std::pow(B / 2.f, (float)(c + 1) / cols)));
            float m = 0, share[4] = {0, 0, 0, 0};
            for (int k = k0; k < k1 && k < B; ++k) {
                m = std::max(m, mag[k]);
                for (int s = 0; s < 4; ++s) share[s] += sp.maskOf(s)[k] * mag[k];
            }
            float tot = share[0] + share[1] + share[2] + share[3] + 1e-12f;
            const float h = meter(m / 600.f) * hmax;             // ~0 dB for a full-scale sine (2048 sqrt-Hann frame)
            float y = y1;
            for (int s = 0; s < 4; ++s) {
                const float hs = h * share[s] / tot * std::clamp(values[hv::kLvlHarm + s], 0.f, 1.f);
                if (hs < 0.3f) continue;
                beginPath(); rect(SPX + c * bw, y - hs, bw - 0.5f, hs); fillColor(ccol(cHarm + s, 220)); fill();
                y -= hs;
            }
        }
    }

    // ---------------------------------------------------------------- 4D view
    void updateGeom() {
        const int sh = std::clamp((int)std::lround(values[hv::kShape]), 0, hv::kNumShapes - 1);
        geo.buildGeometryOnly(sh);
        edges.clear();
        float dmin = 1e9f, D[16][16];
        for (int i = 0; i < 16; ++i)
            for (int j = 0; j < 16; ++j) {
                float s2 = 0;
                for (int k = 0; k < 4; ++k) { const float d = geo.point(i)[k] - geo.point(j)[k]; s2 += d * d; }
                D[i][j] = std::sqrt(s2);
                if (i < j && D[i][j] > 1e-3f) dmin = std::min(dmin, D[i][j]);
            }
        for (int i = 0; i < 16; ++i)
            for (int j = i + 1; j < 16; ++j)
                if (D[i][j] > 1e-3f && D[i][j] < dmin * 1.03f) edges.push_back({i, j});
    }

    void rotate(float* v) const {
        static const int pa[6] = {0, 1, 2, 0, 0, 1};
        static const int pb[6] = {3, 3, 3, 1, 2, 2};
        for (int k = 0; k < 6; ++k) {
            const float an = values[hv::kOutAngle + k], c = std::cos(an), s = std::sin(an);
            const float a = v[pa[k]], b = v[pb[k]];
            v[pa[k]] = a * c - b * s;
            v[pb[k]] = a * s + b * c;
        }
    }

    // 4D -> 3D perspective along W, then fixed oblique 3D view (x front, y left, z up)
    void project(const float* v, float& sx, float& sy, float& f) const {
        const float cx = VX + (VW - 40) * 0.5f, cy = COLY + 200, R = 88;
        f = 3.f / (4.f - std::clamp(v[3], -2.5f, 2.5f));
        const float x = v[0] * f, y = v[1] * f, z = v[2] * f;
        const float ca = 0.8253f, sa = 0.5646f, ce = 0.9394f, se = 0.3429f;
        const float xr = x * ca - y * sa, yr = x * sa + y * ca;
        sx = cx - R * yr;
        sy = cy - R * (z * ce - xr * se);
    }

    float silence(float w) const {
        const float soft = std::max(values[hv::kSoft], 0.005f);
        return 0.5f * (1.f - std::tanh((w - values[hv::kSilence]) / soft));
    }

    void drawViz() {
        const hv::Engine* E = eng();
        beginPath(); roundedRect(VX, COLY, VW, COLH, 8); fillColor(Color(28, 28, 34)); fill();
        fontSize(17); textAlign(ALIGN_LEFT | ALIGN_MIDDLE); fillColor(ccol(cSpace));
        text(VX + 12, 38, "4D", nullptr);
        fontSize(12); fillColor(Color(150, 150, 155));
        text(VX + 42, 39, hv::kShapeNames[std::clamp((int)std::lround(values[hv::kShape]), 0, hv::kNumShapes - 1)], nullptr);

        const float e = expl();
        float q[16][4], sx[16], sy[16], f[16], sl[16], lv[16], sc4[4];
        hv::Engine::shapeScale(values, sc4);
        for (int i = 0; i < 16; ++i) {
            const float* P = geo.point(i);
            float d[4]; hv::Engine::dirFromParams(values, geo.groupOf(i), d);
            for (int k = 0; k < 4; ++k) q[i][k] = P[k] * sc4[k] + e * d[k];
            rotate(q[i]);
            project(q[i], sx[i], sy[i], f[i]);
            sl[i] = silence(q[i][3]);
            lv[i] = meter(values[hv::kOutLine + i]);
        }
        float ox, oy, of; const float o[4] = {0, 0, 0, 0}; project(o, ox, oy, of);

        // reference axes
        {
            static const float ax[3][4] = {{0.6f, 0, 0, 0}, {0, 0.6f, 0, 0}, {0, 0, 0.6f, 0}};
            static const char* an[3] = {"x", "y", "z"};
            fontSize(10); textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
            for (int k = 0; k < 3; ++k) {
                float tx, ty, tf; project(ax[k], tx, ty, tf);
                beginPath(); moveTo(ox, oy); lineTo(tx, ty); strokeColor(Color(65, 65, 75)); strokeWidth(1); stroke();
                fillColor(Color(90, 90, 100)); text(tx + (tx - ox) * 0.12f, ty + (ty - oy) * 0.12f, an[k], nullptr);
            }
        }

        // diffusion: every line exchanges energy through the mixing matrix (hub)
        const float diff = values[hv::kDiffusion];
        for (int i = 0; i < 16; ++i) {
            beginPath(); moveTo(ox, oy); lineTo(sx[i], sy[i]);
            strokeColor(Color(200, 200, 210, int(8 + 55 * diff * (0.3f + 0.7f * lv[i])))); strokeWidth(1); stroke();
        }

        // edges: solid inside a cell, faint between cells (exploded view)
        for (const auto& ed : edges) {
            const int i = ed.first, j = ed.second;
            const bool same = geo.groupOf(i) == geo.groupOf(j) || e < 0.02f;
            const float a = std::min(sl[i], sl[j]);
            const Color col = same ? lineCol(i, int(40 + 150 * a)) : Color(120, 120, 130, int(15 + 35 * a * (1.f - e)));
            beginPath(); moveTo(sx[i], sy[i]); lineTo(sx[j], sy[j]);
            strokeColor(col); strokeWidth(same ? 1.4f : 1.f); stroke();
        }

        // vertices = delay lines: size from W perspective, glow = live energy, hollow = in silence
        for (int i = 0; i < 16; ++i) {
            const float r = 2.5f + 3.f * f[i];
            if (lv[i] > 0.02f) {
                beginPath(); circle(sx[i], sy[i], r + 10.f * lv[i]);
                fillColor(lineCol(i, int(70 * lv[i] * sl[i]))); fill();
            }
            beginPath(); circle(sx[i], sy[i], r);
            if (sl[i] > 0.5f) { fillColor(lineCol(i, int(80 + 175 * sl[i]))); fill(); }
            else { strokeColor(lineCol(i, int(60 + 120 * sl[i]))); strokeWidth(1.2f); stroke(); }
        }

        // explosion vectors
        static const char* lab[4] = {"H", "T", "N", "F"};
        for (int s = 0; s < (hv::kSpectral ? 4 : 0); ++s) {
            float d[4]; hv::Engine::dirFromParams(values, s, d);
            const float len = std::max(e, 0.12f);
            float v[4] = {d[0] * len, d[1] * len, d[2] * len, d[3] * len};
            rotate(v);
            float tx, ty, tf; project(v, tx, ty, tf);
            const int a = e < 0.02f ? 90 : 255;
            beginPath(); moveTo(ox, oy); lineTo(tx, ty); strokeColor(ccol(cHarm + s, a)); strokeWidth(2.f); stroke();
            const float ang = std::atan2(ty - oy, tx - ox);
            beginPath(); moveTo(tx, ty);
            lineTo(tx - 8 * std::cos(ang - 0.4f), ty - 8 * std::sin(ang - 0.4f));
            lineTo(tx - 8 * std::cos(ang + 0.4f), ty - 8 * std::sin(ang + 0.4f));
            closePath(); fillColor(ccol(cHarm + s, a)); fill();
            fontSize(11); textAlign(ALIGN_CENTER | ALIGN_MIDDLE); fillColor(ccol(cHarm + s, a));
            text(tx + 10 * std::cos(ang), ty + 10 * std::sin(ang), lab[s], nullptr);
        }

        // W gauge: silence plane, absorption, line positions
        const float gx = VX + VW - 26, gy0 = COLY + 50, gy1 = DBY - 30;
        auto wy = [&](float w) { return gy1 - (std::clamp(w, -2.5f, 2.5f) + 2.5f) / 5.f * (gy1 - gy0); };
        beginPath(); roundedRect(gx - 3, gy0, 6, gy1 - gy0, 3); fillColor(Color(50, 50, 58)); fill();
        const float yt = wy(values[hv::kSilence]);
        beginPath(); rect(gx - 9, gy0, 18, std::max(yt - gy0, 0.f));
        fillColor(Color(170, 130, 255, int(25 + 90 * values[hv::kAbsorb]))); fill();
        beginPath(); moveTo(gx - 11, yt); lineTo(gx + 11, yt); strokeColor(ccol(cSilence)); strokeWidth(2); stroke();
        for (int i = 0; i < 16; ++i) {
            const float y = wy(q[i][3]);
            const float half = 5.f + 9.f * lv[i];
            beginPath(); moveTo(gx - half, y); lineTo(gx + half, y);
            strokeColor(lineCol(i, int(110 + 145 * lv[i]))); strokeWidth(1.5f + 1.5f * lv[i]); stroke();
        }
        fontSize(10); textAlign(ALIGN_CENTER | ALIGN_MIDDLE); fillColor(Color(120, 120, 128));
        text(gx, gy0 - 10, "W", nullptr);
        text(gx, gy1 + 10, "silence", nullptr);

        drawDecay(E);
        drawDelayBars(E, sl, lv);
    }

    // RT60 envelope + predelay, with the damping (high band) as a second, faster curve
    void drawDecay(const hv::Engine*) {
        const float x0 = VX + VW - 190, y0 = COLY + 30, w = 150, h = 54;
        beginPath(); roundedRect(x0, y0, w, h, 4); fillColor(Color(22, 22, 28)); fill();
        const float rt = values[hv::kRT60], pd = values[hv::kPredelay] * 0.001f + 0.043f;
        const float T = std::max(rt * 1.1f + pd, 0.2f);
        // high band: one-pole loss per pass ~ shortens decay as damping lowers (visual approximation)
        const float rtHi = rt * std::clamp(values[hv::kDamp] / 12000.f, 0.15f, 1.f);
        for (int b = 0; b < 2; ++b) {
            const float r = b == 0 ? rt : rtHi;
            beginPath();
            for (int k = 0; k <= 60; ++k) {
                const float t = T * k / 60.f;
                const float db = t < pd ? -60.f : -60.f * (t - pd) / r;
                const float yy = y0 + h - 6 - (std::clamp(db, -60.f, 0.f) + 60.f) / 60.f * (h - 14);
                if (k == 0) moveTo(x0 + 4, yy); else lineTo(x0 + 4 + (w - 8) * k / 60.f, yy);
            }
            strokeColor(b == 0 ? ccol(cSpace) : ccol(cSpace, 90)); strokeWidth(1.5f); stroke();
        }
        char t[48]; std::snprintf(t, sizeof t, "RT60 %.1fs  pre %.0fms", rt, pd * 1000.f);
        fontSize(9); textAlign(ALIGN_LEFT | ALIGN_TOP); fillColor(Color(130, 130, 138)); text(x0 + 4, y0 + 2, t, nullptr);
    }

    // one bar per delay line: height = delay length, glow = energy, hollow = silenced
    void drawDelayBars(const hv::Engine* E, const float* sl, const float* lv) {
        const float x0 = VX + 12, w = VW - 24, bw = w / 16.f;
        fontSize(9); textAlign(ALIGN_LEFT | ALIGN_TOP); fillColor(Color(110, 110, 118));
        text(x0, DBY - 14, "DELAY LINES (ms)  - altezza = lunghezza, luce = energia", nullptr);
        float ms[16], mmax = 1.f;
        for (int i = 0; i < 16; ++i) { ms[i] = E ? E->delayMs(i) : 0.f; mmax = std::max(mmax, ms[i]); }
        if (!E) {
            fontSize(9); textAlign(ALIGN_CENTER | ALIGN_MIDDLE); fillColor(Color(150, 90, 90));
            text(x0 + w / 2, DBY + DBH / 2 - 8, "lunghezze live non disponibili", nullptr);
        }
        for (int i = 0; i < 16; ++i) {
            const float h = (DBH - 16) * ms[i] / mmax, x = x0 + i * bw + 2, y = DBY + DBH - 14 - h;
            beginPath(); rect(x, y, bw - 4, h);
            if (sl[i] > 0.5f) { fillColor(lineCol(i, int(60 + 195 * std::max(lv[i], 0.15f)))); fill(); }
            else { strokeColor(lineCol(i, 120)); strokeWidth(1); stroke(); }
            char t[8]; std::snprintf(t, sizeof t, "%.0f", ms[i]);
            textAlign(ALIGN_CENTER | ALIGN_TOP); fillColor(Color(120, 120, 128));
            text(x + (bw - 4) / 2, DBY + DBH - 11, t, nullptr);
        }
    }

    // ---------------------------------------------------------------- tooltips
    static const char* tip(int id) {
        if (id >= hv::kDir && id < hv::kDir + 12)
            return "Direzione di esplosione della componente: Az/El nello spazio 3D, W > 0 verso il silenzio, W < 0 lontano. I preset la riportano al default.";
        switch (id) {
            case kPresetCtrl: return "Preset: cambia solo lo spazio (forma, silenzio, rotazioni, esplosione). Mix, Width e Ambi Order restano invariati.";
            case hv::kShape: return "Forma 4D della stanza: i suoi 16 punti sono le 16 linee di ritardo.";
            case hv::kSizeX: case hv::kSizeY: case hv::kSizeZ: return "Dimensione della forma lungo l'asse: determina le lunghezze dei ritardi.";
            case hv::kSizeW: return "Dimensione lungo la quarta dimensione.";
            case hv::kRT60: return "Tempo di decadimento di 60 dB (curva in alto a destra nel pannello 4D).";
            case hv::kDamp: return "Assorbimento delle alte: curva tenue nel grafico di decadimento.";
            case hv::kDiffusion: return "Quanto le linee si mescolano (raggi verso il centro nel pannello 4D).";
            case hv::kSilence: return "Piano del silenzio lungo W (linea viola nell'indicatore W).";
            case hv::kSoft: return "Morbidezza del bordo del silenzio.";
            case hv::kAbsorb: return "Il silenzio assorbe energia (intensita' della zona viola).";
            case hv::kSpdXW: case hv::kSpdYW: case hv::kSpdZW: return "Rotazione in un piano con W: porta la coda dentro e fuori dal silenzio. Segno = verso.";
            case hv::kSpdXY: case hv::kSpdXZ: case hv::kSpdYZ: return "Rotazione nello spazio 3D: panning rotativo. Segno = verso.";
            case hv::kExplode: return "Sezione esplosa: separa H/T/N/F in celle distinte (frecce nel pannello 4D).";
            case hv::kSeparation: return "Nettezza della separazione armoniche/transienti.";
            case hv::kLvlHarm: case hv::kLvlPerc: case hv::kLvlNoise: case hv::kLvlForm:
                return "Livello della componente (barra a destra = energia in ingresso; spettro sotto = quota per frequenza).";
            case hv::kPredelay: return "Ritardo prima della coda. La latenza dell'analisi spettrale viene sottratta: con Predelay >= latenza non si sente.";
            case hv::kLatMode: return "Latenza della separazione spettrale (solo sul riverbero): 5/11/21 ms con filtri FIR a fase lineare, HQ = STFT classica 43 ms.";
            case hv::kWidth: return "Larghezza stereo del riverbero.";
            case hv::kOrder: return "Ordine ambisonico: canali usati = (ordine+1)^2.";
            case hv::kMix: return "Bilanciamento dry/wet a potenza costante. Non cambia con i preset.";
            case hv::kOutMode: return "Formato di uscita: Mono (ch 1), Stereo (ch 1-2) o Ambi (ACN/SN3D, ordine selezionabile).";
            case hv::kInMode: return hv::kIOLinked
                ? "Formato di ingresso: Mono (ch 1), Stereo (ch 1-2) o Ambi (ACN/SN3D: la direzione della sorgente orienta l'iniezione)."
                : kAmbi
                ? "Ingresso: Mono (L+R), Stereo (L/R su ch 1-2) o Ambi (FOA: usa ACN 0-3 per orientare l'iniezione nelle linee; il dry passa tutti i canali)."
                : "Ingresso: Mono (L+R) o Stereo.";
            case hv::kWetGain: return "Guadagno del riverbero (dB). Il livello e' gia' compensato rispetto a RT60. Non cambia con i preset.";
            default: return "";
        }
    }
    void drawTip() {
        const char* t = tip(ctrls[hover].id);
        if (!t || !*t) return;
        const char* hint = ctrls[hover].type == kSlider ? "Rotella: regolazione fine - click destro: default." : "Click per scegliere.";
        const float W = 270, pad = 8;
        fontSize(12); textAlign(ALIGN_LEFT | ALIGN_TOP);
        float b1[4], b2[4];
        textBoxBounds(0, 0, W, t, nullptr, b1);
        fontSize(10); textBoxBounds(0, 0, W, hint, nullptr, b2);
        const float h1 = b1[3] - b1[1], h2 = b2[3] - b2[1];
        const float bw = W + 2 * pad, bh = h1 + h2 + 3 * pad;
        float x = mx + 14, y = my + 18;
        if (x + bw > BW - 4) x = BW - 4 - bw;
        if (y + bh > BH - 4) y = my - 10 - bh;
        beginPath(); roundedRect(x, y, bw, bh, 6); fillColor(Color(12, 12, 14, 235)); fill();
        strokeColor(Color(90, 90, 100)); strokeWidth(1); stroke();
        fontSize(12); fillColor(Color(225, 225, 230)); textBox(x + pad, y + pad, W, t, nullptr);
        fontSize(10); fillColor(Color(140, 140, 148)); textBox(x + pad, y + 2 * pad + h1, W, hint, nullptr);
    }

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(UIHyperVerb)
};

UI* createUI() { return new UIHyperVerb(); }

END_NAMESPACE_DISTRHO
