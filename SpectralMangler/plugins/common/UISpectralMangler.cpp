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
constexpr float COLW = 225, COLGAP = 10, COLY = 20, COLH = 720;
constexpr float ROW0 = 66, ROWH = 50;
enum CType { kToggle, kRange, kSlider };
struct Ctrl { CType type; int a, b, func; float x, y, w, h; const char* label; };
constexpr int kMaster = 5;      // indice colore/colonna dei controlli globali
}

class UISpectralMangler : public UI {
public:
    UISpectralMangler() : UI(DISTRHO_UI_DEFAULT_WIDTH, DISTRHO_UI_DEFAULT_HEIGHT) {
        loadSharedResources();
        for (int i = 0; i < sm::kNumParams; ++i) values[i] = sm::def(i).def;
        for (int f = 0; f <= sm::kNumFuncs; ++f) if (sm::funcEnabled(f)) cols.push_back(f);
        cols.push_back(kMaster);
        build();
        const double sf = getScaleFactor();
        if (sf != 1.0) setSize(uint(BW * sf), uint(BH * sf));
        setGeometryConstraints(uint(BW * 0.5 * sf), uint(BH * 0.5 * sf), true);
    }

protected:
    void parameterChanged(uint32_t i, float v) override {
        if (i < sm::exposed().size()) { values[sm::exposed()[i]] = v; repaint(); }
    }

    void onNanoDisplay() override {
        const float s = sc();
        scale(s, s);
        fontFace(NANOVG_DEJAVU_SANS_TTF);
        beginPath(); rect(0, 0, BW, BH); fillColor(Color(22, 22, 26)); fill();

        static const char* titles[6] = {"GLITCH", "BLENDER", "POISSON", "REPEAT", "TRANSFORM", "MASTER"};
        for (size_t i = 0; i < cols.size(); ++i) {
            const int f = cols[i];
            const float cx = colX(i);
            beginPath(); roundedRect(cx, COLY, COLW, COLH, 8); fillColor(Color(34, 34, 40)); fill();
            fontSize(17); textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
            fillColor(funcOn(f) ? fcol(f) : Color(110, 110, 115));
            text(cx + 12, 40, titles[f], nullptr);
        }
        fontSize(10); textAlign(ALIGN_LEFT | ALIGN_MIDDLE); fillColor(Color(120, 120, 128));
        for (const auto& l : labels) text(l.x, l.y, l.t, nullptr);

        const float mx0 = colX(cols.size() - 1) + 12;
        textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
        fontSize(15); fillColor(Color(90, 90, 100)); text(mx0, 712, DISTRHO_PLUGIN_NAME, nullptr);
        fontSize(10); text(mx0, 730, "spectral ambisonic processor", nullptr);

        for (const Ctrl& c : ctrls) {
            if (c.type == kToggle) drawToggle(c); else drawSlider(c);
        }
        if (tipShown && hover != kNoHover) drawTip();
    }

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
            if (drag >= 0) { edit(drag, false); drag = -1; return true; }
            return false;
        }
        const int ci = hit(px, py);
        if (ci < 0) return false;
        const Ctrl& c = ctrls[ci];
        if (ev.button != 1) {
            const int id = pick(c, px);
            edit(id, true); setVal(id, sm::def(id).def); edit(id, false);
            return true;
        }
        if (c.type == kToggle) {
            const bool on = values[c.a] <= 0.5f;
            if (on && (c.a == sm::kEInv || c.a == sm::kEDice || c.a == sm::kERecip)) {   // mutuamente esclusivi
                for (int id : {sm::kEInv, sm::kEDice, sm::kERecip})
                    if (id != c.a && values[id] > 0.5f) { edit(id, true); setVal(id, 0.f); edit(id, false); }
            }
            edit(c.a, true); setVal(c.a, on ? 1.f : 0.f); edit(c.a, false);
            return true;
        }
        drag = pick(c, px); dragCtrl = ci;
        edit(drag, true);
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
        edit(id, true); setVal(id, fromN(id, n)); edit(id, false);
        return true;
    }

