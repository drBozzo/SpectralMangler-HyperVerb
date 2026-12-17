// GeoSynth — plugin DPF (DSP; la GUI è in UIGeoSynth.cpp e legge il motore per accesso diretto)
#include "DistrhoPlugin.hpp"
#include "extra/ScopedDenormalDisable.hpp"
#include "Engine.h"
#include <cstring>

START_NAMESPACE_DISTRHO

class PluginGeoSynth : public Plugin {
public:
    PluginGeoSynth() : Plugin(geo::kNumParams, 0, 1)                 // 1 stato: "cells" (override per cella)
    {
        for (int i = 0; i < geo::kNumParams; ++i) values[i] = geo::kDefs[i].def;
        if (!engine.ok()) d_stderr2("GeoSynth: grid build failed");
        engine.prepare(getSampleRate());
    }

    geo::Engine& getEngine() { return engine; }

protected:
    const char* getLabel() const override { return "GeoSynth"; }
    const char* getDescription() const override { return "Spherical terrain synth, 7th-order ambisonic out (ACN/SN3D)"; }
    const char* getMaker() const override { return "gabbriellini"; }
    const char* getLicense() const override { return "ISC"; }
    uint32_t getVersion() const override { return d_version(0, 1, 0); }
    int64_t getUniqueId() const override { return d_cconst('G', 'e', 'o', 'S'); }

    // uscite in bus da 8 canali (come HyperVerbAmbi)
    void initAudioPort(bool input, uint32_t index, AudioPort& port) override
    {
        port.hints = 0;
        port.groupId = (input ? 100 : 0) + index / 8;
        port.name = String("ACN ") + String(index);
        port.symbol = String("acn") + String(index);
    }
    void initPortGroup(uint32_t groupId, PortGroup& g) override
    {
        const uint32_t k = groupId * 8;
        g.name = String("ACN ") + String(k) + String("-") + String(k + 7);
        g.symbol = String("acn_") + String(k);
    }

    void initParameter(uint32_t index, Parameter& p) override
    {
        const geo::ParamDef& d = geo::kDefs[index];
        p.hints = kParameterIsAutomatable;
        if (d.integer) p.hints |= kParameterIsInteger;
        if (d.log)     p.hints |= kParameterIsLogarithmic;
        if (d.boolean) p.hints |= kParameterIsBoolean;
        p.name = d.name; p.symbol = d.symbol; p.unit = d.unit;
        p.ranges.min = d.min; p.ranges.max = d.max; p.ranges.def = d.def;
        if (index == geo::kEvoMode || index == geo::kExciter) {
            static const char* const evo[3] = { "Live", "Project", "Manual" };
            static const char* const exc[3] = { "Continuous", "Pulse", "Random" };
            const char* const* names = index == geo::kEvoMode ? evo : exc;
            ParameterEnumerationValue* const ev = new ParameterEnumerationValue[3];
            for (int k = 0; k < 3; ++k) { ev[k].label = names[k]; ev[k].value = (float)k; }
            p.enumValues.count = 3;
            p.enumValues.restrictedMode = true;
            p.enumValues.values = ev;
        }
    }

    // stato "cells": override per cella (SPEC §10.1), scritto dalla GUI e salvato dall'host
    void initState(uint32_t, State& st) override { st.key = "cells"; st.defaultValue = ""; st.label = "Cell overrides"; }
    void setState(const char* key, const char* value) override
    {
        if (std::strcmp(key, "cells") != 0) return;
        geo::CellOverride ov[geo::kCells];
        geo::parseOverrides(value, ov);
        engine.setOverrides(ov);
    }

    float getParameterValue(uint32_t i) const override { return values[i]; }
    void setParameterValue(uint32_t i, float v) override { values[i] = v; engine.setParam((int)i, v); }

    void activate() override { engine.prepare(getSampleRate()); }
    void sampleRateChanged(double sr) override { engine.prepare(sr); }

    void run(const float**, float** outputs, uint32_t frames,
             const MidiEvent* ev, uint32_t evCount) override
    {
        const ScopedDenormalDisable sdd;
        const TimePosition& tp = getTimePosition();
        engine.updateClock((int)frames, tp.playing, (double)tp.frame / getSampleRate());
        uint32_t e = 0;
        for (uint32_t pos = 0; pos < frames;) {
            while (e < evCount && ev[e].frame <= pos) handleMidi(ev[e++]);
            uint32_t n = std::min<uint32_t>(geo::kChunk, frames - pos);
            if (e < evCount && ev[e].frame < pos + n) n = ev[e].frame - pos;   // sample-accurate
            engine.render(outputs, (int)pos, (int)n);
            pos += n;
        }
    }

private:
    float values[geo::kNumParams];
    geo::Engine engine;

    void handleMidi(const MidiEvent& m)
    {
        if (m.size < 2 || m.size > MidiEvent::kDataSize) return;
        const uint8_t st = m.data[0] & 0xF0, ch = m.data[0] & 0x0F;
        if (ch == 1) {                                          // canale 2: modalità di selezione
            if (st == 0x90 && m.size >= 3 && m.data[2] > 0) engine.modeNoteOn(m.data[1]);
            else if (st == 0x80 || (st == 0x90 && m.size >= 3)) engine.modeNoteOff(m.data[1]);
            return;
        }
        if (ch != 0) return;                                    // canale 1: pitch
        if (st == 0x90 && m.size >= 3 && m.data[2] > 0) engine.noteOn(m.data[1], m.data[2]);
        else if (st == 0x80 || (st == 0x90 && m.size >= 3)) engine.noteOff(m.data[1]);
        else if (st == 0xB0 && (m.data[1] == 123 || m.data[1] == 120)) engine.allNotesOff();
    }

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginGeoSynth)
};

Plugin* createPlugin() { return new PluginGeoSynth(); }

// accesso diretto per la GUI (DISTRHO_PLUGIN_WANT_DIRECT_ACCESS): UI::getPluginInstancePointer() -> motore
geo::Engine* geoEngineFromPlugin(void* plugin)
{
    return plugin != nullptr ? &static_cast<PluginGeoSynth*>(static_cast<Plugin*>(plugin))->getEngine() : nullptr;
}

END_NAMESPACE_DISTRHO
