#pragma once

#include <algorithm>
#include <cmath>

namespace diesl
{

inline float dbToGain (float db) { return std::pow (10.0f, db * 0.05f); }
inline float gainToDb (float g) { return 20.0f * std::log10 (std::max (g, 1.0e-9f)); }

// One-pole smoothing coefficient for a time constant in milliseconds.
inline float timeCoeff (float ms, double sampleRate)
{
    return std::exp (-1.0f / (std::max (ms, 0.01f) * 0.001f * (float) sampleRate));
}

} // namespace diesl
