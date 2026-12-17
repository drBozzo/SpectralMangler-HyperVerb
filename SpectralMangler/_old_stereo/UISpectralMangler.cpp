#include "DistrhoUI.hpp"
#include "params.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>
#include <utility>
#include <initializer_list>
#include <chrono>

USE_NAMESPACE_DGL;

START_NAMESPACE_DISTRHO

namespace {
constexpr float BW = DISTRHO_UI_DEFAULT_WIDTH, BH = DISTRHO_UI_DEFAULT_HEIGHT;
constexpr float COLW = 225, COLGAP = 10, COLY = 20, COLH = 470;
constexpr float ROW0 = 66, ROWH = 52;
enum CType { kToggle, kRange, kSlider };
struct Ctrl { CType type; int a, b, func; float x, y, w, h; const char* label; };
}

class UISpectralMangler : public UI {
public:
    UISpectralMangler() : UI(DISTRHO_UI_DEFAULT_WIDTH, DISTRHO_UI_DEFAULT_HEIGHT) {
        loadSharedResources();
        for (int i = 0; i < sm::kNumParams; ++i) values[i] = sm::def(i).def;
        build();
        const double sf = getScaleFactor();
        if (sf != 1.0) setSize(uint(BW * sf), uint(BH * sf));
        setGeometryConstraints(uint(BW * 0.5 * sf), uint(BH * 0.5 * sf), true);
    }

protected:
    void parameterChanged(uint32_t i, float v) override {
        if (i < (uint32_t)sm::kNumParams) { values[i] = v; repaint(); }
    }

    void onNanoDisplay() override {
        const float s = sc();
        scale(s, s);
        fontFace(NANOVG_DEJAVU_SANS_TTF);

        beginPath(); rect(0, 0, BW, BH); fillColor(Color(22, 22, 26)); fill();

        static const char* titles[sm::kNumFuncs + 1] = {"GLITCH", "BLENDER", "POISSON", "REPEAT", "TRANSFORM"};
        for (int f = 0; f <= sm::kNumFuncs; ++f) {
            const float cx = 20 + f * (COLW + COLGAP);
            beginPath(); roundedRect(cx, COLY, COLW, COLH, 8); fillColor(Color(34, 34, 40)); fill();
            fontSize(17); textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
            fillColor(funcOn(f) ? fcol(f) : Color(110, 110, 115));
            text(cx + 12, 40, titles[f], nullptr);
        }
        // sezioni della colonna Transform
        {
            const float cx = 20 + sm::kNumFuncs * (COLW + COLGAP) + 12;
            static const char* sec[4] = {"ENERGY", "RESOLUTION", "PHASE", "SATURATION"};
            static const float sy[4] = {62, 150, 306, 392};
            fontSize(10); textAlign(ALIGN_LEFT | ALIGN_MIDDLE); fillColor(Color(120, 120, 128));
            for (int i = 0; i < 4; ++i) text(cx, sy[i], sec[i], nullptr);
        }
        beginPath(); roundedRect(240, 505, 665, 70, 8); fillColor(Color(34, 34, 40)); fill();
        beginPath(); roundedRect(915, 505, 270, 70, 8); fillColor(Color(34, 34, 40)); fill();

        textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
        fontSize(22); fillColor(Color(90, 90, 100)); text(24, 530, "SpectralMangler", nullptr);
        fontSize(10); text(24, 554, "glitch-blender-poisson-repeat-transform", nullptr);

        for (const Ctrl& c : ctrls) {
            if (c.type == kToggle) drawToggle(c); else drawSlider(c);
        }
        if (tipShown && hover != kNoHover) drawTip();
    }

    // tooltip: compare dopo 1.5 s di mouse fermo sullo stesso elemento
    void uiIdle() override {
        if (hover == kNoHover || tipShown || drag >= 0) return;
        if (std::chrono::steady_clock::now() - hoverT > std::chrono::milliseconds(1500)) {
            tipShown = true;
            repaint();
        }
    }

