#pragma once

#include "DspMath.h"

#include <algorithm>
#include <cmath>

#include <atomic>

namespace diesl
{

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

} // namespace diesl
