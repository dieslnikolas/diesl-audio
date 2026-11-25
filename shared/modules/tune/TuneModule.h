#pragma once

#include "shared/core/EffectModule.h"
#include "shared/core/KeyFinder.h"
#include "shared/core/PitchTracker.h"
#include "shared/modules/pitch/PitchShifter.h"

#include <array>

namespace diesl
{

// Pitch correction in the spirit of Graillon / Auto-Tune: the sung pitch is followed, the nearest note of the
// key and scale is the target, and the voice is moved towards it, as fast as Speed says (0 ms = the hard,
// robotic snap; 20-60 ms natural; slow lets vibrato and slides through). Amount scales the correction. Runs the
// fast splice shifter, one per channel; with the analysis it adds about 18 ms, reported to the host.
class TuneModule : public EffectModule, private juce::Timer
{
public:
    struct ids
    {
        static constexpr auto on = "tune_on";
        static constexpr auto key = "tune_key";
        static constexpr auto scale = "tune_scale";
        static constexpr auto speed = "tune_speed";
        static constexpr auto amount = "tune_amount";
        // Added later (at the end): Auto key, and the notes of the Custom scale (the keyboard), C to B.
        static constexpr auto autoKey = "tune_autokey";
        static constexpr const char* notes[12] { "tune_note_c", "tune_note_cs", "tune_note_d", "tune_note_ds", "tune_note_e", "tune_note_f",
                                                 "tune_note_fs", "tune_note_g", "tune_note_gs", "tune_note_a", "tune_note_as", "tune_note_b" };
    };
    static constexpr int customScale = 8; // the last Scale: the notes picked on the keyboard
    static const ModuleInfo info;
    static constexpr int maxChannels = 2;

    static const juce::StringArray& keyNames();
    static const juce::StringArray& scaleNames();
    // The notes of a scale as a 12-bit mask from the key (bit 0 = the key itself).
    static int scaleMask (int scale);
    // The same as pitch classes (bit 0 = C) for a key.
    static int absoluteMask (int key, int scale);
    // The nearest allowed note to a MIDI pitch (with fraction) in key and scale.
    static int nearestNote (double midi, int key, int scale);
    // The nearest note whose pitch class is in mask (bit 0 = C); the sung note itself when the mask is empty.
    static int nearestInMask (double midi, int mask);
    // The notes allowed right now (pitch classes, bit 0 = C): the scale in its key, or the keyboard's notes.
    int allowedNotes() const;

    const ModuleInfo& getInfo() const override { return info; }
    void addParameters (juce::AudioProcessorValueTreeState::ParameterLayout&) const override;
    juce::String getHelp (const juce::String& paramId) const override { return help (paramId); }
    juce::String getSummary (juce::AudioProcessorValueTreeState& s) const override
    {
        return paramText (s, ids::key) + " " + paramText (s, ids::scale);
    }
    static juce::String help (const juce::String& paramId);

    void attach (juce::AudioProcessorValueTreeState&) override;
    void prepare (double sampleRate, int maxBlock, int numChannels) override;
    void reset() override;
    void process (float* const* channels, int numChannels, int numSamples) override;
    std::unique_ptr<juce::Component> createPage (juce::AudioProcessorValueTreeState&) override;
    std::vector<FactoryBlockPreset> getFactoryPresets() const override;
    // Low latency: no wait for the analysis (about 3 ms instead of 18; the correction lags the voice a little, so a
    // fast vibrato is followed less closely).
    int getLatencySamples() const override { return lowLatency.load() ? shifterLatency : latency; }
    void setLowLatency (bool on) override { lowLatency = on; }
    bool supportsLowLatency() const override { return true; }
    juce::String lowLatencyHelp() const override { return "Tune: about 3 ms instead of 18 (no wait for the analysis); the correction follows a fast vibrato a little later."; }
    size_t getMemoryEstimate (double r) const override { return (size_t) (r * 0.25 * 4 * 2 * maxChannels); }

    // For the page: the last pitches, sung and corrected (MIDI with fraction, negative without a pitch).
    static constexpr int historySize = 300;
    struct Point
    {
        std::atomic<float> sung { -1.0f }, target { -1.0f }, out { -1.0f };
    };
    std::array<Point, historySize> history;
    // Auto key: the key heard in the voice (0-11 major, 12-23 minor, -1 not yet) and how sure.
    std::atomic<int> heardKey { -1 };
    std::atomic<float> heardConfidence { 0.0f }, heardSeconds { 0.0f };
    // The note sung right now (MIDI, -1 none), for the keyboard.
    std::atomic<int> singingNote { -1 };

    TuneModule() { startTimerHz (2); }
    ~TuneModule() override { stopTimer(); }
    std::atomic<int> historyWrite { 0 };

private:
    PitchTracker tracker;
    std::array<PitchShifter, maxChannels> shifters;
    // The sound waits for its own pitch estimate (which describes the middle of the analysis window), so a
    // correction lands on the stretch it was measured on: vibrato is followed, not chased.
    std::array<std::vector<float>, maxChannels> align;
    int alignSamples = 0, alignWrite = 0, shifterLatency = 0;
    std::atomic<bool> lowLatency { false };
    bool aligned = true; // whether the align delay is in use (switching clears it)
    std::vector<float> mono;
    double rate = 48000.0;
    int latency = 0, note = -1, unvoicedHops = 0;
    double correction = 0.0; // semitones now
    std::array<float, 12> chroma {}; // pitch classes sung, fading over about 30 s (Auto key)
    void timerCallback() override;
    std::atomic<float>* key = nullptr, *scale = nullptr, *speed = nullptr, *amount = nullptr, *autoKey = nullptr;
    std::array<std::atomic<float>*, 12> noteParams {};
    juce::AudioProcessorValueTreeState* stateRef = nullptr;
};

} // namespace diesl
