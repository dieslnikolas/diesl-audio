#pragma once

#include "PitchShifter.h"
#include "shared/core/EffectModule.h"

#include <array>

namespace diesl
{

// -12..+12 semitones with Dry / Wet, Tone (a low-pass on the shifted sound) and Glide: a bass line from a guitar,
// drop tunings, harmonies, a whammy. Each channel has its own shifter. Reports its latency to the host; the fast
// setting (AmpStack's Low latency mode, the Diesl Pitch's switch) trades a little wobble for about 3 ms.
class PitchModule : public EffectModule
{
public:
    struct ids
    {
        static constexpr auto on = "pitch_on";
        static constexpr auto semitones = "shift_semitones";
        static constexpr auto mix = "shift_mix";
        static constexpr auto glide = "shift_glide";
        static constexpr auto tone = "pitch_tone";
    };
    static const ModuleInfo info;
    static constexpr int maxChannels = 2;

    const ModuleInfo& getInfo() const override { return info; }
    void addParameters (juce::AudioProcessorValueTreeState::ParameterLayout&) const override;
    // One parameter (AmpStack adds them in its own historic order).
    static void addParameter (juce::AudioProcessorValueTreeState::ParameterLayout&, const juce::String& id);
    juce::String getHelp (const juce::String& paramId) const override { return help (paramId); }
    juce::String getSummary (juce::AudioProcessorValueTreeState& s) const override
    {
        return paramText (s, ids::semitones) + "  " + paramText (s, ids::mix);
    }
    static juce::String help (const juce::String& paramId);
    juce::StringArray getPresetParameterIds() const override { return { ids::semitones, ids::mix, ids::glide, ids::tone }; }

    void attach (juce::AudioProcessorValueTreeState&) override;
    void prepare (double sampleRate, int maxBlock, int numChannels) override;
    void reset() override;
    void process (float* const* channels, int numChannels, int numSamples) override;
    std::unique_ptr<juce::Component> createPage (juce::AudioProcessorValueTreeState&) override;
    std::vector<FactoryBlockPreset> getFactoryPresets() const override;
    int getLatencySamples() const override { return fast.load() ? fastLatency : normalLatency; }
    void setLowLatency (bool on) override { fast = on; }
    bool supportsLowLatency() const override { return true; }
    juce::String lowLatencyHelp() const override { return "Pitch: about 3 ms instead of 10.6 on pick attacks, for a little more wobble."; }
    size_t getMemoryEstimate (double rate) const override { return (size_t) (rate * 0.25 * 4 * 2 * maxChannels); }

    // The fast shifter; applied at the next block (the shifter starts over).
    std::atomic<bool> fast { false };
    // Where the shift currently is (follows the glide), for the page.
    float currentSemitones() const { return shifters[0].currentSemitones(); }

private:
    std::array<PitchShifter, maxChannels> shifters;
    int normalLatency = 0, fastLatency = 0;
    std::atomic<float>* semitones = nullptr, *mix = nullptr, *glide = nullptr, *tone = nullptr;
};

} // namespace diesl
