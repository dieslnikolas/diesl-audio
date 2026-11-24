#pragma once

#include "shared/core/DspMath.h"

#include <atomic>

namespace diesl
{

// Noise gate with hysteresis and hold, so sustained notes do not chatter when they decay through the threshold.
class NoiseGate
{
public:
    void prepare (double sr)
    {
        sampleRate = sr;
        envAttack = timeCoeff (0.5f, sr);
        envRelease = timeCoeff (30.0f, sr);
        gainAttack = timeCoeff (0.8f, sr);
        holdSamples = (int) (0.02 * sr);
        reset();
    }

    void reset()
    {
        env = 0.0f;
        gain = 1.0f;
        open = true;
        holdCounter = 0;
    }

    void setParameters (float thresholdDb, float releaseMs, float attackMs = 0.8f)
    {
        gainAttack = timeCoeff (attackMs, sampleRate);
        openThreshold = dbToGain (thresholdDb);
        closeThreshold = dbToGain (thresholdDb - hysteresisDb);
        gainRelease = timeCoeff (releaseMs, sampleRate);
    }

    void process (float* data, int numSamples)
    {
        float* channels[] { data };
        process (channels, 1, numSamples);
    }

    // Several channels, linked: the loudest channel opens the gate and all of them get the same gain.
    void process (float* const* channels, int numChannels, int numSamples)
    {
        float minGain = 1.0f;
        for (int i = 0; i < numSamples; ++i)
        {
            float level = 0.0f;
            for (int c = 0; c < numChannels; ++c)
                level = std::max (level, std::abs (channels[c][i]));
            env = level > env ? level + envAttack * (env - level) : level + envRelease * (env - level);

            if (env >= openThreshold)
            {
                open = true;
                holdCounter = holdSamples;
            }
            else if (env < closeThreshold)
            {
                if (holdCounter > 0)
                    --holdCounter;
                else
                    open = false;
            }

            const float target = open ? 1.0f : 0.0f;
            gain = target + (target > gain ? gainAttack : gainRelease) * (gain - target);
            // The release only approaches zero: once it is 100 dB down the gate is shut for real, so nothing after it
            // (the EQ's spectrum, a compressor's makeup) sees a faint remainder.
            if (! open && gain < 1.0e-5f)
                gain = 0.0f;
            for (int c = 0; c < numChannels; ++c)
                channels[c][i] *= gain;
            minGain = std::min (minGain, gain);
        }
        reduction.store (gainToDb (minGain), std::memory_order_relaxed);
    }

    // Gain reduction of the last block in dB (<= 0), for the UI.
    std::atomic<float> reduction { 0.0f };

private:
    static constexpr float hysteresisDb = 6.0f;
    double sampleRate = 48000.0;
    float env = 0.0f, gain = 1.0f;
    float envAttack = 0.0f, envRelease = 0.0f, gainAttack = 0.0f, gainRelease = 0.0f;
    float openThreshold = 0.0f, closeThreshold = 0.0f;
    int holdSamples = 0, holdCounter = 0;
    bool open = true;
};

} // namespace diesl
