#pragma once

#include "DspMath.h"

#include <algorithm>
#include <cmath>

#include <atomic>
#include <cstdint>
#include <iterator>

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
        sampleRate = sr;
        setRelease (80.0f);
        reset();
    }

    // How long the gain takes to come back after a peak (80 ms by default).
    void setRelease (float ms)
    {
        if (ms != releaseMs)
        {
            releaseMs = ms;
            release = timeCoeff (ms, sampleRate);
        }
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
    double sampleRate = 48000.0;
    float gain = 1.0f, release = 0.0f, releaseMs = -1.0f;
};

} // namespace diesl

namespace diesl
{

// Master limiter with a short lookahead: the gain starts to drop before a peak arrives, so it is smooth (no click
// on the transient) and still nothing gets over the ceiling. Latency = the lookahead. Stereo-linked.
//
// Per sample: the gain the newest sample needs; the smallest of those over the lookahead window; that recovers
// over the release; and a moving average of it over the window. Each value in the average is already at or
// below what the delayed sample needs, so the average is too: no overshoot, and the dip is a smooth ramp.
class LookaheadLimiter
{
public:
    static constexpr double lookaheadMs = 2.0;
    static constexpr int maxWindow = 1024; // up to 384 kHz

    void prepare (double sr)
    {
        sampleRate = sr;
        window = std::clamp ((int) std::lround (lookaheadMs * sr / 1000.0), 2, maxWindow);
        releaseMs = -1.0f;
        setRelease (80.0f);
        reset();
    }

    int getLatencySamples() const { return window - 1; }

    void setRelease (float ms)
    {
        if (ms != releaseMs)
        {
            releaseMs = ms;
            release = timeCoeff (ms, sampleRate);
        }
    }

    void reset()
    {
        std::fill (std::begin (needed), std::end (needed), 1.0f);
        std::fill (std::begin (held), std::end (held), 1.0f);
        std::fill (std::begin (delayL), std::end (delayL), 0.0f);
        std::fill (std::begin (delayR), std::end (delayR), 0.0f);
        pos = 0;
        sum = (double) window;
        recovering = 1.0f;
        dequeHead = dequeTail = counter = 0;
        reduction.store (0.0f, std::memory_order_relaxed);
    }

    void process (float* left, float* right, int n, float ceilingDb)
    {
        const float ceiling = dbToGain (ceilingDb);
        float minGain = 1.0f;
        for (int i = 0; i < n; ++i)
        {
            const float l = left[i], r = right != nullptr ? right[i] : 0.0f;
            const float peak = std::max (std::abs (l), std::abs (r));
            const float need = peak > ceiling ? ceiling / peak : 1.0f;

            // Sliding minimum over the window: a monotonic queue of sample counters (no allocation).
            needed[pos] = need;
            while (dequeTail > dequeHead && needed[dequeIdx[(dequeTail - 1) % maxWindow] % (size_t) window] >= need)
                --dequeTail;
            dequeIdx[dequeTail % maxWindow] = counter;
            ++dequeTail;
            while (dequeIdx[dequeHead % maxWindow] + (std::uint64_t) window <= counter)
                ++dequeHead;
            const float windowMin = needed[dequeIdx[dequeHead % maxWindow] % (size_t) window];

            recovering = windowMin < recovering ? windowMin : windowMin + release * (recovering - windowMin);

            sum += (double) recovering - (double) held[pos];
            held[pos] = recovering;
            const float gain = (float) std::min (1.0, sum / (double) window);

            // The output is the input from window - 1 samples ago.
            const int out = (pos + 1) % window;
            const float dl = delayL[out], dr = delayR[out];
            delayL[pos] = l;
            delayR[pos] = r;
            left[i] = dl * gain;
            if (right != nullptr)
                right[i] = dr * gain;
            minGain = std::min (minGain, gain);

            pos = (pos + 1) % window;
            ++counter;
        }
        reduction.store (gainToDb (minGain), std::memory_order_relaxed);
    }

    std::atomic<float> reduction { 0.0f };

private:
    double sampleRate = 48000.0;
    int window = 96, pos = 0;
    float release = 0.0f, releaseMs = -1.0f, recovering = 1.0f;
    double sum = 96.0;
    float needed[maxWindow] {}, held[maxWindow] {}, delayL[maxWindow] {}, delayR[maxWindow] {};
    std::uint64_t dequeIdx[maxWindow] {};
    std::uint64_t dequeHead = 0, dequeTail = 0, counter = 0;
};

} // namespace diesl
