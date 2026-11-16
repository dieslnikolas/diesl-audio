#pragma once

#include "CompDsp.h"
#include "shared/modules/dynamics/DynamicsModule.h"

namespace diesl
{

class CompModule : public DynamicsModule
{
public:
    struct ids
    {
        static constexpr auto on = "comp_on";
        static constexpr auto threshold = "comp_threshold";
        static constexpr auto ratio = "comp_ratio";
        static constexpr auto attack = "comp_attack";
        static constexpr auto release = "comp_release";
        static constexpr auto makeup = "comp_makeup";
    };
    static const ModuleInfo info;

    const ModuleInfo& getInfo() const override { return info; }
    void addParameters (juce::AudioProcessorValueTreeState::ParameterLayout&) const override;
    juce::String getHelp (const juce::String& paramId) const override { return help (paramId); }
    static juce::String help (const juce::String& paramId);

    void attach (juce::AudioProcessorValueTreeState&) override;
    void prepare (double sampleRate, int maxBlock, int numChannels) override;
    void reset() override { comp.reset(); }
    void process (float* const* channels, int numChannels, int numSamples) override;
    void processBypassed() override { comp.reduction.store (0.0f); }
    std::unique_ptr<juce::Component> createPage (juce::AudioProcessorValueTreeState&) override;
    std::vector<FactoryBlockPreset> getFactoryPresets() const override;

    float getReduction() const override { return comp.reduction.load(); }
    float transferDb (float inDb) const override;
    float thresholdDb() const override { return val (threshold); }
    bool isGate() const override { return false; }

private:
    Compressor comp;
    std::atomic<float>* threshold = nullptr, *ratio = nullptr, *attack = nullptr, *release = nullptr, *makeup = nullptr;
};

} // namespace diesl
