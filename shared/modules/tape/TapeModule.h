#pragma once

#include "shared/core/Biquad.h"
#include "shared/core/EffectModule.h"

#include <vector>

namespace diesl
{

// Diesl Tape (#38): the lo-fi tape machine. Drive saturates softly like tape pushed hard, Wow and Flutter wobble
// the pitch (slow and fast, as a worn transport does), Hiss adds the tape noise, Age takes the highs and the deep
// lows away as on an old cassette. The wobble comes from a short delay line whose time moves, so the plugin
// reports that delay as latency. A plugin of its own, not a block of AmpStack or VoxStack.
class TapeModule : public EffectModule
{
public:
    struct ids
    {
        static constexpr auto on = "tape_on";
        static constexpr auto drive = "tape_drive";
        static constexpr auto wow = "tape_wow";
        static constexpr auto flutter = "tape_flutter";
        static constexpr auto hiss = "tape_hiss";
        static constexpr auto age = "tape_age";
        static constexpr auto output = "tape_output";
    };
    static const ModuleInfo info;
    // Most the wobble moves the sound (ms): wow, flutter; the delay sits in the middle of that.
    static constexpr float wowMs = 4.0f, flutterMs = 0.35f, baseMs = wowMs + flutterMs + 0.5f;

    const ModuleInfo& getInfo() const override { return info; }
    void addParameters (juce::AudioProcessorValueTreeState::ParameterLayout&) const override;
    juce::String getHelp (const juce::String& paramId) const override { return help (paramId); }
    juce::String getSummary (juce::AudioProcessorValueTreeState& s) const override { return "Wow " + paramText (s, ids::wow) + "  Age " + paramText (s, ids::age); }
    static juce::String help (const juce::String& paramId);

    void attach (juce::AudioProcessorValueTreeState&) override;
    void prepare (double sampleRate, int maxBlock, int numChannels) override;
    void reset() override;
    void process (float* const* channels, int numChannels, int numSamples) override;
    std::unique_ptr<juce::Component> createPage (juce::AudioProcessorValueTreeState&) override;
    std::vector<FactoryBlockPreset> getFactoryPresets() const override;
    int getLatencySamples() const override { return (int) std::lround (baseMs * 0.001 * rate); }
    double getTailSeconds() const override { return 0.02; }

private:
    void setFilters (float age);

    double rate = 48000.0;
    std::vector<float> line[2];
    int write = 0;
    double wowPhase = 0.0, flutterPhase = 0.0;
    float drift = 0.0f, driftTarget = 0.0f, hissState[2] {};
    int driftCounter = 0;
    uint32_t seed = 0x2468ace1u;
    float lastAge = -1.0f;
    Biquad lowCut[2], highCut[2];
    std::atomic<float>* drive = nullptr, *wow = nullptr, *flutter = nullptr, *hiss = nullptr, *age = nullptr, *output = nullptr;
};

} // namespace diesl
