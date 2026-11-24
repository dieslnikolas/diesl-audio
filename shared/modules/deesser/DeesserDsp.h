#pragma once

#include "shared/core/Biquad.h"
#include "shared/core/DspMath.h"

#include <algorithm>
#include <array>
#include <atomic>

namespace diesl
{

// Split-band de-esser: the sound is split at the frequency into a low and a high band (complementary, so the
// two add back to the input exactly), a detector listens to the sibilance band, and only the high band is turned
// down while an "s" is over the threshold, by at most Range. Channels are linked.
class Deesser
{
public:
    static constexpr int maxChannels = 2;

    void prepare (double sr)
    {
        sampleRate = sr;
        attack = timeCoeff (0.5f, sr);
        release = timeCoeff (60.0f, sr);
        lastFreq = -1.0f;
        reset();
    }

    void reset()
    {
        for (auto& f : split)
            f.reset();
        for (auto& f : detect)
            f.reset();
        envDb = 0.0f;
    }

    // freq: where the sibilance starts (3-12 kHz), threshold in dB, range = most reduction in dB.
    void process (float* const* channels, int numChannels, int n, float freq, float thresholdDb, float rangeDb, bool listen = false)
    {
        numChannels = std::min (numChannels, maxChannels);
        if (freq != lastFreq)
        {
            for (auto& f : split)
                f.set (Biquad::Type::lowPass, sampleRate, freq, 0.707);
            for (auto& f : detect)
                f.set (Biquad::Type::highPass, sampleRate, freq, 0.707);
            lastFreq = freq;
        }
        float most = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            float level = 0.0f;
            for (int c = 0; c < numChannels; ++c)
                level = std::max (level, std::abs (detect[(size_t) c].processSample (channels[c][i])));
            // About 3:1 above the threshold, never more than Range.
            const float target = std::min (rangeDb, std::max (0.0f, (gainToDb (level) - thresholdDb) * 0.66f));
            envDb = target + (target > envDb ? attack : release) * (envDb - target);
            const float g = dbToGain (-envDb);
            for (int c = 0; c < numChannels; ++c)
            {
                const float x = channels[c][i];
                const float low = split[(size_t) c].processSample (x);
                const float high = x - low;
                channels[c][i] = listen ? high * (1.0f - g) : low + high * g; // listen: only what is taken away
            }
            most = std::max (most, envDb);
        }
        reduction.store (-most, std::memory_order_relaxed);
    }

    std::atomic<float> reduction { 0.0f }; // dB, <= 0, of the last block

private:
    double sampleRate = 48000.0;
    float attack = 0.0f, release = 0.0f, envDb = 0.0f, lastFreq = -1.0f;
    std::array<Biquad, maxChannels> split, detect;
};

} // namespace diesl
