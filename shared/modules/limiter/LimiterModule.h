#pragma once

#include "shared/core/EffectModule.h"
#include "shared/core/Limiter.h"

#include <array>

namespace diesl
{

// The last block of a chain: a safety limiter that keeps every sample under the Ceiling. No lookahead, so no
// latency; it only touches peaks above the ceiling. Not a mastering limiter: on a single track it catches what
// slips through, the master's limiter makes the song loud.
class LimiterModule : public EffectModule
{
public:
    struct ids
    {
        static constexpr auto on = "lim_on";
        static constexpr auto ceiling = "lim_ceiling";
        static constexpr auto release = "lim_release";
    };
    static const ModuleInfo info;

    const ModuleInfo& getInfo() const override { return info; }
    void addParameters (juce::AudioProcessorValueTreeState::ParameterLayout&) const override;
    juce::String getHelp (const juce::String& paramId) const override { return help (paramId); }
    static juce::String help (const juce::String& paramId);

    void attach (juce::AudioProcessorValueTreeState&) override;
    void prepare (double sampleRate, int, int) override { limiter.prepare (sampleRate); }
    void reset() override { limiter.reset(); }
    void process (float* const* channels, int numChannels, int numSamples) override;
    void processBypassed() override { limiter.reduction.store (0.0f); }
    std::unique_ptr<juce::Component> createPage (juce::AudioProcessorValueTreeState&) override;
    std::vector<FactoryBlockPreset> getFactoryPresets() const override;

    float getReduction() const { return limiter.reduction.load(); }
    // Recent gain reduction for the page (dB, <= 0), one value per block.
    static constexpr int historySize = 240;
    std::array<std::atomic<float>, historySize> history {};
    std::atomic<int> historyWrite { 0 };

private:
    Limiter limiter;
    std::atomic<float>* ceiling = nullptr, *release = nullptr;
};

} // namespace diesl
