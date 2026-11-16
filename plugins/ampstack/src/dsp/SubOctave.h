#pragma once

#include <cmath>
#include <numbers>

#include "Dynamics.h"
#include "shared/core/Biquad.h"

namespace ampstack
{

// Clean monophonic octave down, in the spirit of analog octave pedals but with a sine instead of a
// square: the fundamental is isolated with low-pass filters, every rising zero crossing (with
// hysteresis) marks one period, and an oscillator at half that rate is phase-locked to every second
// crossing. Its level follows the played note. Single notes and riffs come out as a smooth bass;
// chords follow the lowest strong note. Delay: about one period of the played note.
class SubOctave
{
public:
    void prepare (double sr)
    {
        sampleRate = sr;
        for (auto& f : lowPass)
            f.set (Biquad::Type::lowPass, sr, 320.0, 0.6);
        highPass.set (Biquad::Type::highPass, sr, 45.0, 0.7);
        envAttack = timeCoeff (2.0f, sr);
        envRelease = timeCoeff (50.0f, sr);
        ampGlide = timeCoeff (4.0f, sr);
        minPeriod = (float) (sr / 700.0);
        maxPeriod = (float) (sr / 35.0);
        reset();
    }

    void reset()
    {
        for (auto& f : lowPass)
            f.reset();
        highPass.reset();
        env = amp = 0.0f;
        levelFix = 1.0f;
        positive = false;
        sinceCrossing = 0.0f;
        period = 0.0f;
        phase = 0.0;
        toggle = false;
    }

    // Writes the sub octave (same level as the played fundamental) into out.
    void process (const float* in, float* out, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            float x = highPass.processSample (in[i]);
            for (auto& f : lowPass)
                x = f.processSample (x);

            const float level = std::abs (x);
            env = level > env ? level + envAttack * (env - level) : level + envRelease * (env - level);

            // Schmitt trigger: a rising crossing needs to come from clearly below zero.
            const float hysteresis = 0.3f * env;
            sinceCrossing += 1.0f;
            if (! positive && x > hysteresis)
            {
                positive = true;
                if (sinceCrossing >= minPeriod && sinceCrossing <= maxPeriod)
                {
                    // A new note (period off by more than ~6 %) is taken as is; small drifts are smoothed.
                    period = (period == 0.0f || std::abs (sinceCrossing - period) > 0.06f * period)
                                 ? sinceCrossing
                                 : period + 0.5f * (sinceCrossing - period);
                    toggle = ! toggle;
                    // The low-pass filters also dim the fundamental; undo that for this note.
                    const double f = sampleRate / period;
                    double db = highPass.magnitudeDb (f, sampleRate);
                    for (auto& lp : lowPass)
                        db += lp.magnitudeDb (f, sampleRate);
                    levelFix = (float) std::min (4.0, std::pow (10.0, -db / 20.0));
                    // Pull the oscillator towards 0 or pi on alternate crossings: half the frequency.
                    const double target = toggle ? 0.0 : std::numbers::pi;
                    double err = std::remainder (target - phase, 2.0 * std::numbers::pi);
                    phase += 0.6 * err;
                }
                sinceCrossing = 0.0f;
            }
            else if (positive && x < -hysteresis)
                positive = false;

            const bool tracking = period > 0.0f && sinceCrossing < maxPeriod * 1.5f && env > 1.0e-4f;
            if (tracking)
                phase += std::numbers::pi / period;
            if (phase > 2.0 * std::numbers::pi)
                phase -= 2.0 * std::numbers::pi;

            const float target = tracking ? env * levelFix * 1.15f : 0.0f; // env ~ peak level of the fundamental
            amp = target + ampGlide * (amp - target);
            const auto ph = (float) phase;
            out[i] = amp * (std::sin (ph) + 0.18f * std::sin (2.0f * ph));
        }
    }

private:
    double sampleRate = 48000.0;
    Biquad lowPass[2], highPass;
    float levelFix = 1.0f;
    float env = 0.0f, amp = 0.0f, envAttack = 0.0f, envRelease = 0.0f, ampGlide = 0.0f;
    float sinceCrossing = 0.0f, period = 0.0f, minPeriod = 0.0f, maxPeriod = 0.0f;
    bool positive = false, toggle = false;
    double phase = 0.0;
};

} // namespace ampstack
