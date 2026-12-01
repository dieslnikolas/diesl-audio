#pragma once

#include "Biquad.h"
#include "DspMath.h"
#include "InstanceRegistry.h"

#include <algorithm>
#include <cmath>

namespace diesl
{

// The compact spectrum a Diesl plugin publishes in the InstanceRegistry: the level (dBFS, a peak follower) of its
// output in each of the registry's 16 log-spaced bands from 20 Hz to 20 kHz. Diesl Space ducks against it when it
// picks another instance as its source. Real-time safe: two band-pass filters in a row per band on the mono sum, so
// a tone stays about 50 dB down three octaves away and does not seem to sit in bands it is not in.
class BandMeter
{
public:
    static constexpr int bands = InstanceRegistry::bands;
    static constexpr float firstHz = 20.0f, lastHz = 20000.0f;

    // The centre of band b (the bands split 20 Hz - 20 kHz evenly in octaves).
    static float bandHz (int b) { return firstHz * std::pow (lastHz / firstHz, ((float) b + 0.5f) / (float) bands); }

    void prepare (double sampleRate)
    {
        // As wide as the spacing of the bands.
        const double octaves = std::log2 ((double) lastHz / firstHz) / bands;
        const double q = std::sqrt (std::pow (2.0, octaves)) / (std::pow (2.0, octaves) - 1.0);
        for (int b = 0; b < bands; ++b)
            for (auto& f : filter[b])
                f.set (Biquad::Type::bandPass, sampleRate, std::min ((double) bandHz (b), sampleRate * 0.45), q);
        attack = timeCoeff (2.0f, sampleRate);
        release = timeCoeff (60.0f, sampleRate);
        reset();
    }

    void reset()
    {
        for (int b = 0; b < bands; ++b)
        {
            for (auto& f : filter[b])
                f.reset();
            env[b] = 0.0f;
        }
    }

    void process (const float* const* channels, int numChannels, int n)
    {
        if (numChannels <= 0)
            return;
        for (int i = 0; i < n; ++i)
        {
            float x = 0.0f;
            for (int c = 0; c < numChannels; ++c)
                x += channels[c][i];
            x /= (float) numChannels;
            for (int b = 0; b < bands; ++b)
            {
                const float level = std::abs (filter[b][1].processSample (filter[b][0].processSample (x)));
                env[b] = level + (level > env[b] ? attack : release) * (env[b] - level);
            }
        }
    }

    // dBFS per band, `bands` values.
    void read (float* db) const
    {
        for (int b = 0; b < bands; ++b)
            db[b] = std::max (gainToDb (env[b]), -110.0f);
    }

private:
    Biquad filter[bands][2];
    float env[bands] {};
    float attack = 0.0f, release = 0.0f;
};

} // namespace diesl
