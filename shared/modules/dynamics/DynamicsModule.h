#pragma once

#include "shared/core/EffectModule.h"

#include <atomic>

namespace diesl
{

// Common ground of the gate and the compressor: the meters their graph reads.
class DynamicsModule : public EffectModule
{
public:
    // Input peak (linear) and deepest gain reduction (dB, <= 0) since the UI last took them with exchange().
    std::atomic<float> inputPeak { 0.0f }, maxReduction { 0.0f };

    // Gain reduction of the last block in dB (<= 0).
    virtual float getReduction() const = 0;
    // Static curve for the graph: output level for a steady input level, from the current parameters.
    virtual float transferDb (float inDb) const = 0;
    virtual float thresholdDb() const = 0;
    virtual bool isGate() const = 0;

protected:
    static float peakOf (const float* const* channels, int numChannels, int n)
    {
        float m = 0.0f;
        for (int c = 0; c < numChannels; ++c)
            for (int i = 0; i < n; ++i)
                m = std::max (m, std::abs (channels[c][i]));
        return m;
    }

    static void storeMin (std::atomic<float>& a, float v)
    {
        float cur = a.load (std::memory_order_relaxed);
        while (v < cur && ! a.compare_exchange_weak (cur, v, std::memory_order_relaxed)) {}
    }

    static void storeMax (std::atomic<float>& a, float v)
    {
        float cur = a.load (std::memory_order_relaxed);
        while (v > cur && ! a.compare_exchange_weak (cur, v, std::memory_order_relaxed)) {}
    }
};

} // namespace diesl
