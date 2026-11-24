#pragma once

#include "EqDsp.h"
#include "shared/core/EffectModule.h"
#include "shared/core/SignalTap.h"

#include <array>
#include <vector>

namespace diesl
{

class EqModule : public EffectModule
{
public:
    struct ids
    {
        static constexpr auto on = "eq_on";
        static constexpr auto lowCut = "eq_lowcut";
        static constexpr auto low = "eq_low";
        static constexpr auto mid1 = "eq_mid1";
        static constexpr auto mid1Freq = "eq_mid1_freq";
        static constexpr auto mid2 = "eq_mid2";
        static constexpr auto mid2Freq = "eq_mid2_freq";
        static constexpr auto high = "eq_high";
        static constexpr auto highCut = "eq_highcut";
        static constexpr auto steep = "eq_steep";
    };
    static const ModuleInfo info;
    static constexpr int maxChannels = 2;

    const ModuleInfo& getInfo() const override { return info; }
    void addParameters (juce::AudioProcessorValueTreeState::ParameterLayout&) const override;
    // The parameters from before Steep cuts, and Steep cuts (AmpStack adds it at the end of its list).
    static void addCoreParameters (juce::AudioProcessorValueTreeState::ParameterLayout&);
    static void addSteepParameter (juce::AudioProcessorValueTreeState::ParameterLayout&);
    juce::String getHelp (const juce::String& paramId) const override { return help (paramId); }
    static juce::String help (const juce::String& paramId);

    void attach (juce::AudioProcessorValueTreeState&) override;
    void prepare (double sampleRate, int maxBlock, int numChannels) override;
    void reset() override;
    void process (float* const* channels, int numChannels, int numSamples) override;
    std::unique_ptr<juce::Component> createPage (juce::AudioProcessorValueTreeState&) override;
    std::vector<FactoryBlockPreset> getFactoryPresets() const override;
    std::vector<std::pair<const char*, float>> getLegacyValues() const override { return { { ids::steep, 0.0f } }; }

    Equalizer::Settings getSettings() const;
    double getSampleRate() const { return sampleRate > 0.0 ? sampleRate : 48000.0; }

    // The signal before and after the EQ (mono sum) for the page's spectrum.
    SignalTap tapIn, tapOut;
    // Listening aids, not saved: Delta plays only what the EQ changes (after - before), Compare bypasses
    // the EQ while it keeps running, so switching back is seamless.
    std::atomic<bool> delta { false }, compare { false };

private:
    void pushTap (SignalTap& tap, const float* const* channels, int numChannels, int n);

    double sampleRate = 0.0;
    std::array<Equalizer, maxChannels> eqs;
    std::vector<float> dry, mono; // dry: maxBlock per channel
    int blockSize = 0;
    std::atomic<float>* lowCut = nullptr, *low = nullptr, *mid1 = nullptr, *mid1Freq = nullptr, *mid2 = nullptr,
                      *mid2Freq = nullptr, *high = nullptr, *highCut = nullptr, *steep = nullptr;
};

} // namespace diesl
