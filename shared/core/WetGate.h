#pragma once

#include "DspMath.h"

#include <algorithm>
#include <cmath>

namespace diesl
{

// The 80s gated reverb: a hit opens the effect's wet part, it stays open for holdMs after the last loud sample and
// then shuts within a few milliseconds, so a big tail stops dead instead of fading. The dry sound is the key.
class WetGate
{
public:
    // Above this the dry sound counts as a hit (about -36 dBFS).
    static constexpr float threshold = 0.016f;

    void prepare (double sr)
    {
        rate = sr;
        open = timeCoeff (0.5f, sr);
        close = timeCoeff (12.0f, sr);
        reset();
    }

    void reset()
    {
        gain = 0.0f;
        holdLeft = 0;
    }

    // Multiplies gains (one per sample, already filled: 1 or the ducker's) by the gate; right may be null.
    void apply (const float* left, const float* right, int n, float holdMs, float* gains)
    {
        const int hold = (int) (holdMs * 0.001 * rate);
        for (int i = 0; i < n; ++i)
        {
            const float level = std::max (std::abs (left[i]), right != nullptr ? std::abs (right[i]) : 0.0f);
            if (level > threshold)
                holdLeft = hold;
            else if (holdLeft > 0)
                --holdLeft;
            const float target = holdLeft > 0 ? 1.0f : 0.0f;
            gain = target + (gain - target) * (target > gain ? open : close);
            gains[i] *= gain;
        }
    }

    float current() const { return gain; }

private:
    double rate = 48000.0;
    float open = 0.0f, close = 0.0f, gain = 0.0f;
    int holdLeft = 0;
};

} // namespace diesl
