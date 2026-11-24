#pragma once

#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>

namespace diesl
{

// RBJ cookbook biquad, transposed direct form II.
class Biquad
{
public:
    enum class Type { lowPass, highPass, lowShelf, highShelf, peak, bandPass };

    void set (Type type, double sampleRate, double freq, double q, double gainDb = 0.0)
    {
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w0 = 2.0 * std::numbers::pi * std::clamp (freq, 10.0, sampleRate * 0.49) / sampleRate;
        const double cw = std::cos (w0), sw = std::sin (w0);
        const double alpha = sw / (2.0 * q);
        double b0 = 1, b1 = 0, b2 = 0, a0 = 1, a1 = 0, a2 = 0;

        switch (type)
        {
            case Type::lowPass:
                b0 = (1 - cw) / 2; b1 = 1 - cw; b2 = (1 - cw) / 2;
                a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha;
                break;
            case Type::highPass:
                b0 = (1 + cw) / 2; b1 = -(1 + cw); b2 = (1 + cw) / 2;
                a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha;
                break;
            case Type::bandPass: // constant 0 dB peak gain
                b0 = alpha; b1 = 0; b2 = -alpha;
                a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha;
                break;
            case Type::peak:
                b0 = 1 + alpha * A; b1 = -2 * cw; b2 = 1 - alpha * A;
                a0 = 1 + alpha / A; a1 = -2 * cw; a2 = 1 - alpha / A;
                break;
            case Type::lowShelf:
            {
                const double s = 2 * std::sqrt (A) * alpha;
                b0 = A * ((A + 1) - (A - 1) * cw + s);
                b1 = 2 * A * ((A - 1) - (A + 1) * cw);
                b2 = A * ((A + 1) - (A - 1) * cw - s);
                a0 = (A + 1) + (A - 1) * cw + s;
                a1 = -2 * ((A - 1) + (A + 1) * cw);
                a2 = (A + 1) + (A - 1) * cw - s;
                break;
            }
            case Type::highShelf:
            {
                const double s = 2 * std::sqrt (A) * alpha;
                b0 = A * ((A + 1) + (A - 1) * cw + s);
                b1 = -2 * A * ((A - 1) + (A + 1) * cw);
                b2 = A * ((A + 1) + (A - 1) * cw - s);
                a0 = (A + 1) - (A - 1) * cw + s;
                a1 = 2 * ((A - 1) - (A + 1) * cw);
                a2 = (A + 1) - (A - 1) * cw - s;
                break;
            }
        }

        cb0 = (float) (b0 / a0); cb1 = (float) (b1 / a0); cb2 = (float) (b2 / a0);
        ca1 = (float) (a1 / a0); ca2 = (float) (a2 / a0);
    }

    void reset() { z1 = z2 = 0.0f; }

    double magnitudeDb (double freq, double sampleRate) const
    {
        const auto z = std::polar (1.0, -2.0 * std::numbers::pi * freq / sampleRate);
        const double b0 = cb0, b1 = cb1, b2 = cb2, a1 = ca1, a2 = ca2;
        const auto h = (b0 + b1 * z + b2 * z * z) / (1.0 + a1 * z + a2 * z * z);
        return 20.0 * std::log10 (std::max (std::abs (h), 1.0e-9));
    }

    float processSample (float x)
    {
        const float y = cb0 * x + z1;
        z1 = cb1 * x - ca1 * y + z2;
        z2 = cb2 * x - ca2 * y;
        return y;
    }

    void process (float* data, int n)
    {
        for (int i = 0; i < n; ++i)
            data[i] = processSample (data[i]);
    }

private:
    float cb0 = 1, cb1 = 0, cb2 = 0, ca1 = 0, ca2 = 0;
    float z1 = 0, z2 = 0;
};

} // namespace diesl
