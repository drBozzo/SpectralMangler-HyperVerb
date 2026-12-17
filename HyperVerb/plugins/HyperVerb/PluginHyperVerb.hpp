#pragma once
#include "DistrhoPlugin.hpp"
#include "extra/ScopedDenormalDisable.hpp"
#include "HyperEngine.h"

START_NAMESPACE_DISTRHO

class PluginHyperVerb : public Plugin {
public:
    const hv::Engine& getEngine() const { return engine; }   // UI direct access (read-only)

    PluginHyperVerb() : Plugin(hv::kNumParams, hv::kNumPresets, 0) {
        for (int i = 0; i < hv::kNumParams; ++i) { values[i] = hv::kDefs[i].def; engine.setParam(i, values[i]); }
        engine.prepare(getSampleRate());
    }

protected:
#if HV_REVERB_ONLY
    const char* getLabel() const override { return "Reverb4D"; }
    const char* getDescription() const override { return "4D FDN reverb, mono/stereo/ambisonic in = out"; }
    int64_t getUniqueId() const override { return d_cconst('H', 'y', 'R', '4'); }
#elif DISTRHO_PLUGIN_NUM_OUTPUTS > 2
    const char* getLabel() const override { return "HyperVerbAmbi"; }
    const char* getDescription() const override { return "4D FDN reverb, spectral explosion, ambisonic out (ACN/SN3D)"; }
    int64_t getUniqueId() const override { return d_cconst('H', 'y', 'V', 'a'); }
#else
    const char* getLabel() const override { return "HyperVerb"; }
    const char* getDescription() const override { return "4D FDN reverb with spectral explosion"; }
    int64_t getUniqueId() const override { return d_cconst('H', 'y', 'V', 'b'); }
#endif

#if DISTRHO_PLUGIN_NUM_OUTPUTS > 2

    // outputs grouped in 8-channel buses (VST3 speaker bitmask cannot hold 64 named channels)
    void initAudioPort(bool input, uint32_t index, AudioPort& port) override {
        // inputs: ch 1-2 = L/R (mono/stereo mode) or ACN 0.. (ambi mode); groups of 8 like the outputs
        port.hints = 0;
        port.groupId = (input ? kInGroup : 0) + index / 8;
        port.name = String(input ? "In " : "ACN ") + String(index);
        port.symbol = String(input ? "in" : "acn") + String(index);
    }
    void initPortGroup(uint32_t groupId, PortGroup& g) override {
        const bool in = groupId >= kInGroup;
        const uint32_t k = (in ? groupId - kInGroup : groupId) * 8;
        g.name = String(in ? "In " : "ACN ") + String(k) + String("-") + String(k + 7);
        g.symbol = String(in ? "in_" : "acn_") + String(k);
    }
    static constexpr uint32_t kInGroup = 100;
#endif
    const char* getMaker() const override { return "gabbriellini"; }
    const char* getLicense() const override { return "ISC"; }
    uint32_t getVersion() const override { return d_version(0, 8, 0); }

    void initParameter(uint32_t index, Parameter& p) override {
        const hv::ParamDef& d = hv::kDefs[index];
        if (d.output) {
            p.hints = kParameterIsOutput;
            p.name = d.name; p.symbol = d.symbol; p.unit = d.unit;
            p.ranges.min = d.min; p.ranges.max = d.max; p.ranges.def = d.def;
            return;
        }
        p.hints = kParameterIsAutomatable;
        if (d.log) p.hints |= kParameterIsLogarithmic;
        if (d.integer) p.hints |= kParameterIsInteger;
        if (!hv::kSpectral && ((index >= hv::kExplode && index <= hv::kLvlForm) || index == hv::kLatMode || (index >= hv::kDir && index < hv::kDir + 12)))
            p.hints |= kParameterIsHidden;                       // reverb-only build: no explosion
        if (!hv::kIOLinked && index == hv::kOutMode) p.hints |= kParameterIsHidden;   // output fixed by the build
        if (index == hv::kShape) {
            ParameterEnumerationValue* const ev = new ParameterEnumerationValue[hv::kNumShapes];
            for (int k = 0; k < hv::kNumShapes; ++k) { ev[k].label = hv::kShapeNames[k]; ev[k].value = (float)k; }
            p.enumValues.count = hv::kNumShapes;
            p.enumValues.restrictedMode = true;
            p.enumValues.values = ev;
        }
        p.name = d.name;
        p.symbol = d.symbol;
        p.unit = d.unit;
        p.ranges.min = d.min;
        p.ranges.max = d.max;
        p.ranges.def = d.def;
    }

    void initProgramName(uint32_t index, String& name) override { name = hv::kPresets[index].name; }

    void loadProgram(uint32_t index) override {
        for (int i = 0; i < hv::kNumParams; ++i) {
            if (i >= hv::kDir && i < hv::kDir + 12) { values[i] = hv::kDefs[i].def; engine.setParam(i, values[i]); continue; }   // presets: default directions
            // presets change only the space: output settings stay as selected
            if (i == hv::kMix || i == hv::kWidth || i == hv::kOrder || i == hv::kWetGain || i == hv::kInMode || i == hv::kOutMode || i == hv::kLatMode || i >= hv::kNumInParams) continue;
            values[i] = hv::kPresets[index].v[i]; engine.setParam(i, values[i]);
        }
    }

    float getParameterValue(uint32_t i) const override { return values[i]; }
    void setParameterValue(uint32_t i, float v) override {
        if (i >= (uint32_t)hv::kNumInParams) return;
        values[i] = v; engine.setParam((int)i, v);
    }

    void activate() override { engine.prepare(getSampleRate()); }
    void sampleRateChanged(double sr) override { engine.prepare(sr); }

    void run(const float** inputs, float** outputs, uint32_t frames) override {
        const ScopedDenormalDisable sdd;
        engine.process(inputs, DISTRHO_PLUGIN_NUM_INPUTS, outputs, DISTRHO_PLUGIN_NUM_OUTPUTS, (int)frames);
        for (int k = 0; k < 6; ++k)  values[hv::kOutAngle + k]  = (float)engine.angle(k);
        for (int k = 0; k < 4; ++k)  values[hv::kOutStream + k] = std::min(engine.streamLevel(k), 1.f);
        for (int k = 0; k < 16; ++k) values[hv::kOutLine + k]   = std::min(engine.lineLevel(k), 1.f);
    }

private:
    float values[hv::kNumParams];
    hv::Engine engine;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginHyperVerb)
};

END_NAMESPACE_DISTRHO
