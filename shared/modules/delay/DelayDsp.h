#pragma once

#include <cmath>
#include <numbers>

#include "shared/core/Biquad.h"
#include "shared/core/DelayLine.h"
#include "shared/core/DspMath.h"

namespace diesl
{

// Stereo delay: tone filter and a touch of tape-like wobble in the repeats, optional ping-pong.
class StereoDelay
{
public:
    static constexpr double maxSeconds = 2.5;

    void prepare (double sr)
    {
        sampleRate = sr;
        for (auto& l : lines)
            l.resize ((int) (sr * maxSeconds) + 64);
        reset();
    }

    void reset()
    {
        for (auto& l : lines)
            l.clear();
        for (auto& f : tone)
            f.reset();
        smoothedDelay = -1.0f;
        lfoPhase = 0.0f;
    }

    // timeMs: echo spacing, feedback 0..0.95, mix 0..1, toneHz: low-pass in the repeats.
    // wetGains: optional per-sample gain on the echoes you hear (ducking); what feeds back is not touched, so the
    // echoes bloom when the singing stops.
    void process (float* left, float* right, int n, float timeMs, float feedback, float mix, float toneHz, bool pingPong,
                  const float* wetGains = nullptr)
    {
        if (toneHz != lastTone)
        {
            for (auto& f : tone)
                f.set (Biquad::Type::lowPass, sampleRate, toneHz, 0.6);
            lastTone = toneHz;
        }

        const float target = std::clamp (timeMs * 0.001f * (float) sampleRate, 1.0f, (float) lines[0].capacity() - 8.0f);
        if (smoothedDelay < 0.0f)
            smoothedDelay = target;
        const float glide = 1.0f - timeCoeff (60.0f, sampleRate);
        const float lfoStep = (float) (2.0 * std::numbers::pi * 0.35 / sampleRate);
        const float wobble = 0.0007f * (float) sampleRate * 0.25f; // ~0.2 ms
        const float dry = 1.0f - 0.4f * mix;

        for (int i = 0; i < n; ++i)
        {
            smoothedDelay += glide * (target - smoothedDelay);
            lfoPhase += lfoStep;
            if (lfoPhase > 6.2831853f)
                lfoPhase -= 6.2831853f;
            const float d = smoothedDelay + wobble * (1.0f + std::sin (lfoPhase));

            const float inL = left[i], inR = right[i];
            const float echoL = lines[0].read (d), echoR = lines[1].read (d);

            if (pingPong)
            {
                // Mono input enters on the left, then bounces between the sides.
                lines[0].push (tone[0].processSample (0.5f * (inL + inR) + feedback * echoR));
                lines[1].push (tone[1].processSample (feedback * echoL));
            }
            else
            {
                lines[0].push (tone[0].processSample (inL + feedback * echoL));
                lines[1].push (tone[1].processSample (inR + feedback * echoR));
            }

            const float w = wetGains != nullptr ? mix * wetGains[i] : mix;
            left[i] = dry * inL + w * echoL;
            right[i] = dry * inR + w * echoR;
        }
    }

private:
    double sampleRate = 48000.0;
    DelayLine lines[2];
    Biquad tone[2];
    float lastTone = -1.0f, smoothedDelay = -1.0f, lfoPhase = 0.0f;
};

} // namespace diesl
