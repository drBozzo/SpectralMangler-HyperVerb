#include "DistrhoPlugin.hpp"
#include "params.h"
#include "spectral.h"

START_NAMESPACE_DISTRHO

class PluginSpectralMangler : public Plugin {
public:
    PluginSpectralMangler() : Plugin((uint32_t)sm::exposed().size(), 0, 0) {
        for (int i = 0; i < sm::kNumParams; ++i) values[i] = sm::def(i).def;
        prepare();
        lastLat = engine.latency();
        setLatency(lastLat);
    }

protected:
    const char* getLabel() const override { return DISTRHO_PLUGIN_NAME; }
    const char* getDescription() const override { return "Spectral glitch / blender / poisson / repeat / transform with ambisonic projection"; }
    const char* getMaker() const override { return "gabbriellini"; }
    const char* getLicense() const override { return "ISC"; }
    uint32_t getVersion() const override { return d_version(0, 2, 0); }
    int64_t getUniqueId() const override { return d_cconst('S', 'M', 'A', '1' + SM_ONLY); }

    void initParameter(uint32_t index, Parameter& p) override {
        const int id = sm::exposed()[index];
        const sm::ParamDef& d = sm::def(id);
        // Latency/Threads: non automatizzabili (cambiano la latenza o i thread)
        p.hints = (id == sm::kLatMode || id == sm::kThreads) ? 0 : kParameterIsAutomatable;
        if (d.toggle)  p.hints |= kParameterIsBoolean | kParameterIsInteger;
        if (d.integer) p.hints |= kParameterIsInteger;
        if (d.log)     p.hints |= kParameterIsLogarithmic;
        p.name = d.name.c_str();
        p.symbol = d.symbol.c_str();
        p.unit = d.unit.c_str();
        p.ranges.min = d.min;
        p.ranges.max = d.max;
        p.ranges.def = d.def;
        if (id == sm::kBypass) p.initDesignation(kParameterDesignationBypass);
    }

    float getParameterValue(uint32_t i) const override { return values[sm::exposed()[i]]; }
    void setParameterValue(uint32_t i, float v) override { values[sm::exposed()[i]] = v; }

    void activate() override { prepare(); }
    void sampleRateChanged(double) override { prepare(); }

    void run(const float** inputs, float** outputs, uint32_t frames) override {
        pushParams();
        const uint32_t L = engine.latency();
        if (L != lastLat) { lastLat = L; setLatency(L); }   // cambio modalita' Latency
        engine.process(inputs, outputs, (int)frames);
    }

private:
    void pushParams() {
        for (int i = 0; i < sm::kNumParams; ++i) plain[i] = values[i];
        engine.setParams(plain);
    }
    void prepare() {
        pushParams();
        engine.prepare(getSampleRate());
        pushParams();
    }

    uint32_t lastLat = 0;
    float values[sm::kNumParams];
    double plain[sm::kNumParams];
    sm::SpectralEngine engine;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginSpectralMangler)
};

Plugin* createPlugin() { return new PluginSpectralMangler(); }

END_NAMESPACE_DISTRHO
