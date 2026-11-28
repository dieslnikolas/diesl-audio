#pragma once

#include "shared/core/Biquad.h"
#include "shared/core/DspMath.h"
#include "shared/core/EffectModule.h"

#include <juce_dsp/juce_dsp.h>

namespace bassstack
{

using namespace diesl;

// A bass drive that keeps the lows clean: a Linkwitz-Riley crossover splits the sound, only the part above Crossover
// is driven (an asymmetric soft clip, toned down by Tone), the lows pass untouched and the two sum back flat. For
// punk and indie grit that does not thin out or muddy the low end. Blend mixes the clean highs back in.
class BassDriveModule : public EffectModule
{
public:
    struct ids
    {
        static constexpr auto on = "bdrive_on";
        static constexpr auto drive = "bdrive_drive";
        static constexpr auto crossover = "bdrive_xover";
        static constexpr auto blend = "bdrive_blend";
        static constexpr auto tone = "bdrive_tone";
        static constexpr auto level = "bdrive_level";
    };
    static const ModuleInfo info;
    static constexpr int maxChannels = 2;

    // The curve of the driven band (linear drive gain): unity for small signals at no drive, level-matched roughly
    // as the drive goes up.
    static float shape (float x, float driveGain);

    const ModuleInfo& getInfo() const override { return info; }
    void addParameters (juce::AudioProcessorValueTreeState::ParameterLayout&) const override;
    juce::String getHelp (const juce::String& paramId) const override;
    juce::String getSummary (juce::AudioProcessorValueTreeState& s) const override
    {
        return paramText (s, ids::drive) + "  > " + paramText (s, ids::crossover);
    }

    void attach (juce::AudioProcessorValueTreeState&) override;
    void prepare (double sampleRate, int maxBlock, int numChannels) override;
    void reset() override;
    void process (float* const* channels, int numChannels, int numSamples) override;
    std::unique_ptr<juce::Component> createPage (juce::AudioProcessorValueTreeState&) override;
    std::vector<FactoryBlockPreset> getFactoryPresets() const override;

private:
    juce::dsp::LinkwitzRileyFilter<float> split;
    Biquad toneFilter[maxChannels];
    float lastCrossover = -1.0f, lastTone = -1.0f;
    double rate = 48000.0;
    std::atomic<float>* drive = nullptr, *crossover = nullptr, *blend = nullptr, *tone = nullptr, *level = nullptr;
};

} // namespace bassstack
