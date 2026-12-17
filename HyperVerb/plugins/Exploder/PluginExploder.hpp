#pragma once
#include "DistrhoPlugin.hpp"
#include "extra/ScopedDenormalDisable.hpp"
#include "ExploderEngine.h"

START_NAMESPACE_DISTRHO

class PluginExploder : public Plugin {
public:
    const ex::Engine& getEngine() const { return engine; }   // UI direct access (read-only)

    PluginExploder() : Plugin(ex::kNumParams, 0, 0) {
        for (int i = 0; i < ex::kNumParams; ++i) { values[i] = ex::def(i).def; engine.setParam(i, values[i]); }
        engine.prepare(getSampleRate());
        setLatency((uint32_t)engine.latency());
        lastLatency = engine.latency();
    }

protected:
    const char* getLabel() const override { return "Exploder"; }
    const char* getDescription() const override { return "Spectral exploded-view spatialiser (H/T/N/F on straight vectors)"; }
    const char* getMaker() const override { return "gabbriellini"; }
    const char* getLicense() const override { return "ISC"; }
    uint32_t getVersion() const override { return d_version(0, 4, 0); }
    int64_t getUniqueId() const override { return d_cconst('H', 'y', 'E', 'x'); }

    void initAudioPort(bool input, uint32_t index, AudioPort& port) override {
        port.hints = 0;
        port.groupId = (input ? kInGroup : 0) + index / 8;
        port.name = String(input ? "In " : "Out ") + String(index);
        port.symbol = String(input ? "in" : "out") + String(index);
    }
    void initPortGroup(uint32_t groupId, PortGroup& g) override {
        const bool in = groupId >= kInGroup;
        const uint32_t k = (in ? groupId - kInGroup : groupId) * 8;
        g.name = String(in ? "In " : "Out ") + String(k) + String("-") + String(k + 7);
        g.symbol = String(in ? "in_" : "out_") + String(k);
    }
    static constexpr uint32_t kInGroup = 100;

    void initParameter(uint32_t index, Parameter& p) override {
        const ex::ParamDef& d = ex::def((int)index);
        p.name = d.name; p.symbol = d.symbol; p.unit = d.unit;
        p.ranges.min = d.min; p.ranges.max = d.max; p.ranges.def = d.def;
        if (d.output) { p.hints = kParameterIsOutput; return; }
        p.hints = kParameterIsAutomatable;
        if (d.integer) p.hints |= kParameterIsInteger;
        if (index == ex::kLatMode) {
            ParameterEnumerationValue* const ev = new ParameterEnumerationValue[4];
            static const char* lab[4] = {"5 ms", "11 ms", "21 ms", "43 ms HQ"};
            for (int k = 0; k < 4; ++k) { ev[k].label = lab[k]; ev[k].value = (float)k; }
            p.enumValues.count = 4; p.enumValues.restrictedMode = true; p.enumValues.values = ev;
        }
        if (index == ex::kFormat || index == ex::kOutFormat) {
            const int n = index == ex::kOutFormat ? 4 : 3;
            ParameterEnumerationValue* const ev = new ParameterEnumerationValue[n];
            static const char* lab[4] = {"Mono", "Stereo", "Ambi", "Direct"};
            for (int k = 0; k < n; ++k) { ev[k].label = lab[k]; ev[k].value = (float)k; }
            p.enumValues.count = n; p.enumValues.restrictedMode = true; p.enumValues.values = ev;
        }
    }

    float getParameterValue(uint32_t i) const override { return values[i]; }
    void setParameterValue(uint32_t i, float v) override {
        if (i >= (uint32_t)ex::kNumInParams) return;
        values[i] = v; engine.setParam((int)i, v);
    }

    void activate() override { engine.prepare(getSampleRate()); }

    void run(const float** inputs, float** outputs, uint32_t frames) override {
        const ScopedDenormalDisable sdd;
        engine.process(inputs, DISTRHO_PLUGIN_NUM_INPUTS, outputs, DISTRHO_PLUGIN_NUM_OUTPUTS, (int)frames);
        for (int s = 0; s < ex::NS; ++s) values[ex::kOutLvl + s] = std::min(engine.streamLevel(s), 1.f);
        if (engine.latency() != lastLatency) { lastLatency = engine.latency(); setLatency((uint32_t)lastLatency); }
    }

private:
    float values[ex::kNumParams];
    ex::Engine engine;
    int lastLatency = 0;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginExploder)
};

END_NAMESPACE_DISTRHO
