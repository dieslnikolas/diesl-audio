#pragma once

#include "SpaceDsp.h"
#include "shared/core/EffectModule.h"

namespace diesl
{

// Diesl Space (#24): makes room for another track, like Trackspacer. The source (the vocal, the kick) comes in on
// the sidechain input; wherever it is loud right now, this track (the guitars, the bass) dips at those frequencies,
// only as much as needed. One Amount knob; Range, Speed and the band limits for fine tuning. A plugin of its own,
// not a block of the stacks.
class SpaceModule : public EffectModule
{
public:
    struct ids
    {
        static constexpr auto on = "spc_on";
        static constexpr auto amount = "spc_amount";
        static constexpr auto range = "spc_range";
        static constexpr auto speed = "spc_speed";
        static constexpr auto low = "spc_low";
        static constexpr auto high = "spc_high";
    };
    static const ModuleInfo info;

    const ModuleInfo& getInfo() const override { return info; }
    void addParameters (juce::AudioProcessorValueTreeState::ParameterLayout&) const override;
    juce::String getHelp (const juce::String& paramId) const override { return help (paramId); }
    juce::String getSummary (juce::AudioProcessorValueTreeState& s) const override { return paramText (s, ids::amount) + "  " + paramText (s, ids::range); }
    static juce::String help (const juce::String& paramId);

    void attach (juce::AudioProcessorValueTreeState&) override;
    void prepare (double sampleRate, int maxBlock, int numChannels) override;
    void reset() override { dsp.reset(); }
    void process (float* const* channels, int numChannels, int numSamples) override;
    void processBypassed() override;
    std::unique_ptr<juce::Component> createPage (juce::AudioProcessorValueTreeState&) override;
    std::vector<FactoryBlockPreset> getFactoryPresets() const override;

    bool wantsSidechain() const override { return true; }
    void setSidechain (const float* const* channels, int count) override { key = channels; keyChannels = count; }

    const SpaceDsp& getDsp() const { return dsp; }
    double getSampleRate() const { return rate; }
    // Whether a source has been heard on the sidechain lately, for the page's hint.
    std::atomic<bool> sourceHeard { false };

private:
    SpaceDsp dsp;
    double rate = 48000.0;
    const float* const* key = nullptr;
    int keyChannels = 0, silentSamples = 1 << 30;
    std::atomic<float>* amount = nullptr, *range = nullptr, *speed = nullptr, *low = nullptr, *high = nullptr;
};

} // namespace diesl
