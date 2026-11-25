#pragma once

#include "shared/core/EffectModule.h"
#include "shared/core/Limiter.h"

#include <array>

namespace diesl
{

// The last block of a chain: a limiter that keeps every sample under the Ceiling. Two modes:
//   Safety  no lookahead, no latency; it only touches peaks above the ceiling (VoxStack's last block, tracks).
//   Master  2 ms lookahead: the gain ramps down before a peak, so it can push a whole song loud without clicks.
// Input drives it: the master's loudness is set there (the Finish script nudges it to the target LUFS).
class LimiterModule : public EffectModule
{
public:
    struct ids
    {
        static constexpr auto on = "lim_on";
        static constexpr auto ceiling = "lim_ceiling";
        static constexpr auto release = "lim_release";
        // Added for the master (at the end): the gain into the limiter and the mode (0 = Safety, 1 = Master).
        static constexpr auto input = "lim_input";
        static constexpr auto mode = "lim_mode";
    };
    static const ModuleInfo info;

    const ModuleInfo& getInfo() const override { return info; }
    void addParameters (juce::AudioProcessorValueTreeState::ParameterLayout&) const override;
    juce::String getHelp (const juce::String& paramId) const override { return help (paramId); }
    juce::String getSummary (juce::AudioProcessorValueTreeState& s) const override
    {
        return "Ceiling " + paramText (s, ids::ceiling);
    }
    static juce::String help (const juce::String& paramId);
    static const juce::StringArray& modeNames();

    void attach (juce::AudioProcessorValueTreeState&) override;
    void prepare (double sampleRate, int, int) override
    {
        limiter.prepare (sampleRate);
        master.prepare (sampleRate);
        inputGain.reset (sampleRate, 0.05);
        inputGain.setCurrentAndTargetValue (dbToGain (input != nullptr ? val (input) : 0.0f));
    }
    void reset() override
    {
        limiter.reset();
        master.reset();
        if (input != nullptr)
            inputGain.setCurrentAndTargetValue (dbToGain (val (input)));
    }
    int getLatencySamples() const override { return isMaster() ? master.getLatencySamples() : 0; }
    void process (float* const* channels, int numChannels, int numSamples) override;
    void processBypassed() override
    {
        limiter.reduction.store (0.0f);
        master.reduction.store (0.0f);
    }
    std::unique_ptr<juce::Component> createPage (juce::AudioProcessorValueTreeState&) override;
    std::vector<FactoryBlockPreset> getFactoryPresets() const override;

    float getReduction() const { return isMaster() ? master.reduction.load() : limiter.reduction.load(); }
    bool isMaster() const { return mode != nullptr && mode->load() > 0.5f; }
    // Recent gain reduction for the page (dB, <= 0), one value per block.
    static constexpr int historySize = 240;
    std::array<std::atomic<float>, historySize> history {};
    std::atomic<int> historyWrite { 0 };

private:
    Limiter limiter;
    LookaheadLimiter master;
    bool wasMaster = false;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> inputGain { 1.0f };
    std::atomic<float>* ceiling = nullptr, *release = nullptr, *input = nullptr, *mode = nullptr;
};

} // namespace diesl
