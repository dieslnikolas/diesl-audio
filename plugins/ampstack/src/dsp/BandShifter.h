#pragma once

namespace ampstack
{

// Polyphonic pitch shifter with almost no latency, used for the octaver, the bass voice and the
// free-interval shift.
//
// The input goes through a bank of complex (analytic) band-pass filters, a few per semitone-ish
// region. Every sample, each band reports an amplitude and an instantaneous frequency. A band that is
// louder than both neighbours marks a partial; it is resynthesised as a sine at k times its frequency
// with the amplitude corrected for where the partial sits on the band's slope. Tuning is exact because
// the frequency is measured every sample; chords work because separate partials make separate peaks.
// The delay is the group delay of the band filters, a few milliseconds.
//
// The output phase of a partial is carried from band to band: a band whose louder neighbour runs at the
// same frequency inherits that neighbour's phasor, so a note that glides from one band into the next
// (bends, vibrato) continues without a phase jump.
// (Related to the octave doubler of Thuillier & Välimäki, 2016, and to phase-locked vocoders.)
class BandShifter
{
public:
    static constexpr int maxBands = 72;
    static constexpr int maxVoices = 2;

    void prepare (double sampleRate, int numVoices, float minHz = 60.0f, float maxHz = 4500.0f, int bandsPerOctave = 6);
    void reset();

    // Frequency ratio of a voice: 0.5 = octave down, 2 = octave up, 2^(n/12) = n semitones.
    void setRatio (int voice, float r) { ratio[voice] = r; }

    // outputs[v] receives voice v; a nullptr skips writing (the voice is still tracked).
    void process (const float* input, float* const* outputs, int numSamples);

    int numBands() const { return bands; }

private:
    int bands = 0, voices = 1;
    float norm = 1.0f;
    float ratio[maxVoices] { 0.5f, 2.0f };

    alignas (32) float poleRe[maxBands] {}, poleIm[maxBands] {}, inGain[maxBands] {};
    alignas (32) float centre[maxBands + 2] {}, radius[maxBands + 2] {}, slopeScale[maxBands + 2] {};
    alignas (32) float s1Re[maxBands] {}, s1Im[maxBands] {}, s2Re[maxBands] {}, s2Im[maxBands] {};
    // Rotation phasors per voice and band, double-buffered so a band can read its neighbours'
    // previous values inside a vectorised loop. Band b lives at index b + 1; both ends are padding.
    alignas (32) float phRe[maxVoices][2][maxBands + 2] {}, phIm[maxVoices][2][maxBands + 2] {};
    int bufferIndex = 0;
};

} // namespace ampstack
