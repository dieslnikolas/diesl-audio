#pragma once

#include "GateDsp.h"
#include "shared/modules/dynamics/DynamicsModule.h"

namespace diesl
{

class GateModule : public DynamicsModule
{
public:
    struct ids
    {
        static constexpr auto on = "gate_on";
        static constexpr auto threshold = "gate_threshold";
        static constexpr auto release = "gate_release";
        static constexpr auto attack = "gate_attack";
    };
    static const ModuleInfo info;

    const ModuleInfo& getInfo() const override { return info; }
    void addParameters (juce::AudioProcessorValueTreeState::ParameterLayout&) const override;
    juce::String getHelp (const juce::String& paramId) const override { return help (paramId); }
    juce::String getSummary (juce::AudioProcessorValueTreeState& s) const override
    {
        return paramText (s, ids::threshold);
    }
    static juce::String help (const juce::String& paramId);

    void attach (juce::AudioProcessorValueTreeState&) override;
    void prepare (double sampleRate, int maxBlock, int numChannels) override;
    void reset() override { gate.reset(); }
    void process (float* const* channels, int numChannels, int numSamples) override;
    void processBypassed() override { gate.reduction.store (0.0f); }
    std::unique_ptr<juce::Component> createPage (juce::AudioProcessorValueTreeState&) override;
    std::vector<FactoryBlockPreset> getFactoryPresets() const override;

    float getReduction() const override { return gate.reduction.load(); }
    float transferDb (float inDb) const override;
    float thresholdDb() const override { return val (threshold); }
    bool isGate() const override { return true; }

private:
    NoiseGate gate;
    std::atomic<float>* threshold = nullptr, *release = nullptr, *attack = nullptr;
};

} // namespace diesl