    bool onMouse(const MouseEvent& ev) override {
        const float s = sc();
        const float px = ev.pos.getX() / s, py = ev.pos.getY() / s;
        if (tipShown) { tipShown = false; repaint(); }
        hoverT = std::chrono::steady_clock::now();
        if (!ev.press) {
            if (drag >= 0) { editParameter(drag, false); drag = -1; return true; }
            return false;
        }
        const int ci = hit(px, py);
        if (ci < 0) return false;
        const Ctrl& c = ctrls[ci];
        if (ev.button != 1) {                       // click destro: valore di default
            const int id = pick(c, px);
            editParameter(id, true); setVal(id, sm::def(id).def); editParameter(id, false);
            return true;
        }
        if (c.type == kToggle) {
            editParameter(c.a, true); setVal(c.a, values[c.a] > 0.5f ? 0.f : 1.f); editParameter(c.a, false);
            return true;
        }
        drag = pick(c, px); dragCtrl = ci;
        editParameter(drag, true);
        dragTo(px);
        return true;
    }

    bool onMotion(const MotionEvent& ev) override {
        const float s = sc();
        mx = ev.pos.getX() / s; my = ev.pos.getY() / s;
        if (drag >= 0) { dragTo(mx); return true; }
        const int h = hoverAt(mx, my);
        if (h != hover) {
            hover = h;
            hoverT = std::chrono::steady_clock::now();
            if (tipShown) { tipShown = false; repaint(); }
        }
        return false;
    }

    bool onScroll(const ScrollEvent& ev) override {
        const float s = sc();
        const float px = ev.pos.getX() / s, py = ev.pos.getY() / s;
        const int ci = hit(px, py);
        if (ci < 0 || ctrls[ci].type == kToggle) return false;
        const Ctrl& c = ctrls[ci];
        const int id = pick(c, px);
        float n = std::clamp(toN(id, values[id]) + float(ev.delta.getY()) * 0.01f, 0.f, 1.f);
        n = order(c, id, n);
        editParameter(id, true); setVal(id, fromN(id, n)); editParameter(id, false);
        return true;
    }

private:
    float values[sm::kNumParams];
    std::vector<Ctrl> ctrls;
    int drag = -1, dragCtrl = -1;

    // ---- tooltip ----
    static constexpr int kNoHover = -1000;
    int hover = kNoHover;               // >=0 indice controllo, -1-f titolo colonna f
    bool tipShown = false;
    float mx = 0, my = 0;
    std::chrono::steady_clock::time_point hoverT = std::chrono::steady_clock::now();

    int hoverAt(float px, float py) const {
        const int ci = hit(px, py);
        if (ci >= 0) return ci;
        for (int f = 0; f <= sm::kNumFuncs; ++f) {
            const float cx = 20 + f * (COLW + COLGAP);
            if (px >= cx && px <= cx + 140 && py >= 26 && py <= 54) return -1 - f;
        }
        return kNoHover;
    }

    static const char* funcTip(int f) {
        switch (f) {
            case 0: return "GLITCH - congela singoli bin o gruppi di bin (freeze con fase che avanza), mentre il resto dello spettro continua a scorrere.";
            case 1: return "BLENDER - sposta casualmente i bin verso altri indici: lo spettro viene rimescolato.";
            case 2: return "POISSON - muta e smuta rapidamente gruppi di bin: il suono si sgretola in una nuvola.";
            case 3: return "REPEAT - gruppi di bin ripetono in loop i loro ultimi frame: effetto 'sistema incartato'.";
            default: return "TRANSFORM - riscrive il contenuto dei bin (modulo e fase). Ogni % indica la quota di bin colpiti (Min-Max casuale). Con piu' interruttori accesi, ogni bin ne usa uno a caso.";
        }
    }

