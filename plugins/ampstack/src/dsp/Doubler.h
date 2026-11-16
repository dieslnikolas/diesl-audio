#pragma once

#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>

#include "Dynamics.h"
#include "shared/core/Biquad.h"
#include "shared/modules/comp/CompDsp.h"

namespace ampstack
{

// Turns the mono guitar into a double-tracked stereo pair. Each side gets its own short,
// slowly drifting delay (timing and pitch wander like a second take) and a slightly different tone.
class Doubler
{
public:
    void prepare (double sr)
    {
        sampleRate = sr;
        const auto size = (size_t) (sr * 0.08) + 4;
        for (auto& v : voices)
        {
            v.line.assign (size, 0.0f);
            v.writePos = 0;
        }
        voices[0].tone.set (Biquad::Type::highShelf, sr, 3000.0, 0.707, -2.0);
        voices[1].tone.set (Biquad::Type::lowShelf, sr, 250.0, 0.707, -1.5);
        voices[0].seed = 0x1234567u;
        voices[1].seed = 0x7654321u;
        reset();
    }

    void reset()
    {
        for (auto& v : voices)
        {
            std::fill (v.line.begin(), v.line.end(), 0.0f);
            v.tone.reset();
            v.drift = v.driftTarget = 0.0f;
            v.counter = 0;
        }
    }

    // mix 0..1, width 0..1, spreadMs 5..40, humanize 0..1
    void process (const float* mono, float* left, float* right, int numSamples,
                  float mix, float width, float spreadMs, float humanize)
    {
        const float baseDelay[2] = { spreadMs * 0.62f, spreadMs };
        const float depthSamples = humanize * 0.0025f * (float) sampleRate; // up to 2.5 ms of wander
        const float driftCoeff = 1.0f - timeCoeff (180.0f, sampleRate);
        const int retargetEvery = (int) (sampleRate * 0.25);
        const float dryGain = 1.0f - 0.35f * mix;
        const float sideA = mix * (0.5f + 0.5f * width), sideB = mix * (0.5f - 0.5f * width);

        for (int i = 0; i < numSamples; ++i)
        {
            const float x = mono[i];
            float out[2];
            for (int k = 0; k < 2; ++k)
            {
                auto& v = voices[k];
                const auto size = (int) v.line.size();
                v.line[(size_t) v.writePos] = x;

                if (--v.counter <= 0)
                {
                    v.driftTarget = random (v.seed) * depthSamples;
                    v.counter = retargetEvery;
                }
                v.drift += driftCoeff * (v.driftTarget - v.drift);

                const float delay = std::max (1.0f, baseDelay[k] * 0.001f * (float) sampleRate + v.drift);
                float readPos = (float) v.writePos - delay;
                if (readPos < 0.0f)
                    readPos += (float) size;
                const int i0 = (int) readPos;
                const float frac = readPos - (float) i0;
                const float s0 = v.line[(size_t) i0], s1 = v.line[(size_t) ((i0 + 1) % size)];
                out[k] = v.tone.processSample (s0 + frac * (s1 - s0));

                v.writePos = (v.writePos + 1) % size;
            }

            left[i] = dryGain * x + sideA * out[0] + sideB * out[1];
            right[i] = dryGain * x + sideA * out[1] + sideB * out[0];
        }
        for (int k = 0; k < 2; ++k)
            liveDelayMs[k].store ((baseDelay[k] * 0.001f * (float) sampleRate + voices[k].drift) * 1000.0f / (float) sampleRate,
                                  std::memory_order_relaxed);
    }

    // Current delay of the left / right double in ms (for the UI).
    std::atomic<float> liveDelayMs[2] { 0.0f, 0.0f };

private:
    struct Voice
    {
        std::vector<float> line;
        int writePos = 0, counter = 0;
        float drift = 0.0f, driftTarget = 0.0f;
        Biquad tone;
        uint32_t seed = 1;
    };

    // xorshift, -1..1
    static float random (uint32_t& s)
    {
        s ^= s << 13; s ^= s >> 17; s ^= s << 5;
        return (float) (s & 0xffffff) / (float) 0x7fffff - 1.0f;
    }

    double sampleRate = 48000.0;
    Voice voices[2];
};

// Bass simulator: takes the octave-down signal and turns it into a bass voice that sits under
// the guitar - low-passed, a bit of tube-like drive, steady level.
class BassVoice
{
public:
    void prepare (double sr)
    {
        sampleRate = sr;
        highPass.set (Biquad::Type::highPass, sr, 35.0, 0.707);
        lastTone = -1.0f;
        reset();
    }

    void reset()
    {
        highPass.reset();
        lowPass1.reset();
        lowPass2.reset();
        leveler.reset();
    }

    void process (float* data, int numSamples, float toneHz, float drive)
    {
        if (toneHz != lastTone)
        {
            lowPass1.set (Biquad::Type::lowPass, sampleRate, toneHz, 0.6);
            lowPass2.set (Biquad::Type::lowPass, sampleRate, toneHz * 1.4, 0.7);
            leveler.prepare (sampleRate);
            leveler.setParameters (-24.0f, 4.0f, 5.0f, 120.0f, 10.0f);
            lastTone = toneHz;
        }

        const float pre = 1.0f + drive * 8.0f;
        const float post = 1.0f / std::tanh (pre);
        for (int i = 0; i < numSamples; ++i)
        {
            float x = lowPass1.processSample (highPass.processSample (data[i]));
            x = std::tanh (x * pre) * post * (1.0f - 0.5f * drive) + x * 0.5f * drive;
            data[i] = lowPass2.processSample (x);
        }
        leveler.process (data, numSamples);
    }

private:
    double sampleRate = 48000.0;
    float lastTone = -1.0f;
    Biquad highPass, lowPass1, lowPass2;
    Compressor leveler;
};

} // namespace ampstack
