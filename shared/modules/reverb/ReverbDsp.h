#pragma once

#include <array>
#include <cmath>
#include <numbers>

#include "shared/core/Biquad.h"
#include "shared/core/DelayLine.h"
#include "shared/core/DspMath.h"

namespace diesl
{

// Feedback delay network reverb: diffusion allpasses, eight modulated lines mixed by a Householder
// matrix, damping in the loop. Size sets the decay time, tone the damping.
class Reverb
{
public:
    void prepare (double sr)
    {
        sampleRate = sr;
        const double scale = sr / 48000.0;
        predelay.resize ((int) (sr * 0.2) + 8);
        static constexpr int diffuserLengths[4] = { 142, 107, 379, 277 };
        for (int k = 0; k < 4; ++k)
        {
            diffusers[k].line.resize ((int) (diffuserLengths[k] * scale) + 4);
            diffusers[k].length = (float) (diffuserLengths[k] * scale);
        }
        static constexpr double lengthsMs[numLines] = { 29.7, 37.1, 41.1, 43.7, 53.3, 59.1, 67.9, 73.1 };
        for (int k = 0; k < numLines; ++k)
        {
            baseLengths[k] = (float) (lengthsMs[k] * 0.001 * sr);
            lengths[k] = baseLengths[k];
            lines[k].resize ((int) (baseLengths[k] * maxScale) + 64);
            lfoRate[k] = (float) (2.0 * std::numbers::pi * (0.31 + 0.13 * k) / sr);
            lfoPhase[k] = 0.7f * (float) k;
        }
        lastScale = lastDecay = lastTone = -1.0f;
        lastLowCut = lastHighCut = -1.0f;
        roomScale = -1.0f;
        reset();
    }

    void reset()
    {
        predelay.clear();
        for (auto& d : diffusers)
            d.line.clear();
        for (auto& l : lines)
            l.clear();
        damp.fill (0.0f);
        for (auto& f : wetLow)
            f.reset();
        for (auto& f : wetHigh)
            f.reset();
    }

    // Low / high cut on the wet signal (Hz).
    void setCuts (float lowCutHz, float highCutHz)
    {
        if (lowCutHz == lastLowCut && highCutHz == lastHighCut)
            return;
        for (auto& f : wetLow)
            f.set (Biquad::Type::highPass, sampleRate, lowCutHz, 0.707);
        for (auto& f : wetHigh)
            f.set (Biquad::Type::lowPass, sampleRate, highCutHz, 0.707);
        lastLowCut = lowCutHz;
        lastHighCut = highCutHz;
    }

    // size 0..1 = room dimensions (small booth .. big hall), decay = RT60 in seconds, predelayMs 0..150,
    // toneHz damping cutoff, mix 0..1, width 0..1
    // wetGains: optional per-sample gain on the wet part (ducking); null leaves it alone.
    void process (float* left, float* right, int n, float size, float decaySeconds, float predelayMs, float toneHz, float mix,
                  float width = 1.0f, const float* wetGains = nullptr)
    {
        if (lastLowCut < 0.0f)
            setCuts (20.0f, 20000.0f);
        // Size scales the delay lines; it glides per block so turning the knob does not click.
        const float targetScale = minScale + (maxScale - minScale) * std::clamp (size, 0.0f, 1.0f);
        roomScale = roomScale < 0.0f ? targetScale : roomScale + 0.25f * (targetScale - roomScale);
        if (std::abs (roomScale - lastScale) > 1.0e-4f || decaySeconds != lastDecay || toneHz != lastTone)
        {
            const double t60 = std::max (0.1, (double) decaySeconds);
            for (int k = 0; k < numLines; ++k)
            {
                lengths[k] = baseLengths[k] * roomScale;
                gain[k] = (float) std::pow (10.0, -3.0 * lengths[k] / (t60 * sampleRate));
            }
            dampCoeff = (float) std::exp (-2.0 * std::numbers::pi * toneHz / sampleRate);
            lastScale = roomScale;
            lastDecay = decaySeconds;
            lastTone = toneHz;
        }

        const float pre = std::max (1.0f, predelayMs * 0.001f * (float) sampleRate);
        const float depth = 0.0004f * (float) sampleRate; // ~0.4 ms of chorus in the tail
        const float dry = 1.0f - 0.5f * mix;
        const float wet = mix * 0.6f;
        const float mid = 0.5f * (1.0f + width), side = 0.5f * (1.0f - width);

        for (int i = 0; i < n; ++i)
        {
            predelay.push (0.5f * (left[i] + right[i]));
            float x = predelay.read (pre);

            for (auto& d : diffusers)
            {
                const float delayed = d.line.read (d.length);
                const float v = x + 0.6f * delayed;
                d.line.push (v);
                x = delayed - 0.6f * v;
            }

            float out[numLines];
            float sum = 0.0f;
            for (int k = 0; k < numLines; ++k)
            {
                lfoPhase[k] += lfoRate[k];
                if (lfoPhase[k] > 6.2831853f)
                    lfoPhase[k] -= 6.2831853f;
                const float v = lines[k].read (lengths[k] + depth * (1.0f + std::sin (lfoPhase[k])));
                damp[(size_t) k] = v + dampCoeff * (damp[(size_t) k] - v);
                out[k] = damp[(size_t) k] * gain[k];
                sum += out[k];
            }

            // Householder feedback: x - 2/N * sum keeps the loop lossless before the gains.
            const float h = sum * (2.0f / numLines);
            for (int k = 0; k < numLines; ++k)
                lines[k].push (out[k] - h + ((k & 1) ? -x : x) * 0.5f);

            const float wl = out[0] - out[2] + out[4] - out[6];
            const float wr = out[1] - out[3] + out[5] - out[7];
            float l = mid * wl + side * wr, r = mid * wr + side * wl;
            // Low and high cut on the tail only: keeps the low end and the fizz out of the space.
            l = wetLow[0].processSample (wetHigh[0].processSample (l));
            r = wetLow[1].processSample (wetHigh[1].processSample (r));
            const float w = wetGains != nullptr ? wet * wetGains[i] : wet;
            left[i] = dry * left[i] + w * l;
            right[i] = dry * right[i] + w * r;
        }
    }

private:
    static constexpr int numLines = 8;
    struct Diffuser
    {
        DelayLine line;
        float length = 1.0f;
    };

    double sampleRate = 48000.0;
    DelayLine predelay;
    Diffuser diffusers[4];
    DelayLine lines[numLines];
    float lengths[numLines] {}, gain[numLines] {}, lfoRate[numLines] {}, lfoPhase[numLines] {};
    std::array<float, numLines> damp {};
    static constexpr float minScale = 0.35f, maxScale = 1.6f;
    float baseLengths[numLines] {};
    float roomScale = -1.0f, lastScale = -1.0f, lastDecay = -1.0f;
    float dampCoeff = 0.5f, lastTone = -1.0f;
    Biquad wetLow[2], wetHigh[2];
    float lastLowCut = -1.0f, lastHighCut = -1.0f;
};

} // namespace diesl
