#pragma once

#include "shared/core/Biquad.h"
#include "shared/modules/tape/TapeDsp.h"

#include <juce_core/juce_core.h>

#include <array>
#include <cmath>

namespace diesl::drums
{

// Dust: the lo-fi treatment on one knob, after the kit and before the kit bus. Turning it up lowers the sample rate
// (to about 11 kHz) and the bit depth (to 8 bits), drives a soft tape saturation, closes a low-pass (to 4.5 kHz) and
// adds vinyl crackle and a little hiss: dusty, crushed, like a sampled record. 0 leaves the sound untouched.
// Real-time safe.
class Dust
{
public:
    void prepare (double sampleRate)
    {
        rate = sampleRate;
        reset();
    }
    void reset()
    {
        for (auto& f : lowPass)
            f.reset();
        for (auto& f : antiAlias)
            f.reset();
        held[0] = held[1] = 0.0f;
        phase = 1.0;
        click = 0.0f;
        amount = 0.0f;
    }

    void process (float* left, float* right, int n, float target)
    {
        // Smoothed per block: a turn of the knob does not step.
        amount += 0.5f * (target - amount);
        if (target < 1.0e-3f && amount < 1.0e-3f)
        {
            amount = 0.0f;
            return;
        }
        const float a = juce::jlimit (0.0f, 1.0f, amount);
        const double holdStep = std::pow (11025.0 / rate, (double) a); // the new rate as a share of the host's
        const float levels = std::pow (2.0f, 15.0f - 8.0f * a);         // 16 bits down to 8
        const float drive = juce::Decibels::decibelsToGain (6.0f * a);
        const double cutoff = std::min (0.45 * rate, 18000.0 * std::pow (0.25, (double) a));
        for (auto& f : lowPass)
            f.set (Biquad::Type::lowPass, rate, cutoff, 0.707);
        for (auto& f : antiAlias)
            f.set (Biquad::Type::lowPass, rate, cutoff, 0.707);
        const float crackleChance = a * 7.0f / (float) rate, crackleSize = 0.05f * a, hiss = 0.0015f * a;

        float* ch[2] { left, right };
        for (int i = 0; i < n; ++i)
        {
            phase += holdStep;
            const bool sample = phase >= 1.0;
            if (sample)
                phase -= 1.0;
            if (rng.nextFloat() < crackleChance)
                click = crackleSize * (rng.nextFloat() * 2.0f - 1.0f);
            const float noise = click + hiss * (rng.nextFloat() * 2.0f - 1.0f);
            click *= 0.55f;
            for (int c = 0; c < 2; ++c)
            {
                // The low-pass before the lower rate too, so the highs do not fold down into whistles.
                const float in = antiAlias[c].processSample (ch[c][i]);
                if (sample)
                    held[c] = std::round (in * levels) / levels;
                const float x = tapeSaturate (held[c], drive, 0.0f) + noise;
                ch[c][i] = lowPass[c].processSample (x);
            }
        }
    }

private:
    double rate = 48000.0, phase = 1.0;
    float held[2] {}, click = 0.0f, amount = 0.0f;
    Biquad lowPass[2], antiAlias[2];
    juce::Random rng { 1979 };
};

// Swing and humanise for the incoming notes. Swing moves the off-beat 16ths later (100 %: by half a 16th, the
// MPC's hardest; about 67 % is the triplet shuffle); it needs the host's position. Humanise delays every note by
// up to 15 ms and changes its velocity by up to 15 %, at random: a straight pattern sounds played, laid back.
// Notes can only be delayed (the plugin cannot play into the past), so they wait in a small queue.
class Groove
{
public:
    struct Note
    {
        int note = 0;
        float velocity = 0.0f;
        int wait = 0; // samples from the start of the next process() call
    };
    static constexpr int maxPending = 128;

    // How many samples a note at ppq (quarter notes; negative: unknown) waits, and its velocity after humanise.
    int delayFor (double ppq, double bpm, double rate, float swing, float humanize, float& velocity)
    {
        double wait = 0.0;
        if (ppq >= 0.0 && bpm > 0.0 && swing > 0.0f)
        {
            const double sixteenths = ppq * 4.0;
            const double nearest = std::round (sixteenths);
            const bool offBeat = ((long long) nearest) % 2 != 0;
            if (offBeat && std::abs (sixteenths - nearest) < 0.25)
                wait += swing * 0.5 * (60.0 / bpm / 4.0) * rate;
        }
        if (humanize > 0.0f)
        {
            wait += humanize * 0.015 * rate * rng.nextDouble();
            velocity = juce::jlimit (0.05f, 1.0f, velocity * (1.0f + 0.15f * humanize * (rng.nextFloat() * 2.0f - 1.0f)));
        }
        return (int) std::lround (wait);
    }

    void push (int note, float velocity, int wait)
    {
        if (count < maxPending)
            pending[(size_t) count++] = { note, velocity, wait };
    }
    // The earliest waiting note's time within n samples, or n.
    int nextDue (int n) const
    {
        int due = n;
        for (int i = 0; i < count; ++i)
            due = std::min (due, std::max (0, pending[(size_t) i].wait));
        return due;
    }
    // Calls play (note, velocity) for every note due at or before 'at', and removes them.
    template <typename Play>
    void fire (int at, Play&& play)
    {
        for (int i = 0; i < count;)
            if (pending[(size_t) i].wait <= at)
            {
                play (pending[(size_t) i].note, pending[(size_t) i].velocity);
                pending[(size_t) i] = pending[(size_t) --count];
            }
            else
                ++i;
    }
    void advance (int n)
    {
        for (int i = 0; i < count; ++i)
            pending[(size_t) i].wait -= n;
    }
    void clear() { count = 0; }
    int size() const { return count; }

private:
    std::array<Note, maxPending> pending {};
    int count = 0;
    juce::Random rng { 808 };
};

} // namespace diesl::drums
