#pragma once

#include "shared/core/Biquad.h"
#include "shared/core/DspMath.h"
#include "shared/core/EffectModule.h"
#include "shared/core/PitchTracker.h"

#include <array>

namespace diesl
{

// An easy vocoder: the voice (modulator) is split into bands, and each band's level shapes the same band of a
// carrier. The carrier is built in - a saw that follows the sung pitch (Robot), a power chord on it (Chord) or
// noise (Whisper) - or comes from a synth on the sidechain input (the Diesl Vocoder plugin; channels 3/4 in
// Reaper). Sibilance lets the S and T sounds of the voice through so the words stay clear; Formant moves the
// carrier's bands for a smaller or bigger voice.
class VocoderModule : public EffectModule
{
public:
    struct ids
    {
        static constexpr auto on = "voc_on";
        static constexpr auto carrier = "voc_carrier";
        static constexpr auto octave = "voc_octave";
        static constexpr auto bands = "voc_bands";
        static constexpr auto response = "voc_response";
        static constexpr auto formant = "voc_formant";
        static constexpr auto sibilance = "voc_sibilance";
        static constexpr auto mix = "voc_mix";
    };
    enum class Carrier { robot, chord, whisper, sidechain };
    static const ModuleInfo info;
    static constexpr int maxBands = 32;
    static const juce::StringArray& carrierNames();
    static const juce::StringArray& bandChoices();

    const ModuleInfo& getInfo() const override { return info; }
    void addParameters (juce::AudioProcessorValueTreeState::ParameterLayout&) const override;
    juce::String getHelp (const juce::String& paramId) const override { return help (paramId); }
    juce::String getSummary (juce::AudioProcessorValueTreeState& s) const override
    {
        return paramText (s, ids::carrier) + "  " + paramText (s, ids::mix);
    }
    static juce::String help (const juce::String& paramId);

    void attach (juce::AudioProcessorValueTreeState&) override;
    void prepare (double sampleRate, int maxBlock, int numChannels) override;
    void reset() override;
    void process (float* const* channels, int numChannels, int numSamples) override;
    std::unique_ptr<juce::Component> createPage (juce::AudioProcessorValueTreeState&) override;
    std::vector<FactoryBlockPreset> getFactoryPresets() const override;
    bool wantsSidechain() const override { return true; }
    void setSidechain (const float* const* ch, int count) override { key = ch; keyChannels = count; }

    // Whether the host can feed a sidechain (the Diesl Vocoder and VoxStack can); without one the Sidechain
    // carrier falls back to Robot.
    bool sidechainAvailable = true;
    // With the Sidechain carrier: the synth's peak on 3/4 in the last block (0 = silent), or -1 while nothing is
    // routed there and Robot plays instead. For the page's setup hint.
    std::atomic<float> sidechainPeak { -1.0f };
    // Band levels of the voice right now (0..1), for the page.
    std::array<std::atomic<float>, maxBands> bandLevel {};
    int bandCount() const { return activeBands; }

private:
    void setupBands (int count, float formantSemitones);
    float oscillator (double hz, double& phase) const;

    double rate = 48000.0;
    PitchTracker tracker;
    std::vector<float> mono, dryL, dryR;
    struct Band
    {
        Biquad mod[2], car[2];
        float modEnv = 0.0f, carEnv = 0.0f;
    };
    std::array<Band, maxBands> band;
    Biquad sibilanceFilter;
    int activeBands = 0;
    float shownFormant = 1.0e9f, attack = 0.0f, carRelease = 0.0f;
    double carrierHz = 110.0, carrierTarget = 110.0, phases[3] {};
    juce::Random noise;
    const float* const* key = nullptr;
    int keyChannels = 0;
    std::atomic<float>* carrier = nullptr, *octave = nullptr, *bands = nullptr, *response = nullptr, *formant = nullptr,
                      *sibilance = nullptr, *mix = nullptr;
};

} // namespace diesl
