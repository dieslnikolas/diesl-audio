#pragma once

#include "shared/core/EffectModule.h"

#include <vector>

namespace diesl
{

// Diesl Chorus (#38): the Juno-style stereo chorus. The sound goes into one short delay line whose time a
// triangle LFO sweeps; the left copy follows the LFO, the right one its mirror (Width), so a mono part comes out
// wide and moving. Tone darkens the copies like the bucket-brigade chips did. A plugin of its own, not a block of
// AmpStack or VoxStack.
class ChorusModule : public EffectModule
{
public:
    struct ids
    {
        static constexpr auto on = "chr_on";
        static constexpr auto rate = "chr_rate";
        static constexpr auto depth = "chr_depth";
        static constexpr auto mix = "chr_mix";
        static constexpr auto tone = "chr_tone";
        static constexpr auto width = "chr_width";
    };
    static const ModuleInfo info;
    static constexpr float baseMs = 7.0f, depthMs = 5.0f;

    const ModuleInfo& getInfo() const override { return info; }
    void addParameters (juce::AudioProcessorValueTreeState::ParameterLayout&) const override;
    juce::String getHelp (const juce::String& paramId) const override { return help (paramId); }
    juce::String getSummary (juce::AudioProcessorValueTreeState& s) const override { return paramText (s, ids::rate) + "  " + paramText (s, ids::mix); }
    static juce::String help (const juce::String& paramId);

    void attach (juce::AudioProcessorValueTreeState&) override;
    void prepare (double sampleRate, int maxBlock, int numChannels) override;
    void reset() override;
    void process (float* const* channels, int numChannels, int numSamples) override;
    std::unique_ptr<juce::Component> createPage (juce::AudioProcessorValueTreeState&) override;
    std::vector<FactoryBlockPreset> getFactoryPresets() const override;
    double getTailSeconds() const override { return 0.02; }

    // The LFO right now (-1..1), for the page.
    std::atomic<float> lfoShown { 0.0f }, phaseShown { 0.0f };

private:
    double rate = 48000.0;
    std::vector<float> line;
    int write = 0;
    double phase = 0.0;
    float toneState[2] {};
    std::atomic<float>* rateHz = nullptr, *depth = nullptr, *mix = nullptr, *tone = nullptr, *width = nullptr;
};

} // namespace diesl
