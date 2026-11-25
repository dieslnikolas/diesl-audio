#pragma once

#include "shared/core/EffectModule.h"

namespace diesl
{

// Diesl Bitcrush (#38): fewer bits and a lower sample rate, the sound of old samplers, consoles and broken radios.
// Bits rounds every sample to that many steps; Rate holds each sample for longer (no anti-alias filter on purpose:
// the folded-back highs are the sound); Tone smooths it after; Mix blends it with the original. A plugin of its
// own, not a block of AmpStack or VoxStack.
class BitcrushModule : public EffectModule
{
public:
    struct ids
    {
        static constexpr auto on = "bit_on";
        static constexpr auto bits = "bit_bits";
        static constexpr auto rate = "bit_rate";
        static constexpr auto tone = "bit_tone";
        static constexpr auto mix = "bit_mix";
    };
    static const ModuleInfo info;

    const ModuleInfo& getInfo() const override { return info; }
    void addParameters (juce::AudioProcessorValueTreeState::ParameterLayout&) const override;
    juce::String getHelp (const juce::String& paramId) const override { return help (paramId); }
    juce::String getSummary (juce::AudioProcessorValueTreeState& s) const override { return paramText (s, ids::bits) + "  " + paramText (s, ids::rate); }
    static juce::String help (const juce::String& paramId);

    void attach (juce::AudioProcessorValueTreeState&) override;
    void prepare (double sampleRate, int, int) override
    {
        hostRate = sampleRate;
        reset();
    }
    void reset() override
    {
        held[0] = held[1] = 0.0f;
        smooth[0] = smooth[1] = 0.0f;
        counter = 1.0;
    }
    void process (float* const* channels, int numChannels, int numSamples) override;
    std::unique_ptr<juce::Component> createPage (juce::AudioProcessorValueTreeState&) override;
    std::vector<FactoryBlockPreset> getFactoryPresets() const override;

    // One sample through the bit reduction (rounding to 2^(bits-1) steps per side), for the tests.
    static float quantise (float x, float bits)
    {
        const float steps = std::pow (2.0f, bits - 1.0f);
        return std::round (juce::jlimit (-1.0f, 1.0f, x) * steps) / steps;
    }

private:
    double hostRate = 48000.0, counter = 1.0;
    float held[2] {}, smooth[2] {};
    std::atomic<float>* bits = nullptr, *rate = nullptr, *tone = nullptr, *mix = nullptr;
};

} // namespace diesl
