#pragma once

#include "DelayDsp.h"
#include "shared/core/Ducker.h"
#include "shared/core/EffectModule.h"

#include <vector>

namespace diesl
{

// Stereo echo with darker repeats and a little tape wobble; free time or synced to the host tempo, ping-pong.
// A mono channel runs through a stereo pair and is folded back.
class DelayModule : public EffectModule
{
public:
    struct ids
    {
        static constexpr auto on = "dly_on";
        static constexpr auto time = "dly_time";
        static constexpr auto sync = "dly_sync";
        static constexpr auto division = "dly_division";
        static constexpr auto feedback = "dly_feedback";
        static constexpr auto mix = "dly_mix";
        static constexpr auto tone = "dly_tone";
        static constexpr auto pingPong = "dly_pingpong";
        // Ducking (added later, at the end): the echoes dip while the dry sound plays.
        static constexpr auto duck = "dly_duck";
        static constexpr auto duckRelease = "dly_duck_release";
        // Return (wet only): no dry sound, for an FX return track. Only in the Diesl Delay plugin.
        static constexpr auto wetOnly = "dly_return";
    };
    static const ModuleInfo info;
    // Whether the Return switch exists (the Diesl Delay plugin); VoxStack and AmpStack leave it out.
    bool returnAvailable = true;

    // Tempo-synced divisions, in quarter notes. New entries go at the end: presets store the index.
    static constexpr float divisions[] = { 1.0f, 0.75f, 0.5f, 1.0f / 3.0f, 0.25f, 1.5f };
    static const juce::StringArray& divisionNames();

    const ModuleInfo& getInfo() const override { return info; }
    void addParameters (juce::AudioProcessorValueTreeState::ParameterLayout&) const override;
    // The parameters from before ducking, and the ducking ones (AmpStack adds them at the end of its list).
    static void addCoreParameters (juce::AudioProcessorValueTreeState::ParameterLayout&);
    static void addDuckParameters (juce::AudioProcessorValueTreeState::ParameterLayout&);
    juce::String getHelp (const juce::String& paramId) const override { return help (paramId); }
    juce::String getSummary (juce::AudioProcessorValueTreeState& s) const override
    {
        return s.getRawParameterValue (ids::sync)->load() > 0.5f ? paramText (s, ids::division) : paramText (s, ids::time);
    }
    static juce::String help (const juce::String& paramId);

    void attach (juce::AudioProcessorValueTreeState&) override;
    void prepare (double sampleRate, int maxBlock, int numChannels) override;
    void reset() override
    {
        delay.reset();
        ducker.reset();
    }
    void process (float* const* channels, int numChannels, int numSamples) override;
    std::unique_ptr<juce::Component> createPage (juce::AudioProcessorValueTreeState&) override;
    std::vector<FactoryBlockPreset> getFactoryPresets() const override;
    void setTempo (double bpm) override { if (bpm > 20.0) tempo = bpm; }
    double getTailSeconds() const override { return 5.0; }
    size_t getMemoryEstimate (double rate) const override { return (size_t) (rate * StereoDelay::maxSeconds * 2 * sizeof (float)); }

    // The echo spacing the knobs give right now, in milliseconds.
    float currentTimeMs() const;

private:
    StereoDelay delay;
    std::vector<float> scratch, duckGains, dryL, dryR;
    std::atomic<float>* wetOnly = nullptr; // null where the Return switch is left out
    Ducker ducker;
    double tempo = 120.0;
    std::atomic<float>* time = nullptr, *sync = nullptr, *division = nullptr, *feedback = nullptr, *mix = nullptr,
                      *tone = nullptr, *pingPong = nullptr, *duck = nullptr, *duckRelease = nullptr;
};

} // namespace diesl