    static const char* paramTip(int id) {
        using namespace sm;
        switch (id) {
            case kBypass: return "Bypass - esclude l'effetto (latenza invariata).";
            case kMix: return "Mix - bilanciamento tra segnale originale e processato.";
            case kOut: return "Output - guadagno d'uscita.";
            case kSpreadMin: return "Spread - larghezza stereo per bin: 0% mono, 100% stereo originale. Valore casuale per bin, rinnovato a ogni evento.";
            case kCrossMin: return "Cross - quota di ogni bin inviata al canale opposto: 0% nessuna, 50% mono, 100% L/R scambiati.";
            case kFbMin: return "Feedback - l'uscita processata rientra nel frame successivo (anche nella memoria di Repeat). Limitato: non clippa e decade sempre.";
            case kBlurOn: return "Blur - attiva lo sfocamento temporale dei bin.";
            case kBlurMin: return "Blur - tempo di media del modulo di ogni bin (10 ms - 3 s): code tipo riverbero, freeze morbidi.";
            case kEInv: return "Invert - anti-spettro: nei bin vicini i picchi diventano buchi e viceversa.";
            case kEDice: return "Dice - guadagno casuale per bin (+-24 dB).";
            case kERecip: return "1/M - modulo reciproco normalizzato: i bin deboli diventano forti.";
            case kEMin: return "Energy - quota di bin colpiti dalle trasformazioni d'energia.";
            case kWindow: return "Window - finestra di sintesi. Diversa da Hann = modulazioni e ronzii di degrado.";
            case kPxMin: return "Pixel - bitcrush in frequenza: blocchi di 8 bin con lo stesso modulo medio.";
            case kShMin: return "S&H - bitcrush nel tempo: il bin resta fermo per 2-16 frame e poi salta.";
            case kPRobot: return "Robot - fase a zero: timbro metallico intonato (~86 Hz a 44.1 kHz).";
            case kPWhisper: return "Whisper - fase casuale: suono sussurrato/rumoroso.";
            case kPQuant: return "Quant - fase quantizzata a 90 gradi: degrado digitale.";
            case kPFreeze: return "Freeze - fase congelata con modulo vivo: sbavature.";
            case kPMin: return "Phase - quota di bin colpiti dalle trasformazioni di fase.";
            case kSTanh: return "Tanh - saturazione nel tempo sul segnale processato; la % Saturation ne regola il drive.";
            case kSGamma: return "Gamma - esponente casuale sul modulo (0.3-3): appiattisce o rende rado lo spettro.";
            case kSQuant: return "Quant - modulo quantizzato a gradini di 6 dB.";
            case kSMin: return "Saturation - quota di bin colpiti (Gamma/Quant) e drive del Tanh.";
            default: break;
        }
        for (int f = 0; f < kNumFuncs; ++f) {
            const int o = id - kFuncStart[f];
            if (o < 0 || o >= kFuncSize[f]) continue;
            switch (o) {
                case oOn: return funcTip(f);
                case oWMin: return "Width - quanti bin adiacenti colpisce ogni evento.";
                case oDMin: return "Density - eventi al secondo (processo di Poisson): interventi fitti o sporadici.";
                case oHMin: return "Hold - durata di ogni evento.";
                case oFMin: return "Fade - tempo di entrata/uscita dell'effetto sul bin.";
                case oFLo: return "Freq - banda in cui cadono gli eventi.";
                case oXMin:
                    switch (f) {
                        case 0: return "Amount - quanto il freeze sostituisce il suono originale.";
                        case 1: return "Shift - spostamento massimo dei bin (in bin, verso l'alto o il basso).";
                        case 2: return "Depth - profondita' del mute.";
                        default: return "Loop - lunghezza del frammento ripetuto.";
                    }
                case oSMin: return "Speed - velocita' di rilettura del loop: <1 inceppato, >1 salta frame.";
                default: break;
            }
        }
        return "";
    }

