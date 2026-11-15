#pragma once

#include <cmath>
#include <vector>

#include "BandShifter.h"

namespace ampstack
{

// Free-interval pitch shift (drop tunings, fifths, ...) on top of the band shifter: exact tuning,
// works on chords, adds only the few milliseconds of filter delay. The band bank covers 50 Hz-6 kHz,
// which is the whole useful range of a guitar DI.
class PitchShifter
{
public:
    void prepare (double sampleRate, int maxBlock)
    {
        shifter.prepare (sampleRate, 1, 50.0f, 6000.0f, 6);
        wet.assign ((size_t) maxBlock, 0.0f);
        lastSemitones = 1000.0f;
    }

    void reset() { shifter.reset(); }

    void process (float* data, int numSamples, float semitones, float mix)
    {
        if (semitones != lastSemitones)
        {
            shifter.setRatio (0, std::pow (2.0f, semitones / 12.0f));
            lastSemitones = semitones;
        }

        float* outs[] = { wet.data() };
        shifter.process (data, outs, numSamples);
        for (int i = 0; i < numSamples; ++i)
            data[i] += mix * (wet[(size_t) i] - data[i]);
    }

private:
    BandShifter shifter;
    std::vector<float> wet;
    float lastSemitones = 1000.0f;
};

} // namespace ampstack
