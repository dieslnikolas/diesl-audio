#pragma once

#include "DoublerDsp.h"
#include "shared/core/EffectModule.h"

#include <vector>

namespace diesl
{

// Turns one take into a wide double-tracked pair: a mono (or summed stereo) input comes out as two drifting
// copies left and right next to the original. Needs two output channels; with one it passes the sound through.
class DoublerModule : public EffectModule
{
public:
    struct ids
    {
        static constexpr auto on = "dbl_on";
        static constexpr auto mix = "dbl_mix";
        static constexpr auto width = "dbl_width";
        static constexpr auto spread = "dbl_spread";
        static constexpr auto humanize = "dbl_humanize";
    };
    static const ModuleInfo info;

    const ModuleInfo& getInfo() const override { return info; }
    void addParameters (juce::AudioProcessorValueTreeState::ParameterLayout&) const override;
    juce::String getHelp (const juce::String& paramId) const override { return help (paramId); }
    static juce::String help (const juce::String& paramId);

    void attach (juce::AudioProcessorValueTreeState&) override;
    void prepare (double sampleRate, int maxBlock, int numChannels) override;
    void reset() override { doubler.reset(); }
    void process (float* const* channels, int numChannels, int numSamples) override;
    std::unique_ptr<juce::Component> createPage (juce::AudioProcessorValueTreeState&) override;
    std::vector<FactoryBlockPreset> getFactoryPresets() const override;
    double getTailSeconds() const override { return 0.1; }
    size_t getMemoryEstimate (double rate) const override { return (size_t) (rate * 0.08 * 2 * sizeof (float)); }

    // How late each double plays right now (ms), for the page.
    float getDoubleDelayMs (int voice) const { return doubler.liveDelayMs[voice].load(); }

private:
    Doubler doubler;
    std::vector<float> mono;
    std::atomic<float>* mix = nullptr, *width = nullptr, *spread = nullptr, *humanize = nullptr;
};

} // namespace diesl