    void drawTip() {
        const char* t;
        bool slider = false;
        if (hover >= 0) {
            const Ctrl& c = ctrls[hover];
            t = paramTip(c.a);
            slider = c.type != kToggle;
        } else {
            t = funcTip(-1 - hover);
        }
        if (!t || !*t) return;
        const char* hint = slider ? "Trascina: maniglia piu' vicina - rotella: regolazione fine - click destro: default."
                                  : "Click destro: default.";
        const float W = 270, pad = 8;
        fontFace(NANOVG_DEJAVU_SANS_TTF);
        fontSize(12);
        textAlign(ALIGN_LEFT | ALIGN_TOP);
        float b1[4], b2[4];
        textBoxBounds(0, 0, W, t, nullptr, b1);
        fontSize(10);
        textBoxBounds(0, 0, W, hint, nullptr, b2);
        const float h1 = b1[3] - b1[1], h2 = b2[3] - b2[1];
        const float bw = W + 2 * pad, bh = h1 + h2 + 3 * pad;
        float x = mx + 14, y = my + 18;
        if (x + bw > BW - 4) x = BW - 4 - bw;
        if (y + bh > BH - 4) y = my - 10 - bh;
        beginPath(); roundedRect(x, y, bw, bh, 6);
        fillColor(Color(12, 12, 14, 235)); fill();
        strokeColor(Color(90, 90, 100)); strokeWidth(1); stroke();
        fontSize(12); fillColor(Color(225, 225, 230));
        textBox(x + pad, y + pad, W, t, nullptr);
        fontSize(10); fillColor(Color(140, 140, 148));
        textBox(x + pad, y + 2 * pad + h1, W, hint, nullptr);
    }

    float sc() const { return std::min(getWidth() / BW, getHeight() / BH); }

    static Color fcol(int f) {
        switch (f) {
            case 0: return Color(80, 200, 255);
            case 1: return Color(255, 150, 60);
            case 2: return Color(220, 90, 200);
            case 3: return Color(120, 220, 120);
            case 4: return Color(240, 205, 60);
            default: return Color(200, 200, 205);
        }
    }
    bool funcOn(int f) const {
        return f >= sm::kNumFuncs || values[sm::kFuncStart[f] + sm::oOn] > 0.5f;
    }

