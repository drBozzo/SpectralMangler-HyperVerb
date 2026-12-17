#include "DistrhoUI.hpp"
#include "PluginExploder.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

USE_NAMESPACE_DGL;

START_NAMESPACE_DISTRHO

namespace exui {
constexpr float BW = DISTRHO_UI_DEFAULT_WIDTH, BH = DISTRHO_UI_DEFAULT_HEIGHT;
constexpr float COLW = 230, COLGAP = 10, COLY = 20, COLH = 490;
constexpr float VX = 20 + 3 * (COLW + COLGAP), VW = BW - 20 - VX;
constexpr float VCX = VX + VW / 2, VCY = COLY + 250, VR = 185;          // top-down sphere
constexpr float SPX = 300, SPY = 530, SPW = 700, SPH = 80;               // spectrum (bottom bar)
enum CType { kSlider, kSegment };
struct Ctrl { CType type; int id, col; float x, y, w, h; const char* label; };
}
using namespace exui;

class UIExploder : public UI {
public:
    UIExploder() : UI(DISTRHO_UI_DEFAULT_WIDTH, DISTRHO_UI_DEFAULT_HEIGHT) {
        loadSharedResources();
        for (int i = 0; i < ex::kNumParams; ++i) values[i] = ex::def(i).def;
        build();
        const double sf = getScaleFactor();
        if (sf != 1.0) setSize(uint(BW * sf), uint(BH * sf));
        setGeometryConstraints(uint(BW * 0.5 * sf), uint(BH * 0.5 * sf), true);
    }

protected:
    void parameterChanged(uint32_t i, float v) override {
        if (i >= (uint32_t)ex::kNumParams) return;
        values[i] = v;
        repaint();
    }

    void onNanoDisplay() override {
        const float s = sc();
        scale(s, s);
        fontFace(NANOVG_DEJAVU_SANS_TTF);
        beginPath(); rect(0, 0, BW, BH); fillColor(Color(22, 22, 26)); fill();

        static const char* titles[3] = {"FORMAT", "VECTORS", ""};
        for (int c = 0; c < 3; ++c) {
            const float cx = 20 + c * (COLW + COLGAP);
            beginPath(); roundedRect(cx, COLY, COLW, COLH, 8); fillColor(Color(34, 34, 40)); fill();
            fontSize(17); textAlign(ALIGN_LEFT | ALIGN_MIDDLE); fillColor(Color(230, 230, 235));
            text(cx + 12, 38, titles[c], nullptr);
        }
        for (int st = 0; st < ex::NS; ++st) {                     // block titles
            const float bx = 20 + (1 + st / 2) * (COLW + COLGAP) + 12, by = blockY(st);
            fontSize(13); textAlign(ALIGN_LEFT | ALIGN_MIDDLE); fillColor(scol(st));
            char t[32]; std::snprintf(t, sizeof t, "%s  %s", ex::kStreamTag[st], ex::kStreamName[st]);
            text(bx, by, t, nullptr);
        }
        fontSize(10); textAlign(ALIGN_LEFT | ALIGN_TOP); fillColor(Color(120, 120, 128));
        textBox(32, 412, COLW - 24,
                "Ogni componente viaggia in linea retta dal centro al suo punto di arrivo. "
                "Explode = posizione lungo il vettore (al centro il suono e' non direzionale). "
                "Trascina le frecce nella vista dall'alto; l'elevazione e' indicata accanto. "
                "Output Direct: H/T/N/F sui canali 1-4.", nullptr);

        beginPath(); roundedRect(20, 520, BW - 40, 100, 8); fillColor(Color(34, 34, 40)); fill();
        textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
        fontSize(21); fillColor(Color(90, 90, 100)); text(36, 558, "Exploder", nullptr);
        fontSize(9); text(36, 580, "spectral exploded view", nullptr);
        text(36, 593, "H / T / N / F on vectors", nullptr);

        for (const Ctrl& c : ctrls) if (visible(c)) { if (c.type == kSlider) drawSlider(c); else drawSegment(c); }
        drawLevelMeters();
        drawSpectrum();
        drawView();
        if (tipShown && hover >= 0) drawTip();
    }

