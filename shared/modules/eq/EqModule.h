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
        // Dynamic bands (added later, at the end): Low, Low mid, High mid and High each Static or Dynamic, with a
        // threshold. A dynamic band applies its gain only while that part of the sound is over the threshold.
        static constexpr const char* dyn[4] { "eq_low_dyn", "eq_mid1_dyn", "eq_mid2_dyn", "eq_high_dyn" };
        static constexpr const char* threshold[4] { "eq_low_thr", "eq_mid1_thr", "eq_mid2_thr", "eq_high_thr" };
    };
    // The bands that can be dynamic, in the order above.
    enum Band { lowBand, mid1Band, mid2Band, highBand };
    // How far over the threshold a dynamic band reaches its full gain.
    static constexpr float dynamicRangeDb = 12.0f;
    static const ModuleInfo info;
    static constexpr int maxChannels = 2;

    const ModuleInfo& getInfo() const override { return info; }
    void addParameters (juce::AudioProcessorValueTreeState::ParameterLayout&) const override;
    // The parameters from before Steep cuts, and Steep cuts (AmpStack adds it at the end of its list).
    static void addCoreParameters (juce::AudioProcessorValueTreeState::ParameterLayout&);
    static void addSteepParameter (juce::AudioProcessorValueTreeState::ParameterLayout&);
    static void addDynamicParameters (juce::AudioProcessorValueTreeState::ParameterLayout&);
    juce::String getHelp (const juce::String& paramId) const override { return help (paramId); }
    juce::String getSummary (juce::AudioProcessorValueTreeState& s) const override
    {
        return "Low cut " + paramText (s, ids::lowCut);
    }
    static juce::String help (const juce::String& paramId);

    void attach (juce::AudioProcessorValueTreeState&) override;
    void prepare (double sampleRate, int maxBlock, int numChannels) override;
    void reset() override;
    void process (float* const* channels, int numChannels, int numSamples) override;
    std::unique_ptr<juce::Component> createPage (juce::AudioProcessorValueTreeState&) override;
    juce::Point<int> getEditorSize() const override { return { 1100, 760 }; }
    std::vector<FactoryBlockPreset> getFactoryPresets() const override;
    std::vector<std::pair<const char*, float>> getLegacyValues() const override { return { { ids::steep, 0.0f } }; }

    Equalizer::Settings getSettings() const;
    // The settings as they play right now: dynamic bands at their current gain (the curve in the picture).
    Equalizer::Settings getLiveSettings() const;
    bool anyDynamic() const;
    // How much of its gain a dynamic band applies right now (0..1), for the picture.
    std::array<std::atomic<float>, 4> dynamicAmount {};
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
    // Dynamic bands: a detector per band on the mono sum, and its envelope (dB).
    Biquad detect[4];
    std::array<float, 4> env {};
    float detectFreq[4] { -1.0f, -1.0f, -1.0f, -1.0f };
    float envAttack = 0.0f, envRelease = 0.0f;
    std::array<std::atomic<float>*, 4> dynParams {}, thrParams {};
    int blockSize = 0;
    std::atomic<float>* lowCut = nullptr, *low = nullptr, *mid1 = nullptr, *mid1Freq = nullptr, *mid2 = nullptr,
                      *mid2Freq = nullptr, *high = nullptr, *highCut = nullptr, *steep = nullptr;
};

} // namespace diesl