    void build() {
        static const char* lab[5] = {"Width", "Density", "Hold", "Fade", "Freq"};
        static const char* xn[sm::kNumFuncs] = {"Amount", "Shift", "Depth", "Loop"};
        static const int pa[7] = {sm::oWMin, sm::oDMin, sm::oHMin, sm::oFMin, sm::oFLo, sm::oXMin, sm::oSMin};
        static const int pb[7] = {sm::oWMax, sm::oDMax, sm::oHMax, sm::oFMax, sm::oFHi, sm::oXMax, sm::oSMax};
        for (int f = 0; f < sm::kNumFuncs; ++f) {
            const float cx = 20 + f * (COLW + COLGAP);
            const int b = sm::kFuncStart[f];
            const int rows = sm::kFuncSize[f] > sm::oSMax ? 7 : 6;
            ctrls.push_back({kToggle, b + sm::oOn, -1, f, cx + COLW - 76, 28, 64, 24, nullptr});
            for (int r = 0; r < rows; ++r)
                ctrls.push_back({kRange, b + pa[r], b + pb[r], f, cx + 12, ROW0 + r * ROWH, COLW - 24, 44,
                                 r < 5 ? lab[r] : (r == 5 ? xn[f] : "Speed")});
        }
        // colonna Transform
        {
            const int T = sm::kNumFuncs;        // indice colore giallo
            const float x0 = 20 + T * (COLW + COLGAP) + 12, W = COLW - 24;
            auto toggles = [&](float y, std::initializer_list<std::pair<int, const char*>> items) {
                const int n = (int)items.size();
                const float tw = (W - (n - 1) * 5) / n;
                int i = 0;
                for (const auto& it : items) ctrls.push_back({kToggle, it.first, -1, T, x0 + i++ * (tw + 5), y, tw, 22, it.second});
            };
            toggles(72, {{sm::kEInv, "INVERT"}, {sm::kEDice, "DICE"}, {sm::kERecip, "1/M"}});
            ctrls.push_back({kRange, sm::kEMin, sm::kEMax, T, x0, 98, W, 44, "Energy"});
            ctrls.push_back({kSlider, sm::kWindow, -1, T, x0, 158, W, 44, "Window"});
            ctrls.push_back({kRange, sm::kPxMin, sm::kPxMax, T, x0, 204, W, 44, "Pixel (freq)"});
            ctrls.push_back({kRange, sm::kShMin, sm::kShMax, T, x0, 250, W, 44, "S&H (time)"});
            toggles(316, {{sm::kPRobot, "ROBOT"}, {sm::kPWhisper, "WHISP"}, {sm::kPQuant, "QUANT"}, {sm::kPFreeze, "FREEZE"}});
            ctrls.push_back({kRange, sm::kPMin, sm::kPMax, T, x0, 342, W, 44, "Phase"});
            toggles(402, {{sm::kSTanh, "TANH"}, {sm::kSGamma, "GAMMA"}, {sm::kSQuant, "QUANT"}});
            ctrls.push_back({kRange, sm::kSMin, sm::kSMax, T, x0, 428, W, 44, "Saturation"});
        }
        const int G = sm::kNumFuncs + 1;        // controlli globali (grigio)
        ctrls.push_back({kRange, sm::kSpreadMin, sm::kSpreadMax, G, 252, 512, 130, 44, "Spread"});
        ctrls.push_back({kRange, sm::kCrossMin, sm::kCrossMax, G, 394, 512, 130, 44, "Cross"});
        ctrls.push_back({kRange, sm::kFbMin, sm::kFbMax, G, 536, 512, 130, 44, "Feedback"});
        ctrls.push_back({kToggle, sm::kBlurOn, -1, G, 680, 526, 50, 28, "BLUR"});
        ctrls.push_back({kRange, sm::kBlurMin, sm::kBlurMax, G, 742, 512, 150, 44, "Blur"});
        ctrls.push_back({kToggle, sm::kBypass, -1, G, 925, 526, 62, 28, "BYPASS"});
        ctrls.push_back({kSlider, sm::kMix, -1, G, 997, 512, 80, 44, "Mix"});
        ctrls.push_back({kSlider, sm::kOut, -1, G, 1087, 512, 92, 44, "Output"});
    }

    static float toN(int id, float v) {
        const sm::ParamDef& d = sm::def(id);
        const float n = d.log ? std::log(v / d.min) / std::log(d.max / d.min) : (v - d.min) / (d.max - d.min);
        return std::clamp(n, 0.f, 1.f);
    }
    static float fromN(int id, float n) {
        const sm::ParamDef& d = sm::def(id);
        n = std::clamp(n, 0.f, 1.f);
        float v = d.log ? d.min * std::pow(d.max / d.min, n) : d.min + n * (d.max - d.min);
        if (d.integer) v = std::round(v);
        return v;
    }

    int hit(float px, float py) const {
        for (size_t i = 0; i < ctrls.size(); ++i) {
            const Ctrl& c = ctrls[i];
            if (px >= c.x - 8 && px <= c.x + c.w + 8 && py >= c.y && py <= c.y + c.h) return (int)i;
        }
        return -1;
    }
    int pick(const Ctrl& c, float px) const {
        if (c.type != kRange) return c.a;
        const float n = (px - c.x) / c.w, na = toN(c.a, values[c.a]), nb = toN(c.b, values[c.b]);
        const float da = std::fabs(n - na), db = std::fabs(n - nb);
        if (da < db) return c.a;
        if (db < da) return c.b;
        return na > 0.5f ? c.a : c.b;
    }
    float order(const Ctrl& c, int id, float n) const {
        if (c.type != kRange) return n;
        return id == c.a ? std::min(n, toN(c.b, values[c.b])) : std::max(n, toN(c.a, values[c.a]));
    }
    void dragTo(float px) {
        const Ctrl& c = ctrls[dragCtrl];
        const float n = order(c, drag, std::clamp((px - c.x) / c.w, 0.f, 1.f));
        setVal(drag, fromN(drag, n));
    }
    void setVal(int id, float v) {
        values[id] = v;
        setParameterValue(id, v);
        repaint();
    }