private:
    struct Label { float x, y; const char* t; };
    float values[sm::kNumParams];
    std::vector<int> cols;
    std::vector<Ctrl> ctrls;
    std::vector<Label> labels;
    int drag = -1, dragCtrl = -1;

    static constexpr int kNoHover = -1000;
    int hover = kNoHover;
    bool tipShown = false;
    float mx = 0, my = 0;
    std::chrono::steady_clock::time_point hoverT = std::chrono::steady_clock::now();

    float sc() const { return std::min(getWidth() / BW, getHeight() / BH); }
    static float colX(size_t i) { return 20 + i * (COLW + COLGAP); }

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
        if (f == sm::kNumFuncs) return values[sm::kTOn] > 0.5f;
        return f > sm::kNumFuncs || values[sm::kFuncStart[f] + sm::oOn] > 0.5f;
    }

    void edit(int id, bool start) { const int h = sm::hostIndex(id); if (h >= 0) editParameter(h, start); }
    void setVal(int id, float v) {
        values[id] = v;
        const int h = sm::hostIndex(id);
        if (h >= 0) setParameterValue(h, v);
        repaint();
    }

    void spatialRows(int f, float x0, float W, float y, float step) {
        const int b = sm::spatStart(f);
        labels.push_back({x0, y - 8, "SPACE"});
        static const char* n[4] = {"Azimuth", "Elevation", "Size", "Diffuse"};
        for (int r = 0; r < 4; ++r)
            ctrls.push_back({kRange, b + 2 * r, b + 2 * r + 1, f, x0, y + r * step, W, 44, n[r]});
    }

    void build() {
        static const char* lab[5] = {"Width", "Density", "Hold", "Fade", "Freq"};
        static const char* xn[sm::kNumFuncs] = {"Amount", "Shift", "Depth", "Loop"};
        static const int pa[7] = {sm::oWMin, sm::oDMin, sm::oHMin, sm::oFMin, sm::oFLo, sm::oXMin, sm::oSMin};
        static const int pb[7] = {sm::oWMax, sm::oDMax, sm::oHMax, sm::oFMax, sm::oFHi, sm::oXMax, sm::oSMax};

        for (size_t i = 0; i < cols.size(); ++i) {
            const int f = cols[i];
            const float cx = colX(i), x0 = cx + 12, W = COLW - 24;
            if (f < sm::kNumFuncs) {
                const int b = sm::kFuncStart[f];
                const int rows = sm::kFuncSize[f] > sm::oSMax ? 7 : 6;
                ctrls.push_back({kToggle, b + sm::oOn, -1, f, cx + COLW - 76, 28, 64, 24, nullptr});
                for (int r = 0; r < rows; ++r)
                    ctrls.push_back({kRange, b + pa[r], b + pb[r], f, x0, ROW0 + r * ROWH, W, 44,
                                     r < 5 ? lab[r] : (r == 5 ? xn[f] : "Speed")});
                spatialRows(f, x0, W, ROW0 + rows * ROWH + 16, ROWH);
            } else if (f == 4) {
                auto toggles = [&](float y, std::initializer_list<std::pair<int, const char*>> items) {
                    const int n = (int)items.size();
                    const float tw = (W - (n - 1) * 5) / n;
                    int j = 0;
                    for (const auto& it : items) ctrls.push_back({kToggle, it.first, -1, 4, x0 + j++ * (tw + 5), y, tw, 22, it.second});
                };
                ctrls.push_back({kToggle, sm::kTOn, -1, 4, cx + COLW - 76, 28, 64, 24, nullptr});
                labels.push_back({x0, 62, "ENERGY (one at a time)"});
                toggles(72, {{sm::kEInv, "INVERT"}, {sm::kEDice, "DICE"}, {sm::kERecip, "1/M"}});
                ctrls.push_back({kRange, sm::kEMin, sm::kEMax, 4, x0, 98, W, 44, "Energy"});
                labels.push_back({x0, 150, "RESOLUTION"});
                ctrls.push_back({kSlider, sm::kWindow, -1, 4, x0, 158, W, 44, "Window"});
                ctrls.push_back({kRange, sm::kPxMin, sm::kPxMax, 4, x0, 204, W, 44, "Pixel (freq)"});
                ctrls.push_back({kRange, sm::kShMin, sm::kShMax, 4, x0, 250, W, 44, "S&H (time)"});
                labels.push_back({x0, 304, "PHASE"});
                toggles(314, {{sm::kPRobot, "ROBOT"}, {sm::kPWhisper, "WHISP"}, {sm::kPQuant, "QUANT"}, {sm::kPFreeze, "FREEZE"}});
                ctrls.push_back({kRange, sm::kPMin, sm::kPMax, 4, x0, 340, W, 44, "Phase"});
                labels.push_back({x0, 392, "SATURATION"});
                toggles(402, {{sm::kSTanh, "TANH"}, {sm::kSGamma, "GAMMA"}, {sm::kSQuant, "QUANT"}});
                ctrls.push_back({kRange, sm::kSMin, sm::kSMax, 4, x0, 428, W, 44, "Saturation"});
                ctrls.push_back({kRange, sm::kTHoldMin, sm::kTHoldMax, 4, x0, 482, W, 44, "Hold"});
                spatialRows(4, x0, W, 544, 46);
            } else {
                labels.push_back({x0, 62, "I/O / ENGINE"});
                ctrls.push_back({kSlider, sm::kInFmt, -1, kMaster, x0, 70, W, 44, "Input"});
                ctrls.push_back({kSlider, sm::kOutFmt, -1, kMaster, x0, 116, W, 44, "Output format"});
                ctrls.push_back({kSlider, sm::kLatMode, -1, kMaster, x0, 162, W, 44, "Latency"});
                ctrls.push_back({kSlider, sm::kThreads, -1, kMaster, x0, 208, W, 44, "Threads"});
                labels.push_back({x0, 262, "ENCODER (unprocessed bins)"});
                ctrls.push_back({kSlider, sm::kBaseAz, -1, kMaster, x0, 270, W, 44, "Azimuth"});
                ctrls.push_back({kSlider, sm::kBaseEl, -1, kMaster, x0, 316, W, 44, "Elevation"});
                ctrls.push_back({kSlider, sm::kBaseWidth, -1, kMaster, x0, 362, W, 44, "Width"});
                labels.push_back({x0, 418, "FEEDBACK / BLUR"});
                ctrls.push_back({kRange, sm::kFbMin, sm::kFbMax, kMaster, x0, 426, W, 44, "Feedback"});
                ctrls.push_back({kToggle, sm::kBlurOn, -1, kMaster, x0, 478, 64, 22, "BLUR"});
                ctrls.push_back({kRange, sm::kBlurMin, sm::kBlurMax, kMaster, x0, 504, W, 44, "Blur"});
                labels.push_back({x0, 562, "OUTPUT"});
                ctrls.push_back({kToggle, sm::kBypass, -1, kMaster, x0, 572, 84, 24, "BYPASS"});
                ctrls.push_back({kSlider, sm::kMix, -1, kMaster, x0, 604, W, 44, "Mix"});
                ctrls.push_back({kSlider, sm::kOut, -1, kMaster, x0, 650, W, 44, "Output"});
            }
        }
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

    void fmt(int id, float v, char* buf, size_t n) const {
        static const char* wn[sm::kNumWindows] = {"Hann", "Hamming", "Blackman", "Triangle", "Rect"};
        static const char* fm[sm::kNumFormats] = {"Mono", "Stereo", "1st", "2nd", "3rd", "4th", "5th", "6th", "7th"};
        const sm::ParamDef& d = sm::def(id);
        const int iv = (int)std::lround(v);
        if (id == sm::kWindow) std::snprintf(buf, n, "%s", wn[std::clamp(iv, 0, sm::kNumWindows - 1)]);
        else if (id == sm::kLatMode) {
            const int m = std::clamp(iv, 0, sm::kNumLatModes - 1);
            const double ms = sm::latSamples(m) * 1000.0 / std::max(1.0, getSampleRate());
            if (m < 3) std::snprintf(buf, n, "%d - %.1f ms", sm::latHop(m), ms);
            else std::snprintf(buf, n, "HQ - %.1f ms", ms);
        }
        else if (id == sm::kThreads) {
            static const char* tn[sm::kNumThreadModes] = {"Auto", "1", "2", "4"};
            std::snprintf(buf, n, "%s", tn[std::clamp(iv, 0, sm::kNumThreadModes - 1)]);
        }
        else if (id == sm::kInFmt || id == sm::kOutFmt) {
            const int f = std::clamp(iv, 0, sm::kNumFormats - 1);
            if (f >= 2) std::snprintf(buf, n, "%s order (%d ch)", fm[f], sm::fmtChannels(f));
            else std::snprintf(buf, n, "%s", fm[f]);
        }
        else if (d.unit == "Hz" && v >= 1000) std::snprintf(buf, n, "%.1fk", v / 1000);
        else if (d.integer || d.unit == "deg") std::snprintf(buf, n, "%d", iv);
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
        const bool named = c.a == sm::kWindow || c.a == sm::kInFmt || c.a == sm::kOutFmt || c.a == sm::kLatMode || c.a == sm::kThreads;
        const char* unit = named ? "" : d.unit.c_str();

        char va[32], vb[32], t[72];
        fmt(c.a, values[c.a], va, sizeof va);
        if (c.type == kRange) {
            fmt(c.b, values[c.b], vb, sizeof vb);
            std::snprintf(t, sizeof t, "%s - %s %s", va, vb, unit);
        } else {
            std::snprintf(t, sizeof t, "%s %s", va, unit);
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

    // ---------------- tooltip ----------------
    int hoverAt(float px, float py) const {
        const int ci = hit(px, py);
        if (ci >= 0) return ci;
        for (size_t i = 0; i < cols.size(); ++i) {
            const float cx = colX(i);
            if (px >= cx && px <= cx + 140 && py >= 26 && py <= 54) return -1 - cols[i];
        }
        return kNoHover;
    }

    static const char* funcTip(int f) {
        switch (f) {
            case 0: return "GLITCH - congela singoli bin o gruppi di bin (freeze con fase che avanza), mentre il resto dello spettro continua a scorrere.";
            case 1: return "BLENDER - sposta casualmente i bin verso altri indici: lo spettro viene rimescolato.";
            case 2: return "POISSON - muta e smuta rapidamente gruppi di bin: il suono si sgretola in una nuvola.";
            case 3: return "REPEAT - gruppi di bin ripetono in loop i loro ultimi frame: effetto 'sistema incartato'.";
            case 4: return "TRANSFORM - riscrive modulo e fase dei bin. Ogni % indica la quota di bin colpiti (Min-Max casuale). Hold: durata delle scelte casuali.";
            default: return "MASTER - formati di ingresso/uscita, encoder dei bin non processati, feedback, blur e uscita.";
        }
    }

    static const char* paramTip(int id) {
        using namespace sm;
        switch (id) {
            case kTOn: return funcTip(4);
            case kLatMode: return "Latency - hop della STFT a finestre asimmetriche (Mauler & Martin): stessa risoluzione in frequenza (finestra 2048), latenza = 2 x hop. 128 = 256 campioni, 256 = 512, 512 = 1024. HQ = STFT simmetrica originale (2048 campioni). Il cambio azzera l'audio per un istante; non e' automatizzabile.";
            case kThreads: return "Threads - core usati per i canali. Auto: 4 thread solo con molti canali (ambisonico), altrimenti 1. Con poche tracce pesanti conviene Auto/4; con molte istanze in parallelo 1 lascia i core a Reaper.";
            case kBypass: return "Bypass - esclude l'effetto (latenza invariata). Il segnale passa comunque dall'encoder di base.";
            case kMix: return "Mix - bilanciamento tra segnale originale (codificato) e processato.";
            case kOut: return "Output - guadagno d'uscita.";
            case kInFmt: return "Input - formato d'ingresso: mono, stereo o ambisonico ACN/SN3D di ordine 1-7. Gli altri canali vengono ignorati.";
            case kOutFmt: return "Output format - formato d'uscita: mono, stereo o ambisonico ACN/SN3D di ordine 1-7. I canali in piu' restano muti.";
            case kBaseAz: return "Azimuth - direzione dei bin non processati (ingresso mono/stereo). 0 = davanti, +90 = sinistra.";
            case kBaseEl: return "Elevation - elevazione dei bin non processati.";
            case kBaseWidth: return "Width - angolo tra L e R per l'ingresso stereo.";
            case kFbMin: return "Feedback - l'uscita processata rientra nel frame successivo (anche nella memoria di Repeat). Limitato: non clippa e decade sempre.";
            case kBlurOn: return "Blur - attiva lo sfocamento temporale dei bin.";
            case kBlurMin: return "Blur - tempo di media del modulo di ogni bin (10 ms - 3 s): code tipo riverbero, freeze morbidi.";
            case kEInv: return "Invert - anti-spettro: nei bin vicini i picchi diventano buchi e viceversa. Esclude Dice e 1/M.";
            case kEDice: return "Dice - guadagno casuale per bin (+-24 dB). Esclude Invert e 1/M.";
            case kERecip: return "1/M - modulo reciproco normalizzato: i bin deboli diventano forti. Esclude Invert e Dice.";
            case kEMin: return "Energy - quota di bin colpiti dalla trasformazione d'energia.";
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
            case kTHoldMin: return "Hold - quanto durano le scelte casuali di Transform (bin colpiti e posizione nello spazio). Gli eventi delle altre colonne le rinnovano.";
            default: break;
        }
        for (int f = 0; f <= kNumFuncs; ++f) {
            const int o = id - spatStart(f);
            if (o < 0 || o >= 8) continue;
            switch (o / 2) {
                case 0: return "Azimuth - direzione orizzontale verso cui vengono proiettati i bin processati (Min-Max casuale per evento).";
                case 1: return "Elevation - elevazione dei bin processati (Min-Max casuale per evento).";
                case 2: return "Size - estensione della sorgente: 0 = puntiforme, 180 = omnidirezionale (calotta sferica).";
                default: return "Diffuse - decorrelazione tra gli ordini: sorgente avvolgente invece che 'grande'.";
            }
        }
        for (int f = 0; f < kNumFuncs; ++f) {
            const int o = id - kFuncStart[f];
            if (o < 0 || o >= kFuncSize[f]) continue;
            switch (o) {
                case oOn: return funcTip(f);
                case oWMin: return "Width - quanti bin adiacenti colpisce ogni evento.";
                case oDMin: return "Density - eventi al secondo (processo di Poisson): interventi fitti o sporadici.";
                case oHMin: return "Hold - durata di ogni evento.";
                case oFMin: return "Fade - tempo di entrata/uscita dell'effetto (e della proiezione) sul bin.";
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
        textAlign(ALIGN_LEFT | ALIGN_TOP);
        float b1[4], b2[4];
        fontSize(12); textBoxBounds(0, 0, W, t, nullptr, b1);
        fontSize(10); textBoxBounds(0, 0, W, hint, nullptr, b2);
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

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(UISpectralMangler)
};

UI* createUI() { return new UISpectralMangler(); }

END_NAMESPACE_DISTRHO
