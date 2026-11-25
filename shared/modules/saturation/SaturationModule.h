#pragma once

#include "shared/core/Biquad.h"
#include "shared/core/DspMath.h"
#include "shared/core/EffectModule.h"

#include <juce_dsp/juce_dsp.h>

namespace diesl
{

// Warmth and grit: the sound is driven into a curve and brought back to the same level for quiet signals, so
// Drive changes the character, not the volume. Three characters:
//
//   Tape     symmetric and soft (odd harmonics, a gentle squash of the peaks), the top rounded off a little
//   Tube     asymmetric (even harmonics): warm, thick, and gritty when pushed
//   Console  a softer knee that stays clean longer, then bites (the API / Neve channel feel)
//
// Runs twice oversampled, so hard driving does not alias. Tone darkens the saturated sound, Mix blends the dry back.
class SaturationModule : public EffectModule
{
public:
    struct ids
    {
        static constexpr auto on = "sat_on";
        static constexpr auto type = "sat_type";
        static constexpr auto drive = "sat_drive";
        static constexpr auto tone = "sat_tone";
        static constexpr auto mix = "sat_mix";
        static constexpr auto output = "sat_output";
    };
    enum class Type { tape, tube, console };
    static const ModuleInfo info;
    static const juce::StringArray& typeNames();
    static constexpr int maxChannels = 2;

    // The curve of a character at a drive (linear gain into it), for a sample; small signals pass at unity.
    static float shape (Type t, float x, float driveGain);

    const ModuleInfo& getInfo() const override { return info; }
    void addParameters (juce::AudioProcessorValueTreeState::ParameterLayout&) const override;
    juce::String getHelp (const juce::String& paramId) const override { return help (paramId); }
    juce::String getSummary (juce::AudioProcessorValueTreeState& s) const override
    {
        return paramText (s, ids::type) + "  " + paramText (s, ids::drive);
    }
    static juce::String help (const juce::String& paramId);

    void attach (juce::AudioProcessorValueTreeState&) override;
    void prepare (double sampleRate, int maxBlock, int numChannels) override;
    void reset() override;
    void process (float* const* channels, int numChannels, int numSamples) override;
    std::unique_ptr<juce::Component> createPage (juce::AudioProcessorValueTreeState&) override;
    std::vector<FactoryBlockPreset> getFactoryPresets() const override;
    int getLatencySamples() const override { return lowLatency.load() ? 0 : latency; }
    void setLowLatency (bool on) override { lowLatency = on; }
    bool supportsLowLatency() const override { return true; }
    juce::String lowLatencyHelp() const override { return "Saturation: no oversampling, no latency (a hard drive may alias a little)."; }

    Type getType() const { return (Type) juce::jlimit (0, 2, (int) val (type)); }
    float getDriveDb() const { return val (drive); }

private:
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampling;
    juce::AudioBuffer<float> dry;
    Biquad toneFilter[maxChannels];
    float lastTone = -1.0f;
    double rate = 48000.0;
    int latency = 0;
    std::atomic<bool> lowLatency { false };
    bool wasLowLatency = false;
    std::atomic<float>* type = nullptr, *drive = nullptr, *tone = nullptr, *mix = nullptr, *output = nullptr;
};

} // namespace diesl
