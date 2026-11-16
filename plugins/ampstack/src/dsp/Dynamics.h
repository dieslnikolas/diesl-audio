#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>

namespace ampstack
{

inline float dbToGain (float db) { return std::pow (10.0f, db * 0.05f); }
inline float gainToDb (float g) { return 20.0f * std::log10 (std::max (g, 1.0e-9f)); }

// One-pole smoothing coefficient for a time constant in milliseconds.
inline float timeCoeff (float ms, double sampleRate)
{
    return std::exp (-1.0f / (std::max (ms, 0.01f) * 0.001f * (float) sampleRate));
}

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
        float minGain = 1.0f;
        for (int i = 0; i < numSamples; ++i)
        {
            const float level = std::abs (data[i]);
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
            data[i] *= gain;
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
        float maxReduction = 0.0f;
        for (int i = 0; i < numSamples; ++i)
        {
            const float inDb = gainToDb (std::abs (data[i]));
            const float over = inDb - threshold;
            float reductionDb = 0.0f;
            if (over > knee * 0.5f)
                reductionDb = over * slope;
            else if (over > -knee * 0.5f)
                reductionDb = slope * (over + knee * 0.5f) * (over + knee * 0.5f) / (2.0f * knee);

            // envDb tracks the gain reduction: attack while it grows, release while it shrinks.
            envDb = reductionDb + (reductionDb > envDb ? attack : release) * (envDb - reductionDb);
            data[i] *= dbToGain (-envDb) * makeup;
            maxReduction = std::max (maxReduction, envDb);
        }
        reduction.store (-maxReduction, std::memory_order_relaxed);
    }

    std::atomic<float> reduction { 0.0f };

private:
    static constexpr float knee = 6.0f;
    double sampleRate = 48000.0;
    float threshold = -20.0f, slope = 0.75f, attack = 0.0f, release = 0.0f, makeup = 1.0f;
    float envDb = 0.0f;
};

// Output safety limiter, stereo-linked, no lookahead: the gain drops at once to keep every sample under
// the ceiling and recovers over ~80 ms. It only acts on peaks above the ceiling, so normal levels pass
// untouched.
class Limiter
{
public:
    void prepare (double sr)
    {
        release = timeCoeff (80.0f, sr);
        reset();
    }

    void reset() { gain = 1.0f; }

    void process (float* left, float* right, int n, float ceilingDb)
    {
        const float ceiling = dbToGain (ceilingDb);
        float minGain = 1.0f;
        for (int i = 0; i < n; ++i)
        {
            const float peak = std::max (std::abs (left[i]), right != nullptr ? std::abs (right[i]) : 0.0f);
            const float needed = peak > ceiling ? ceiling / peak : 1.0f;
            gain = needed < gain ? needed : needed + release * (gain - needed);
            left[i] *= gain;
            if (right != nullptr)
                right[i] *= gain;
            minGain = std::min (minGain, gain);
        }
        reduction.store (gainToDb (minGain), std::memory_order_relaxed);
    }

    std::atomic<float> reduction { 0.0f };

private:
    float gain = 1.0f, release = 0.0f;
};

} // namespace ampstack
