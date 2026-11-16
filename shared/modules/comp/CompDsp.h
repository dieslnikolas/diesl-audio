#pragma once

#include "shared/core/DspMath.h"

#include <atomic>

namespace diesl
{

// Feed-forward compressor with a soft knee, log-domain detector.
class Compressor
{
public:
    void prepare (double sr)
    {
        sampleRate = sr;
        reset();
    }

    void reset() { envDb = 0.0f; }

    void setParameters (float thresholdDb, float ratio, float attackMs, float releaseMs, float makeupDb)
    {
        threshold = thresholdDb;
        slope = 1.0f - 1.0f / std::max (ratio, 1.0f);
        attack = timeCoeff (attackMs, sampleRate);
        release = timeCoeff (releaseMs, sampleRate);
        makeup = dbToGain (makeupDb);
    }

    void process (float* data, int numSamples)
    {
        float* channels[] { data };
        process (channels, 1, numSamples);
    }

    // Several channels, linked: the loudest channel drives the detector and all of them get the same gain.
    void process (float* const* channels, int numChannels, int numSamples)
    {
        float maxReduction = 0.0f;
        for (int i = 0; i < numSamples; ++i)
        {
            float level = 0.0f;
            for (int c = 0; c < numChannels; ++c)
                level = std::max (level, std::abs (channels[c][i]));
            const float inDb = gainToDb (level);
            const float reductionDb = reductionFor (inDb - threshold, slope);

            // envDb tracks the gain reduction: attack while it grows, release while it shrinks.
            envDb = reductionDb + (reductionDb > envDb ? attack : release) * (envDb - reductionDb);
            const float g = dbToGain (-envDb) * makeup;
            for (int c = 0; c < numChannels; ++c)
                channels[c][i] *= g;
            maxReduction = std::max (maxReduction, envDb);
        }
        reduction.store (-maxReduction, std::memory_order_relaxed);
    }

    // Soft-knee gain computer: reduction in dB for a level overDb above the threshold, slope = 1 - 1/ratio.
    static float reductionFor (float overDb, float slope)
    {
        if (overDb > knee * 0.5f)
            return overDb * slope;
        if (overDb > -knee * 0.5f)
            return slope * (overDb + knee * 0.5f) * (overDb + knee * 0.5f) / (2.0f * knee);
        return 0.0f;
    }

    std::atomic<float> reduction { 0.0f };

private:
    static constexpr float knee = 6.0f;
    double sampleRate = 48000.0;
    float threshold = -20.0f, slope = 0.75f, attack = 0.0f, release = 0.0f, makeup = 1.0f;
    float envDb = 0.0f;
};

} // namespace diesl
