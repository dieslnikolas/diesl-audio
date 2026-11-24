#pragma once

#include "shared/core/EffectModule.h"
#include "shared/core/SignalTap.h"

namespace diesl
{

// The tuner as a plugin of its own (Diesl Tuner): AmpStack's tuner face for any track, a guitar, a bass or a
// voice. The sound passes through untouched, or is muted while tuning. A4 between 430 and 450 Hz.
class TunerModule : public EffectModule
{
public:
    struct ids
    {
        static constexpr auto on = "tuner_on";
        static constexpr auto mute = "tuner_mute";
        static constexpr auto a4 = "tuner_a4";
    };
    static const ModuleInfo info;

    const ModuleInfo& getInfo() const override { return info; }
    void addParameters (juce::AudioProcessorValueTreeState::ParameterLayout&) const override;
    juce::String getHelp (const juce::String& paramId) const override { return help (paramId); }
    static juce::String help (const juce::String& paramId);

    void attach (juce::AudioProcessorValueTreeState&) override;
    void prepare (double sampleRate, int maxBlock, int) override;
    void reset() override {}
    void process (float* const* channels, int numChannels, int numSamples) override;
    std::unique_ptr<juce::Component> createPage (juce::AudioProcessorValueTreeState&) override;

    SignalTap input { 8192 };
    double getSampleRate() const { return rate; }
    double getA4() const { return a4 != nullptr ? val (a4) : 440.0; }

private:
    std::vector<float> mono;
    double rate = 48000.0;
    std::atomic<float>* mute = nullptr, *a4 = nullptr;
};

} // namespace diesl
