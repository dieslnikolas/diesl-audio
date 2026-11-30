#pragma once

#include "shared/core/Biquad.h"

#include <cmath>

namespace diesl
{

// The tone of Tape's Warmth: head bump around 100 Hz, body in the low mids and softer highs. One channel.
// Shared by Diesl Tape and the Drum Bus, so "warm" sounds the same in both.
struct TapeWarmthTone
{
    void set (double rate, float warmth)
    {
        bump.set (Biquad::Type::peak, rate, 100.0, 0.9, 4.5 * warmth);
        body.set (Biquad::Type::peak, rate, 280.0, 0.8, 1.5 * warmth);
        soft.set (Biquad::Type::highShelf, rate, 7000.0, 0.7, -3.0 * warmth);
    }
    void reset()
    {
        bump.reset();
        body.reset();
        soft.reset();
    }
    float processSample (float x) { return soft.processSample (body.processSample (bump.processSample (x))); }
    double magnitudeDb (double freq, double rate) const
    {
        return bump.magnitudeDb (freq, rate) + body.magnitudeDb (freq, rate) + soft.magnitudeDb (freq, rate);
    }

    Biquad bump, body, soft;
};

// Tape's saturation: soft, a little asymmetric (even harmonics), normalised so quiet sounds keep their level.
// g: the drive as a gain, asym: the even part (0.12 at full Warmth). The asymmetry adds DC; filter it after.
inline float tapeSaturate (float x, float g, float asym)
{
    const float xs = x + asym * x * x;
    return g > 1.0001f ? std::tanh (g * xs) / g : xs;
}

// How much Warmth pushes the tape (dB on top of Drive) and how asymmetric it gets.
inline float tapeWarmthDriveDb (float warmth) { return 3.0f * warmth; }
inline float tapeWarmthAsym (float warmth) { return 0.12f * warmth; }

} // namespace diesl
