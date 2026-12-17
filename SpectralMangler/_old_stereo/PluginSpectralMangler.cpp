#include "DistrhoPlugin.hpp"
#include "params.h"
#include "spectral.h"

START_NAMESPACE_DISTRHO

class PluginSpectralMangler : public Plugin {
public:
    PluginSpectralMangler() : Plugin(sm::kNumParams, 0, 0) {
        for (int i = 0; i < sm::kNumParams; ++i) values[i] = sm::def(i).def;
        setLatency(sm::SpectralEngine::kLatency);
        prepare();
    }

protected:
    const char* getLabel() const override { return "SpectralMangler"; }
    const char* getDescription() const override { return "Spectral glitch / blender / poisson processor"; }
    const char* getMaker() const override { return "gabbriellini"; }
    const char* getLicense() const override { return "ISC"; }
    uint32_t getVersion() const override { return d_version(0, 1, 0); }
    int64_t getUniqueId() const override { return d_cconst('S', 'p', 'M', 'g'); }

    void initParameter(uint32_t index, Parameter& p) override {
        const sm::ParamDef& d = sm::def(index);
        p.hints = kParameterIsAutomatable;
        if (d.toggle)  p.hints |= kParameterIsBoolean | kParameterIsInteger;
        if (d.integer) p.hints |= kParameterIsInteger;
        if (d.log)     p.hints |= kParameterIsLogarithmic;
        p.name = d.name.c_str();
        p.symbol = d.symbol.c_str();
        p.unit = d.unit.c_str();
        p.ranges.min = d.min;
        p.ranges.max = d.max;
        p.ranges.def = d.def;
        if (index == sm::kBypass) p.initDesignation(kParameterDesignationBypass);
    }

    float getParameterValue(uint32_t i) const override { return values[i]; }
    void setParameterValue(uint32_t i, float v) override { values[i] = v; }

    void activate() override { prepare(); }
    void sampleRateChanged(double) override { prepare(); }

    void run(const float** inputs, float** outputs, uint32_t frames) override {
        pushParams();
        engine.process(inputs, outputs, DISTRHO_PLUGIN_NUM_INPUTS, (int)frames);
    }

private:
    void pushParams() {
        for (int i = 0; i < sm::kNumParams; ++i) plain[i] = values[i];
        engine.setParams(plain);
    }
    void prepare() {
        pushParams();
        engine.prepare(getSampleRate());
    }

    float values[sm::kNumParams];
    double plain[sm::kNumParams];
    sm::SpectralEngine engine;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginSpectralMangler)
};

Plugin* createPlugin() { return new PluginSpectralMangler(); }

END_NAMESPACE_DISTRHO
