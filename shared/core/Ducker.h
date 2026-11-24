#pragma once

#include "DspMath.h"

#include <algorithm>
#include <atomic>
#include <cmath>

namespace diesl
{

// Ducking for a reverb or a delay: while the dry sound plays, the effect's wet part is turned down by up to
// amountDb, and it blooms back over releaseMs once the phrase ends. The duck grows with the level of the dry sound
// and is complete from about -20 dBFS up, so quiet breaths barely move it.
class Ducker
{
public:
    void prepare (double sr)
    {
        rate = sr;
        envAttack = timeCoeff (5.0f, sr);
        envRelease = timeCoeff (50.0f, sr);
        duckAttack = timeCoeff (10.0f, sr);
        reset();
    }

    void reset()
    {
        env = 0.0f;
        duckDb = 0.0f;
        current.store (0.0f, std::memory_order_relaxed);
    }

    // Writes the wet gain for each of n samples from the dry pair (right may be null).
    void compute (const float* left, const float* right, int n, float amountDb, float releaseMs, float* gains)
    {
        const float release = timeCoeff (releaseMs, rate);
        for (int i = 0; i < n; ++i)
        {
            const float level = std::max (std::abs (left[i]), right != nullptr ? std::abs (right[i]) : 0.0f);
            env = level + (level > env ? envAttack : envRelease) * (env - level);
            const float target = amountDb * std::min (1.0f, env / 0.1f);
            duckDb = target + (target > duckDb ? duckAttack : release) * (duckDb - target);
            gains[i] = dbToGain (-duckDb);
        }
        current.store (duckDb, std::memory_order_relaxed);
    }

    // How far the wet part is down right now (dB, >= 0), for the page.
    std::atomic<float> current { 0.0f };

private:
    double rate = 48000.0;
    float env = 0.0f, duckDb = 0.0f, envAttack = 0.0f, envRelease = 0.0f, duckAttack = 0.0f;
};

} // namespace diesl
