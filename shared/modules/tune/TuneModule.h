#pragma once

#include "shared/core/EffectModule.h"
#include "shared/core/PitchTracker.h"
#include "shared/modules/pitch/PitchShifter.h"

#include <array>

namespace diesl
{

// Pitch correction in the spirit of Graillon / Auto-Tune: the sung pitch is followed, the nearest note of the
// key and scale is the target, and the voice is moved towards it, as fast as Speed says (0 ms = the hard,
// robotic snap; 20-60 ms natural; slow lets vibrato and slides through). Amount scales the correction. Runs the
// fast splice shifter, one per channel; with the analysis it adds about 18 ms, reported to the host.
class TuneModule : public EffectModule
{
public:
    struct ids
    {
        static constexpr auto on = "tune_on";
        static constexpr auto key = "tune_key";
        static constexpr auto scale = "tune_scale";
        static constexpr auto speed = "tune_speed";
        static constexpr auto amount = "tune_amount";
    };
    static const ModuleInfo info;
    static constexpr int maxChannels = 2;

    static const juce::StringArray& keyNames();
    static const juce::StringArray& scaleNames();
    // The notes of a scale as a 12-bit mask from the key (bit 0 = the key itself).
    static int scaleMask (int scale);
    // The nearest allowed note to a MIDI pitch (with fraction) in key and scale.
    static int nearestNote (double midi, int key, int scale);

    const ModuleInfo& getInfo() const override { return info; }
    void addParameters (juce::AudioProcessorValueTreeState::ParameterLayout&) const override;
    juce::String getHelp (const juce::String& paramId) const override { return help (paramId); }
    static juce::String help (const juce::String& paramId);

    void attach (juce::AudioProcessorValueTreeState&) override;
    void prepare (double sampleRate, int maxBlock, int numChannels) override;
    void reset() override;
    void process (float* const* channels, int numChannels, int numSamples) override;
    std::unique_ptr<juce::Component> createPage (juce::AudioProcessorValueTreeState&) override;
    std::vector<FactoryBlockPreset> getFactoryPresets() const override;
    int getLatencySamples() const override { return latency; }

    // For the page: the last pitches, sung and corrected (MIDI with fraction, negative without a pitch).
    static constexpr int historySize = 300;
    struct Point
    {
        std::atomic<float> sung { -1.0f }, target { -1.0f }, out { -1.0f };
    };
    std::array<Point, historySize> history;
    std::atomic<int> historyWrite { 0 };

private:
    PitchTracker tracker;
    std::array<PitchShifter, maxChannels> shifters;
    // The sound waits for its own pitch estimate (which describes the middle of the analysis window), so a
    // correction lands on the stretch it was measured on: vibrato is followed, not chased.
    std::array<std::vector<float>, maxChannels> align;
    int alignSamples = 0, alignWrite = 0;
    std::vector<float> mono;
    double rate = 48000.0;
    int latency = 0, note = -1, unvoicedHops = 0;
    double correction = 0.0; // semitones now
    std::atomic<float>* key = nullptr, *scale = nullptr, *speed = nullptr, *amount = nullptr;
};

} // namespace diesl