    static void fmt(int id, float v, char* buf, size_t n) {
        const sm::ParamDef& d = sm::def(id);
        static const char* wn[sm::kNumWindows] = {"Hann", "Hamming", "Blackman", "Triangle", "Rect"};
        if (id == sm::kWindow) std::snprintf(buf, n, "%s", wn[std::clamp((int)std::lround(v), 0, sm::kNumWindows - 1)]);
        else if (d.unit == "Hz" && v >= 1000) std::snprintf(buf, n, "%.1fk", v / 1000);
        else if (d.integer) std::snprintf(buf, n, "%d", (int)std::lround(v));
        else if (std::fabs(v) < 10) std::snprintf(buf, n, "%.1f", v);
        else std::snprintf(buf, n, "%.0f", v);
    }

    void drawToggle(const Ctrl& c) {
        const bool on = values[c.a] > 0.5f;
        const Color col = c.a == sm::kBypass ? Color(230, 70, 70) : fcol(c.func);
        beginPath(); roundedRect(c.x, c.y, c.w, c.h, c.h / 2);
        fillColor(on ? col : Color(55, 55, 62)); fill();
        fontSize(c.w < 60 ? 10 : 12); textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
        fillColor(on ? Color(20, 20, 24) : Color(170, 170, 175));
        text(c.x + c.w / 2, c.y + c.h / 2, c.label ? c.label : (on ? "ON" : "OFF"), nullptr);
    }

    void drawSlider(const Ctrl& c) {
        const bool act = funcOn(c.func);
        const Color col = act ? fcol(c.func) : Color(100, 100, 105);
        const sm::ParamDef& d = sm::def(c.a);

        char va[16], vb[16], t[48];
        fmt(c.a, values[c.a], va, sizeof va);
        if (c.type == kRange) {
            fmt(c.b, values[c.b], vb, sizeof vb);
            std::snprintf(t, sizeof t, "%s - %s %s", va, vb, d.unit.c_str());
        } else {
            std::snprintf(t, sizeof t, "%s %s", va, d.unit.c_str());
        }
        fontSize(12);
        textAlign(ALIGN_LEFT | ALIGN_MIDDLE); fillColor(Color(200, 200, 205)); text(c.x, c.y + 10, c.label, nullptr);
        textAlign(ALIGN_RIGHT | ALIGN_MIDDLE); fillColor(Color(150, 150, 155)); text(c.x + c.w, c.y + 10, t, nullptr);

        const float ty = c.y + 30;
        beginPath(); roundedRect(c.x, ty - 3, c.w, 6, 3); fillColor(Color(55, 55, 62)); fill();

        const float xa = c.x + toN(c.a, values[c.a]) * c.w;
        const float xb = c.type == kRange ? c.x + toN(c.b, values[c.b]) * c.w : xa;
        const float lo = c.type == kRange ? std::min(xa, xb) : c.x;
        const float hi = std::max(xa, xb);
        beginPath(); roundedRect(lo, ty - 3, std::max(hi - lo, 1.f), 6, 3); fillColor(col); fill();

        handle(xa, ty, col);
        if (c.type == kRange) handle(xb, ty, col);
    }
    void handle(float x, float y, const Color& col) {
        beginPath(); circle(x, y, 7);
        fillColor(Color(230, 230, 235)); fill();
        strokeColor(col); strokeWidth(2); stroke();
    }

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(UISpectralMangler)
};

UI* createUI() { return new UISpectralMangler(); }

END_NAMESPACE_DISTRHO
