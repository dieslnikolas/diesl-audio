#pragma once

#include <array>
#include <cmath>
#include <numbers>
#include <vector>

#include "Dynamics.h"
#include "Filters.h"

namespace ampstack
{

// Delay line with linear-interpolated fractional reads.
class DelayLine
{
public:
    void resize (int maxSamples)
    {
        buffer.assign ((size_t) maxSamples + 2, 0.0f);
        write = 0;
    }
    void clear() { std::fill (buffer.begin(), buffer.end(), 0.0f); }
    void push (float x)
    {
        buffer[(size_t) write] = x;
        if (++write == (int) buffer.size())
            write = 0;
    }
    // Sample written `delay` samples ago (delay >= 1).
    float read (float delay) const
    {
        float pos = (float) write - delay;
        const auto size = (float) buffer.size();
        if (pos < 0.0f)
            pos += size;
        const int i0 = (int) pos;
        const float frac = pos - (float) i0;
        const int i1 = i0 + 1 == (int) buffer.size() ? 0 : i0 + 1;
        return buffer[(size_t) i0] + frac * (buffer[(size_t) i1] - buffer[(size_t) i0]);
    }
    int capacity() const { return (int) buffer.size() - 2; }

private:
    std::vector<float> buffer;
    int write = 0;
};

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
    void process (float* left, float* right, int n, float timeMs, float feedback, float mix, float toneHz, bool pingPong)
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

            left[i] = dry * inL + mix * echoL;
            right[i] = dry * inR + mix * echoR;
        }
    }

private:
    double sampleRate = 48000.0;
    DelayLine lines[2];
    Biquad tone[2];
    float lastTone = -1.0f, smoothedDelay = -1.0f, lfoPhase = 0.0f;
};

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
            lengths[k] = (float) (lengthsMs[k] * 0.001 * sr);
            lines[k].resize ((int) lengths[k] + 64);
            lfoRate[k] = (float) (2.0 * std::numbers::pi * (0.31 + 0.13 * k) / sr);
            lfoPhase[k] = 0.7f * (float) k;
        }
        lastSize = lastTone = -1.0f;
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
    }

    // size 0..1 (decay ~0.4 s .. 8 s), predelayMs 0..150, toneHz damping cutoff, mix 0..1, width 0..1
    void process (float* left, float* right, int n, float size, float predelayMs, float toneHz, float mix, float width = 1.0f)
    {
        if (size != lastSize || toneHz != lastTone)
        {
            const double t60 = 0.4 * std::pow (20.0, (double) size);
            for (int k = 0; k < numLines; ++k)
                gain[k] = (float) std::pow (10.0, -3.0 * lengths[k] / (t60 * sampleRate));
            dampCoeff = (float) std::exp (-2.0 * std::numbers::pi * toneHz / sampleRate);
            lastSize = size;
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
            const float l = mid * wl + side * wr, r = mid * wr + side * wl;
            left[i] = dry * left[i] + wet * l;
            right[i] = dry * right[i] + wet * r;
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
    float dampCoeff = 0.5f, lastSize = -1.0f, lastTone = -1.0f;
};

} // namespace ampstack
