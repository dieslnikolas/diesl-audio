#pragma once

#include "DeesserDsp.h"
#include "shared/core/EffectModule.h"

namespace diesl
{

class DeesserModule : public EffectModule
{
public:
    struct ids
    {
        static constexpr auto on = "deess_on";
        static constexpr auto freq = "deess_freq";
        static constexpr auto threshold = "deess_threshold";
        static constexpr auto range = "deess_range";
    };
    static const ModuleInfo info;

    const ModuleInfo& getInfo() const override { return info; }
    void addParameters (juce::AudioProcessorValueTreeState::ParameterLayout&) const override;
    juce::String getHelp (const juce::String& paramId) const override { return help (paramId); }
    juce::String getSummary (juce::AudioProcessorValueTreeState& s) const override
    {
        return paramText (s, ids::freq) + "  " + paramText (s, ids::range);
    }
    static juce::String help (const juce::String& paramId);

    void attach (juce::AudioProcessorValueTreeState&) override;
    void prepare (double sampleRate, int, int) override { deesser.prepare (sampleRate); }
    void reset() override { deesser.reset(); }
    void process (float* const* channels, int numChannels, int numSamples) override;
    void processBypassed() override { deesser.reduction.store (0.0f); }
    std::unique_ptr<juce::Component> createPage (juce::AudioProcessorValueTreeState&) override;
    std::vector<FactoryBlockPreset> getFactoryPresets() const override;

    float getReduction() const { return deesser.reduction.load(); }
    // Listening aid, not saved: plays only what the de-esser takes away.
    std::atomic<bool> listen { false };

private:
    Deesser deesser;
    std::atomic<float>* freq = nullptr, *threshold = nullptr, *range = nullptr;
};

} // namespace diesl
