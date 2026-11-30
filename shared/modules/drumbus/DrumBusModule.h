#pragma once

#include "shared/core/Biquad.h"
#include "shared/core/EffectModule.h"
#include "shared/modules/comp/CompDsp.h"
#include "shared/modules/tape/TapeDsp.h"

#include <array>
#include <vector>

namespace diesl
{

// Diesl Drum Bus: the usual drum bus chain in one block, for any drums (own recordings, Serum, other drum plugins)
// and the kit bus of Diesl Drums. In this order:
//   Transient shaper  Attack and Sustain (+/-). It compares a fast and a slow envelope in dB, so it reacts to the
//                     shape of a hit, not to its level: a quiet hit gets the same treatment as a loud one, and a
//                     steady sound passes at 0 dB.
//   Low end           a kick-focused boost around 60 Hz with a little less boxiness around 250 Hz, a tightening
//                     cut under 30 Hz, and Sub: harmonics of the deepest lows, so the kick reads on small speakers.
//   Smash             parallel compression: the Comp's FET character (as "Drums parallel smash"), mixed under the
//                     untouched drums by Mix.
//   Tape              Tape's Warmth (the same tone and saturation as Diesl Tape) with Drive.
//   Clip              a soft-knee clipper that shaves the peaks above -Clip dBFS; quieter parts pass untouched.
//   Punch             one macro on top: more attack, more smash, more low end and drive.
class DrumBusModule : public EffectModule
{
public:
    struct ids
    {
        static constexpr auto on = "dbus_on";
        static constexpr auto punch = "dbus_punch";
        static constexpr auto attack = "dbus_attack";
        static constexpr auto sustain = "dbus_sustain";
        static constexpr auto smash = "dbus_smash";
        static constexpr auto mix = "dbus_mix";
        static constexpr auto low = "dbus_low";
        static constexpr auto sub = "dbus_sub";
        static constexpr auto warmth = "dbus_warmth";
        static constexpr auto drive = "dbus_drive";
        static constexpr auto clip = "dbus_clip";
        static constexpr auto output = "dbus_output";
    };
    static const ModuleInfo info;
    // Most the shaper moves the level (dB), each way.
    static constexpr float shaperRangeDb = 12.0f;

    const ModuleInfo& getInfo() const override { return info; }
    void addParameters (juce::AudioProcessorValueTreeState::ParameterLayout&) const override;
    juce::String getHelp (const juce::String& paramId) const override { return help (paramId); }
    juce::String getSummary (juce::AudioProcessorValueTreeState& s) const override { return "Punch " + paramText (s, ids::punch) + "  Mix " + paramText (s, ids::mix); }
    static juce::String help (const juce::String& paramId);

    void attach (juce::AudioProcessorValueTreeState&) override;
    void prepare (double sampleRate, int maxBlock, int numChannels) override;
    void reset() override;
    void process (float* const* channels, int numChannels, int numSamples) override;
    std::unique_ptr<juce::Component> createPage (juce::AudioProcessorValueTreeState&) override;
    std::vector<FactoryBlockPreset> getFactoryPresets() const override;

    // The clipper on one sample: linear up to 80 % of the ceiling, then bending softly into it, never over.
    static float clipSample (float x, float ceiling)
    {
        const float knee = 0.8f * ceiling, a = std::abs (x);
        if (a <= knee)
            return x;
        const float y = knee + (ceiling - knee) * std::tanh ((a - knee) / (ceiling - knee));
        return x < 0.0f ? -y : y;
    }

    // For the page: the shaper's gain and the input level over the last blocks (dB), the smash's and the clipper's
    // reduction (dB, <= 0).
    static constexpr int history = 160;
    std::array<std::atomic<float>, history> gainShown {}, levelShown {};
    std::atomic<int> shownPos { 0 };
    std::atomic<float> smashDb { 0.0f }, clipDb { 0.0f };

private:
    void setFilters (float lowDb);

    double rate = 48000.0;
    int blockSize = 0;
    std::vector<float> dry;
    Compressor smasher;
    // Shaper envelopes on the linked level: attack pair (fast / slow attack), sustain pair (fast / slow release).
    float attackFast = 0.0f, attackSlow = 0.0f, sustainFast = 0.0f, sustainSlow = 0.0f, gainSmooth = 0.0f;
    float cAttackFastA = 0.0f, cAttackSlowA = 0.0f, cAttackRel = 0.0f, cSustainA = 0.0f, cSustainFastR = 0.0f,
          cSustainSlowR = 0.0f, cGain = 0.0f;
    Biquad tighten[2], kick[2], box[2], subBand[2], subClean[2];
    TapeWarmthTone tone[2];
    Biquad dcCut[2];
    float lastLow = -100.0f, lastWarmth = -1.0f;
    float levelMost = -100.0f, gainMost = 0.0f;
    int shownCounter = 0;
    std::atomic<float>* punch = nullptr, *attack = nullptr, *sustain = nullptr, *smash = nullptr, *mix = nullptr, *low = nullptr,
                      *sub = nullptr, *warmth = nullptr, *drive = nullptr, *clip = nullptr, *output = nullptr;
};

} // namespace diesl
