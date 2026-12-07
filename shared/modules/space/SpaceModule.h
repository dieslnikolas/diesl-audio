#pragma once

#include "SpaceDsp.h"
#include "shared/core/EffectModule.h"
#include "shared/core/InstanceRegistry.h"

namespace diesl
{

// Diesl Space (#24): makes room for another track, like Trackspacer. The source (the vocal, the kick) comes in on
// the sidechain input; wherever it is loud right now, this track (the guitars, the bass) dips at those frequencies,
// only as much as needed. One Amount knob; Range, Speed and the band limits for fine tuning. A plugin of its own,
// not a block of the stacks.
//
// Source: the sidechain (3/4), or another Diesl plugin picked by its name in the InstanceRegistry. That one sends no
// audio, only its band levels, and Space ducks against them as against the sidechain's; while it is silent or gone,
// nothing dips.
class SpaceModule : public EffectModule, private juce::Timer
{
public:
    SpaceModule() { startTimer (500); }
    ~SpaceModule() override { stopTimer(); }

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
    void setInstanceRegistry (InstanceRegistry& r, int ownSlot) override;
    void saveExtraState (juce::XmlElement&) const override;
    void loadExtraState (const juce::XmlElement&) override;

    // Message thread. The source: an instance's name, or empty for the sidechain (the default).
    void setSource (const juce::String& instanceName);
    const juce::String& getSource() const { return sourceName; }
    // The other Diesl instances playing now (not this one), for the picker.
    std::vector<InstanceRegistry::Info> listSources() const;
    // Finds the picked instance's slot again (it runs on a timer; a test calls it directly).
    void refreshSource();

    const SpaceDsp& getDsp() const { return dsp; }
    double getSampleRate() const { return rate; }
    // Whether a source has been heard on the sidechain lately, for the page's hint.
    std::atomic<bool> sourceHeard { false };

private:
    void timerCallback() override { refreshSource(); }

    InstanceRegistry* registry = nullptr;
    int ownSlot = -1;
    juce::String sourceName;
    std::atomic<bool> fromInstance { false };
    std::atomic<int> sourceSlot { -1 }; // the picked instance's slot, -1 while it is not found
    float sourceBands[InstanceRegistry::bands] {};

    SpaceDsp dsp;
    double rate = 48000.0;
    const float* const* key = nullptr;
    int keyChannels = 0, silentSamples = 1 << 30;
    std::atomic<float>* amount = nullptr, *range = nullptr, *speed = nullptr, *low = nullptr, *high = nullptr;
};

} // namespace diesl
