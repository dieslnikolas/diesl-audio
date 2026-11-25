#pragma once

#include "shared/core/Biquad.h"
#include "shared/core/EffectModule.h"

#include <vector>

namespace diesl
{

// Diesl Tape (#38): lo-fi and warmth, from tape and from vinyl.
//   Drive    soft, slightly asymmetric saturation (even harmonics), like tape pushed hard.
//   Warmth   the thing a record or a reel adds: head bump around 100 Hz, body in the low mids, softer highs, a gentle
//            squeeze of the dynamics and mono lows (as a cut record has). This is most of "warm".
//   Wow / Flutter  slow and fast pitch wobble of a worn transport (a short delay line whose time moves, reported
//            as latency).
//   Hiss     tape noise; Crackle: vinyl clicks, pops and surface noise. Both play in the gaps too, as the real thing.
//   Age      takes the highs and the deepest lows away, from a fresh reel to an old cassette.
// A plugin of its own, not a block of AmpStack or VoxStack.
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
        static constexpr auto warmth = "tape_warmth";
        static constexpr auto crackle = "tape_crackle";
        static constexpr auto age = "tape_age";
        static constexpr auto output = "tape_output";
    };
    static const ModuleInfo info;
    // Most the wobble moves the sound (ms): wow, flutter; the delay sits in the middle of that.
    static constexpr float wowMs = 4.0f, flutterMs = 0.35f, baseMs = wowMs + flutterMs + 0.5f;

    const ModuleInfo& getInfo() const override { return info; }
    void addParameters (juce::AudioProcessorValueTreeState::ParameterLayout&) const override;
    juce::String getHelp (const juce::String& paramId) const override { return help (paramId); }
    juce::String getSummary (juce::AudioProcessorValueTreeState& s) const override { return "Warmth " + paramText (s, ids::warmth) + "  Wow " + paramText (s, ids::wow); }
    static juce::String help (const juce::String& paramId);

    void attach (juce::AudioProcessorValueTreeState&) override;
    void prepare (double sampleRate, int maxBlock, int numChannels) override;
    void reset() override;
    void process (float* const* channels, int numChannels, int numSamples) override;
    std::unique_ptr<juce::Component> createPage (juce::AudioProcessorValueTreeState&) override;
    std::vector<FactoryBlockPreset> getFactoryPresets() const override;
    int getLatencySamples() const override { return (int) std::lround (baseMs * 0.001 * rate); }
    double getTailSeconds() const override { return 0.02; }

    // For the page: the wobble right now (-1..1), the reels' angle, the squeeze in dB, the last crackle (0..1).
    std::atomic<float> wobbleShown { 0.0f }, squeezeDb { 0.0f }, crackleShown { 0.0f };
    std::atomic<double> reelAngle { 0.0 };
    // The tone the tape gives at a frequency (warmth and age filters), dB, for the page's curve.
    static float responseDb (float warmth, float age, double freq, double rate = 48000.0);

private:
    void setFilters (float age, float warmth);
    float nextNoise()
    {
        seed ^= seed << 13;
        seed ^= seed >> 17;
        seed ^= seed << 5;
        return (float) (seed & 0xffff) / 32767.5f - 1.0f;
    }

    double rate = 48000.0;
    std::vector<float> line[2];
    int write = 0;
    double wowPhase = 0.0, flutterPhase = 0.0;
    float drift = 0.0f, driftTarget = 0.0f, hissState[2] {};
    int driftCounter = 0;
    uint32_t seed = 0x2468ace1u;
    float lastAge = -1.0f, lastWarmth = -1.0f;
    Biquad lowCut[2], highCut[2], bump[2], body[2], soft[2];
    Biquad crackleTone, monoSplit[2];
    float envelope = 0.0f, crackleLevel = 0.0f, crackleDecay = 0.0f, surface = 0.0f;
    std::atomic<float>* drive = nullptr, *wow = nullptr, *flutter = nullptr, *hiss = nullptr, *age = nullptr, *output = nullptr,
                      *warmth = nullptr, *crackle = nullptr;
};

} // namespace diesl
