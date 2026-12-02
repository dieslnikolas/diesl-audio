#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>

#include <memory>

#include "shared/modules/reverb/ReverbDsp.h"

namespace diesl
{

// A measured space as read from its file: stereo (a mono file plays on both sides), starting at the direct
// sound, at most maxSeconds long and normalised to unit energy. Kept at the file's rate; shape() fits it to
// the host rate and the knobs.
struct SpaceIr
{
    juce::AudioBuffer<float> buffer;
    double rate = 48000.0;
    float rt60 = 1.0f; // the space's own decay time, measured from the file (seconds)
};

// The Reverb's "Real space" mode: convolution with an impulse response (the OpenAIR spaces of the sound kit).
// Reading and shaping the IR run off the audio thread; process() only runs the convolution (JUCE's, zero
// latency: a small uniform head, bigger partitions for the tail), the pre-delay and the cuts.
class SpaceReverb
{
public:
    // Longer IRs are cut (with a fade): a cathedral rings far longer than any guitar part needs, and the
    // convolution's cost grows with the length.
    static constexpr double maxSeconds = 6.0;
    // The wet level next to the algorithmic reverb at the same Mix (measured with noise bursts, see the tests).
    static constexpr float wetGain = 0.64f;

    // Reads an IR file (wav, aiff, flac). nullptr with a reason when it cannot be used.
    static std::shared_ptr<const SpaceIr> read (const juce::File& file, juce::String& error);

    // The IR as it plays: at the host rate, stretched by Size, shortened by Decay, darkened by Tone.
    struct Shaped
    {
        juce::AudioBuffer<float> buffer;
        std::vector<float> envelopeDb; // envelopePoints steps over `seconds`, dB below the peak
        float seconds = 0.0f;          // length of the shaped IR
        float naturalRt60 = 0.0f;      // the space's decay time at this Size (Decay above it changes nothing)
        float rt60 = 0.0f;             // decay time as it plays
    };
    static constexpr int envelopePoints = 240;
    // size 0..1 (0.5 = as measured, 0 = about 0.6x, 1 = about 1.6x as long), decaySeconds = wanted RT60,
    // toneHz = damping of the tail (the first reflections stay bright).
    static Shaped shape (const SpaceIr& ir, double hostRate, float size, float decaySeconds, float toneHz);
    static float stretchFor (float size) { return std::pow (2.0f, (std::clamp (size, 0.0f, 1.0f) - 0.5f) * 1.4f); }
    // RT60 from the Schroeder decay of the summed channels (T20 line, extrapolated to 60 dB).
    static float measureRt60 (const juce::AudioBuffer<float>& ir, double rate);

    void prepare (double sr, int maxBlock);
    void reset();
    // Thread-safe: the convolution prepares the IR on its own thread and crossfades to it.
    void load (juce::AudioBuffer<float>&& ir, double rate);
    // Length (samples) of the IR the convolution plays now; a loaded IR only takes over in process(), once ready.
    // Call it from the thread that runs process().
    int getPlayingLength() const { return convolution.getCurrentIRSize(); }
    void setCuts (float lowCutHz, float highCutHz);
    // Stereo in place; the input is summed to mono like the algorithmic reverb.
    // wetGains: optional per-sample gain on the wet part (ducking).
    void process (float* left, float* right, int n, float predelayMs, float mix, const float* wetGains = nullptr);

private:
    juce::dsp::Convolution convolution { juce::dsp::Convolution::NonUniform { 1024 } };
    double sampleRate = 48000.0;
    int blockSize = 512;
    DelayLine predelay;
    juce::AudioBuffer<float> wet;
    Biquad wetLow[2], wetHigh[2];
    float lastLowCut = -1.0f, lastHighCut = -1.0f;
};

} // namespace diesl
