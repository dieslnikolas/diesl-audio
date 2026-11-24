#pragma once

#include "shared/core/EffectModule.h"
#include "shared/core/KeyFinder.h"

#include <juce_dsp/juce_dsp.h>

#include <array>

namespace diesl
{

// Diesl Key: listens to whatever plays through it (the master, a bus) and names the key. A chromagram from a 16k
// FFT (65 Hz - 2 kHz) is averaged over Memory seconds and matched against the major and minor key profiles. The
// sound passes through untouched. The result is also two read-only parameters, Detected Key (0-11 major, 12-23
// minor) and Confidence (%), so a host script can read it (the Nikous Key panel does).
class KeyModule : public EffectModule, private juce::Timer
{
public:
    struct ids
    {
        static constexpr auto on = "key_on";
        static constexpr auto memory = "key_memory";
        static constexpr auto detected = "key_detected";
        static constexpr auto confidence = "key_confidence";
    };
    static const ModuleInfo info;
    static constexpr int fftOrder = 14, fftSize = 1 << fftOrder, hop = fftSize / 2;

    KeyModule() { startTimerHz (4); }
    ~KeyModule() override { stopTimer(); }

    const ModuleInfo& getInfo() const override { return info; }
    void addParameters (juce::AudioProcessorValueTreeState::ParameterLayout&) const override;
    juce::String getHelp (const juce::String& paramId) const override { return help (paramId); }
    static juce::String help (const juce::String& paramId);

    void attach (juce::AudioProcessorValueTreeState&) override;
    void prepare (double sampleRate, int maxBlock, int numChannels) override;
    void reset() override {}
    void process (float* const* channels, int numChannels, int numSamples) override;
    std::unique_ptr<juce::Component> createPage (juce::AudioProcessorValueTreeState&) override;

    // Forget what was heard (the page's button; done on the audio thread at the next block).
    void forget() { forgetRequested = true; }

    std::atomic<int> key { -1 }, second { -1 };
    std::atomic<float> confidence { 0.0f }, heardSeconds { 0.0f };
    std::array<std::atomic<float>, 12> chromaShown {};

private:
    void analyse();
    void timerCallback() override;

    juce::dsp::FFT fft { fftOrder };
    std::vector<float> ring, work, window;
    std::vector<int> binClass;
    std::array<float, 12> chroma {};
    int write = 0, sinceHop = 0;
    double rate = 48000.0;
    std::atomic<bool> forgetRequested { false };
    std::atomic<float>* memory = nullptr;
    juce::RangedAudioParameter* detectedParam = nullptr, *confidenceParam = nullptr;
};

} // namespace diesl