    void uiIdle() override {
        repaint();
        if (hover < 0 || tipShown || drag >= 0) return;
        if (std::chrono::steady_clock::now() - hoverT > std::chrono::milliseconds(1500)) tipShown = true;
    }

    bool onMouse(const MouseEvent& ev) override {
        const float s = sc();
        const float px = ev.pos.getX() / s, py = ev.pos.getY() / s;
        tipShown = false;
        hoverT = std::chrono::steady_clock::now();
        if (!ev.press) {
            if (drag >= 0) { editParameter(ctrls[drag].id, false); drag = -1; return true; }
            if (handle >= 0) { const int b = handleParam(handle); editParameter(b, false); editParameter(b + 1, false); handle = -1; return true; }
            return false;
        }
        if (ev.button == 1) {
            const int h = hitHandle(px, py);
            if (h >= 0) {
                handle = h;
                const int b = handleParam(h);
                editParameter(b, true); editParameter(b + 1, true);
                dragHandle(px, py);
                return true;
            }
        }
        const int ci = hit(px, py);
        if (ci < 0) return false;
        const Ctrl& c = ctrls[ci];
        if (ev.button != 1) { setOne(c.id, ex::def(c.id).def); return true; }
        if (c.type == kSegment) {
            const int nseg = segN(c.id);
            const int k = std::clamp((int)((px - c.x) / (c.w / nseg)), 0, nseg - 1);
            setOne(c.id, (float)(c.id == ex::kOrder ? k + 1 : k));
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
        if (handle >= 0) { dragHandle(mx, my); return true; }
        const int h = hit(mx, my);
        if (h != hover) { hover = h; hoverT = std::chrono::steady_clock::now(); tipShown = false; }
        return false;
    }

    bool onScroll(const ScrollEvent& ev) override {
        const float s = sc();
        const int ci = hit(ev.pos.getX() / s, ev.pos.getY() / s);
        if (ci < 0 || ctrls[ci].type != kSlider) return false;
        const int id = ctrls[ci].id;
        setOne(id, fromN(id, std::clamp(toN(id, values[id]) + (ev.delta.getY() > 0 ? 0.01f : -0.01f), 0.f, 1.f)));
        return true;
    }

private:
    float values[ex::kNumParams];
    std::vector<Ctrl> ctrls;
    int drag = -1, hover = -1, handle = -1;
    bool tipShown = false;
    float mx = 0, my = 0;
    std::chrono::steady_clock::time_point hoverT = std::chrono::steady_clock::now();

    const ex::Engine* eng() const {
        const PluginExploder* p = static_cast<const PluginExploder*>(getPluginInstancePointer());
        return p ? &p->getEngine() : nullptr;
    }

    static float blockY(int s) { return (s % 2 == 0) ? 58.f : 288.f; }

    void build() {
        const float W = COLW - 24, x1 = 32;
        ctrls.push_back({kSegment, ex::kFormat,     -1, x1, 56,  W, 48, "Input"});
        ctrls.push_back({kSegment, ex::kOutFormat,  -1, x1, 106, W, 48, "Output"});
        ctrls.push_back({kSegment, ex::kOrder,      -1, x1, 156, W, 48, "Ambi Order"});
        ctrls.push_back({kSlider,  ex::kExplode,    -1, x1, 210, W, 48, "Explode"});
        ctrls.push_back({kSlider,  ex::kSeparation, -1, x1, 258, W, 48, "Separation"});
        ctrls.push_back({kSlider,  ex::kImage,      -1, x1, 306, W, 48, "Dry Image"});
        ctrls.push_back({kSegment, ex::kLatMode,    -1, x1, 354, W, 48, "Latency"});
        static const char* lab[3] = {"Level", "Azimuth", "Elevation"};
        for (int s = 0; s < ex::NS; ++s) {
            const float bx = 20 + (1 + s / 2) * (COLW + COLGAP) + 12, by = blockY(s) + 14;
            ctrls.push_back({kSlider, ex::kLvl + s, s, bx, by, W - 14, 40, lab[0]});
            for (int k = 0; k < 2; ++k)
                ctrls.push_back({kSlider, ex::kVec + 2 * s + k, s, bx, by + 46.f * (k + 1), W, 42, lab[k + 1]});
        }
    }

    static Color scol(int s, int a = 255) {
        switch (s) {
            case 0:  return Color(240, 205, 60, a);
            case 1:  return Color(255, 150, 60, a);
            case 2:  return Color(220, 90, 200, a);
            case 3:  return Color(120, 220, 120, a);
            default: return Color(80, 200, 255, a);
        }
    }

    static int segN(int id) { return id == ex::kOrder ? 7 : (id == ex::kOutFormat || id == ex::kLatMode ? 4 : 3); }
    float sc() const { return std::min(getWidth() / BW, getHeight() / BH); }
    bool visible(const Ctrl& c) const {
        return c.id != ex::kOrder || std::lround(values[ex::kFormat]) == 2 || std::lround(values[ex::kOutFormat]) == 2;
    }

    static float toN(int id, float v) { const ex::ParamDef& d = ex::def(id); return std::clamp((v - d.min) / (d.max - d.min), 0.f, 1.f); }
    static float fromN(int id, float n) {
        const ex::ParamDef& d = ex::def(id);
        float v = d.min + std::clamp(n, 0.f, 1.f) * (d.max - d.min);
        return d.integer ? std::round(v) : v;
    }
    int hit(float px, float py) const {
        for (size_t i = 0; i < ctrls.size(); ++i) {
            const Ctrl& c = ctrls[i];
            if (!visible(c)) continue;
            if (px >= c.x - 8 && px <= c.x + c.w + 8 && py >= c.y && py <= c.y + c.h) return (int)i;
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
        repaint();
    }

    // ------------------------------------------------------------ top view (listener at the centre)
    // orthographic from above: front = up, left = left; elevation shown as label / ring
    static void toScreen(const float* v, float& sx, float& sy) { sx = VCX - VR * v[1]; sy = VCY - VR * v[0]; }
    int handleParam(int h) const { return ex::kVec + 2 * h; }   // h = component
    int hitHandle(float px, float py) const {
        for (int h = ex::NS - 1; h >= 0; --h) {
            const int b = handleParam(h);
            float v[3], sx, sy; ex::dirOf(values[b], values[b + 1], v); toScreen(v, sx, sy);
            if ((px - sx) * (px - sx) + (py - sy) * (py - sy) < 120.f) return h;
        }
        return -1;
    }
    void dragHandle(float px, float py) {
        const int b = handleParam(handle);
        const float x = -(py - VCY) / VR, y = -(px - VCX) / VR;
        const float r = std::min(std::sqrt(x * x + y * y), 1.f);
        const float az = std::atan2(y, x) * 180.f / (float)M_PI;
        const float el = (values[b + 1] < 0.f ? -1.f : 1.f) * std::acos(r) * 180.f / (float)M_PI;   // keeps hemisphere
        values[b] = az; setParameterValue(b, az);
        values[b + 1] = el; setParameterValue(b + 1, el);
    }

    // ------------------------------------------------------------ drawing
    void drawSlider(const Ctrl& c) {
        const ex::ParamDef& d = ex::def(c.id);
        const Color col = c.col >= 0 ? scol(c.col) : Color(200, 200, 205);
        char t[32];
        if (!std::strcmp(d.unit, "deg")) std::snprintf(t, sizeof t, "%+.0f deg", values[c.id]);
        else std::snprintf(t, sizeof t, "%.2f", values[c.id]);
        fontSize(11);
        textAlign(ALIGN_LEFT | ALIGN_MIDDLE); fillColor(Color(200, 200, 205)); text(c.x, c.y + 9, c.label, nullptr);
        textAlign(ALIGN_RIGHT | ALIGN_MIDDLE); fillColor(Color(150, 150, 155)); text(c.x + c.w, c.y + 9, t, nullptr);
        const float ty = c.y + 26;
        beginPath(); roundedRect(c.x, ty - 3, c.w, 6, 3); fillColor(Color(55, 55, 62)); fill();
        const float xv = c.x + toN(c.id, values[c.id]) * c.w;
        const bool bip = d.min < 0 && d.max > 0;
        const float x0 = bip ? c.x + toN(c.id, 0.f) * c.w : c.x;
        if (bip) { beginPath(); rect(x0 - 0.5f, ty - 6, 1, 12); fillColor(Color(120, 120, 128)); fill(); }
        const float lo = std::min(x0, xv), hi = std::max(x0, xv);
        beginPath(); roundedRect(lo, ty - 3, std::max(hi - lo, 1.f), 6, 3); fillColor(col); fill();
        beginPath(); circle(xv, ty, 6.5f); fillColor(Color(230, 230, 235)); fill();
        strokeColor(col); strokeWidth(2); stroke();
    }

    void drawSegment(const Ctrl& c) {
        fontSize(12); textAlign(ALIGN_LEFT | ALIGN_MIDDLE); fillColor(Color(200, 200, 205));
        text(c.x, c.y + 10, c.label, nullptr);
        const int cur = (int)std::lround(values[c.id]);
        const bool ord = c.id == ex::kOrder;
        if (ord) {
            char t[16]; std::snprintf(t, sizeof t, "%d ch", (cur + 1) * (cur + 1));
            textAlign(ALIGN_RIGHT | ALIGN_MIDDLE); fillColor(Color(150, 150, 155)); text(c.x + c.w, c.y + 10, t, nullptr);
        }
        static const char* fm0[4] = {"Mono", "Stereo", "Ambi", "Direct"};
        static const char* lt[4] = {"5ms", "11ms", "21ms", "HQ"};
        const char* const* fm = c.id == ex::kLatMode ? lt : fm0;
        const int nseg = segN(c.id);
        const float bw = c.w / nseg;
        for (int k = 0; k < nseg; ++k) {
            const int val = ord ? k + 1 : k;
            const bool on = val == cur;
            beginPath(); roundedRect(c.x + k * bw + 1, c.y + 20, bw - 2, 22, 4);
            fillColor(on ? Color(80, 200, 255) : Color(55, 55, 62)); fill();
            char b[8]; if (ord) std::snprintf(b, sizeof b, "%d", val); else std::snprintf(b, sizeof b, "%s", fm[k]);
            textAlign(ALIGN_CENTER | ALIGN_MIDDLE); fillColor(on ? Color(20, 20, 24) : Color(170, 170, 175));
            fontSize(11); text(c.x + k * bw + bw / 2, c.y + 31, b, nullptr);
        }
    }

    static float meter(float v) { return std::clamp(1.f + 20.f * std::log10(v + 1e-9f) / 60.f, 0.f, 1.f); }

    void drawLevelMeters() {
        for (int s = 0; s < ex::NS; ++s) {
            const float x = 20 + (1 + s / 2) * (COLW + COLGAP) + 12 + COLW - 24 - 7, y = blockY(s) + 18, h = 32;
            beginPath(); rect(x, y, 6, h); fillColor(Color(50, 50, 58)); fill();
            const float m = meter(values[ex::kOutLvl + s] * values[ex::kLvl + s]);
            beginPath(); rect(x, y + h * (1 - m), 6, h * m); fillColor(scol(s)); fill();
        }
    }

    void drawSpectrum() {
        beginPath(); roundedRect(SPX, SPY, SPW, SPH, 5); fillColor(Color(26, 26, 32)); fill();
        fontSize(9); textAlign(ALIGN_LEFT | ALIGN_TOP); fillColor(Color(110, 110, 118));
        text(SPX + 4, SPY + 3, "SPECTRUM  H / T / N / F", nullptr);
        const ex::Engine* e = eng();
        if (!e) {
            textAlign(ALIGN_CENTER | ALIGN_MIDDLE); fillColor(Color(150, 90, 90));
            text(SPX + SPW / 2, SPY + SPH / 2, "spettro live non disponibile", nullptr);
            return;
        }
        const hv::Splitter& sp = e->splitter();
        const float* mag = sp.magnitude();
        const int cols = 140, B = hv::Splitter::BINS;
        const float bw = SPW / cols, y1 = SPY + SPH - 4, hmax = SPH - 18;
        for (int c = 0; c < cols; ++c) {
            const int k0 = std::max(1, (int)(2.f * std::pow(B / 2.f, (float)c / cols)));
            const int k1 = std::max(k0 + 1, (int)(2.f * std::pow(B / 2.f, (float)(c + 1) / cols)));
            float m = 0, share[4] = {0, 0, 0, 0};
            for (int k = k0; k < k1 && k < B; ++k) {
                m = std::max(m, mag[k]);
                for (int s = 0; s < 4; ++s) share[s] += sp.maskOf(s)[k] * mag[k];
            }
            const float tot = share[0] + share[1] + share[2] + share[3] + 1e-12f;
            const float h = meter(m / 600.f) * hmax;
            float y = y1;
            for (int s = 0; s < 4; ++s) {
                const float hs = h * share[s] / tot * std::clamp(values[ex::kLvl + s], 0.f, 1.f);
                if (hs < 0.3f) continue;
                beginPath(); rect(SPX + c * bw, y - hs, bw - 0.5f, hs); fillColor(scol(s, 220)); fill();
                y -= hs;
            }
        }
    }

    void drawView() {
        beginPath(); roundedRect(VX, COLY, VW, COLH, 8); fillColor(Color(28, 28, 34)); fill();
        fontSize(17); textAlign(ALIGN_LEFT | ALIGN_MIDDLE); fillColor(Color(80, 200, 255));
        text(VX + 12, 38, "TOP VIEW", nullptr);
        fontSize(10); fillColor(Color(120, 120, 128)); text(VX + 100, 39, "centro = ascoltatore", nullptr);

        // horizon circle, elevation rings (30 / 60 deg) and axes
        beginPath(); circle(VCX, VCY, VR); strokeColor(Color(70, 70, 82)); strokeWidth(1.5f); stroke();
        for (int k = 1; k <= 2; ++k) {
            beginPath(); circle(VCX, VCY, VR * std::cos(k * 30.f * (float)M_PI / 180.f));
            strokeColor(Color(55, 55, 64)); strokeWidth(1); stroke();
        }
        beginPath(); moveTo(VCX, VCY - VR); lineTo(VCX, VCY + VR); moveTo(VCX - VR, VCY); lineTo(VCX + VR, VCY);
        strokeColor(Color(55, 55, 64)); strokeWidth(1); stroke();
        fontSize(10); textAlign(ALIGN_CENTER | ALIGN_MIDDLE); fillColor(Color(120, 120, 128));
        text(VCX, VCY - VR - 10, "front", nullptr); text(VCX, VCY + VR + 10, "back", nullptr);
        text(VCX - VR - 18, VCY, "left", nullptr); text(VCX + VR + 18, VCY, "right", nullptr);
        fontSize(9); fillColor(Color(90, 90, 100));
        text(VCX + 4 + VR * 0.866f, VCY - 7, "30", nullptr); text(VCX + 4 + VR * 0.5f, VCY - 7, "60", nullptr);
        beginPath(); circle(VCX, VCY, 4); fillColor(Color(200, 200, 205)); fill();     // listener / centre

        const bool direct = std::lround(values[ex::kOutFormat]) == 3;
        const float e = values[ex::kExplode];
        for (int s = 0; s < ex::NS; ++s) {
            float b[3];
            ex::dirOf(values[ex::kVec + 2 * s + 0], values[ex::kVec + 2 * s + 1], b);
            float bx, by; toScreen(b, bx, by);
            const float ex_ = VCX + e * (bx - VCX), ey = VCY + e * (by - VCY);
            // straight vector centre -> B: travelled part solid, remaining part dim
            beginPath(); moveTo(VCX, VCY); lineTo(ex_, ey); strokeColor(scol(s, direct ? 90 : 230)); strokeWidth(2.2f); stroke();
            beginPath(); moveTo(ex_, ey); lineTo(bx, by); strokeColor(scol(s, 70)); strokeWidth(1.2f); stroke();
            const float ang = std::atan2(by - VCY, bx - VCX);
            const float L = std::sqrt((bx - VCX) * (bx - VCX) + (by - VCY) * (by - VCY));
            if (L > 4.f) {
                beginPath(); moveTo(bx, by);
                lineTo(bx - 11 * std::cos(ang - 0.45f), by - 11 * std::sin(ang - 0.45f));
                lineTo(bx - 11 * std::cos(ang + 0.45f), by - 11 * std::sin(ang + 0.45f));
                closePath(); fillColor(scol(s)); fill();
            } else { beginPath(); circle(bx, by, 7); strokeColor(scol(s)); strokeWidth(1.5f); stroke(); }
            char t[24]; std::snprintf(t, sizeof t, "%s %+.0f", ex::kStreamTag[s], values[ex::kVec + 2 * s + 1]);
            fontSize(10); textAlign(ALIGN_LEFT | ALIGN_MIDDLE); fillColor(scol(s));
            text(bx + 10, by - 10, t, nullptr);

            // current position: size = directivity (distance from centre), glow = level
            const float lv = meter(values[ex::kOutLvl + s] * values[ex::kLvl + s]);
            if (lv > 0.02f) { beginPath(); circle(ex_, ey, 8 + 14 * lv); fillColor(scol(s, int(80 * lv))); fill(); }
            beginPath(); circle(ex_, ey, 4 + 4 * e); fillColor(scol(s)); fill();
        }
        if (direct) {
            fontSize(11); textAlign(ALIGN_CENTER | ALIGN_MIDDLE); fillColor(Color(220, 220, 225));
            text(VCX, COLY + COLH - 22, "DIRECT OUT:  ch1 H   ch2 T   ch3 N   ch4 F  (posizioni ignorate)", nullptr);
        }
    }

    static const char* tip(int id) {
        if (id == ex::kFormat) return "Formato di ingresso: Mono (ch 1), Stereo (ch 1-2), Ambi (ACN/SN3D: la separazione usa il canale W).";
        if (id == ex::kOutFormat) return "Formato di uscita: Mono, Stereo, Ambi (ordine selezionabile) o Direct (H/T/N/F sui canali 1-4, uno per speaker).";
        if (id == ex::kOrder) return "Ordine ambisonico: canali usati = (ordine+1)^2.";
        if (id == ex::kExplode) return "Posizione lungo i vettori: 0 = tutte al centro (omni), 1 = sul punto di arrivo.";
        if (id == ex::kSeparation) return "Nettezza della separazione armoniche/transienti.";
        if (id == ex::kLatMode) return "Latenza: 5/11/21 ms con filtri FIR a fase lineare ricavati dalle maschere (equalizzatore a banco di filtri). HQ = STFT classica, 43 ms. Reaper compensa automaticamente.";
        if (id == ex::kImage) return "Quanto dell'immagine originale (ritardata della latenza) resta. 0 = solo componenti esplose.";
        if (id >= ex::kLvl && id < ex::kVec) return "Livello della componente (barra = energia).";
        if (id >= ex::kVec && id < ex::kOutFormat) return "Punto di arrivo del vettore che parte dal centro. Az: +90 sinistra, -90 destra. El: +90 sopra. Trascinabile nella vista dall'alto (l'emisfero resta quello attuale).";
        return "";
    }
    void drawTip() {
        const char* t = tip(ctrls[hover].id);
        if (!t || !*t) return;
        const float W = 270, pad = 8;
        fontSize(12); textAlign(ALIGN_LEFT | ALIGN_TOP);
        float b1[4]; textBoxBounds(0, 0, W, t, nullptr, b1);
        const float bh = (b1[3] - b1[1]) + 2 * pad, bw = W + 2 * pad;
        float x = mx + 14, y = my + 18;
        if (x + bw > BW - 4) x = BW - 4 - bw;
        if (y + bh > BH - 4) y = my - 10 - bh;
        beginPath(); roundedRect(x, y, bw, bh, 6); fillColor(Color(12, 12, 14, 235)); fill();
        strokeColor(Color(90, 90, 100)); strokeWidth(1); stroke();
        fillColor(Color(225, 225, 230)); textBox(x + pad, y + pad, W, t, nullptr);
    }

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(UIExploder)
};

UI* createUI() { return new UIExploder(); }

END_NAMESPACE_DISTRHO
