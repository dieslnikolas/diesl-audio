#pragma once

#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>

namespace ampstack
{

// RBJ cookbook biquad, transposed direct form II.
class Biquad
{
public:
    enum class Type { lowPass, highPass, lowShelf, highShelf, peak };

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

// Post-cab EQ: high-pass, low shelf, two sweepable mids, high shelf, low-pass.
// Coefficients are recomputed only when a value changes, so a static EQ costs six biquads per sample.
class Equalizer
{
public:
    struct Settings
    {
        float lowCut = 70, low = 0, mid1Freq = 500, mid1 = 0, mid2Freq = 2000, mid2 = 0, high = 0, highCut = 12000;
        bool operator== (const Settings&) const = default;
    };

    void prepare (double sr)
    {
        sampleRate = sr;
        dirty = true;
        reset();
    }

    void reset()
    {
        for (auto& f : bands)
            f.reset();
    }

    void setSettings (const Settings& s)
    {
        if (! dirty && s == current)
            return;
        current = s;
        dirty = false;
        bands[0].set (Biquad::Type::highPass, sampleRate, s.lowCut, 0.707);
        bands[1].set (Biquad::Type::lowShelf, sampleRate, 100.0, 0.707, s.low);
        bands[2].set (Biquad::Type::peak, sampleRate, s.mid1Freq, 0.9, s.mid1);
        bands[3].set (Biquad::Type::peak, sampleRate, s.mid2Freq, 0.9, s.mid2);
        bands[4].set (Biquad::Type::highShelf, sampleRate, 5000.0, 0.707, s.high);
        bands[5].set (Biquad::Type::lowPass, sampleRate, s.highCut, 0.707);
    }

    void process (float* data, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            float x = data[i];
            for (auto& f : bands)
                x = f.processSample (x);
            data[i] = x;
        }
    }

    // Magnitude response in dB at a frequency, for the EQ curve in the UI.
    static float responseDb (const Settings& s, double sr, double freq)
    {
        Equalizer eq;
        eq.prepare (sr);
        eq.setSettings (s);
        double db = 0.0;
        for (auto& f : eq.bands)
            db += f.magnitudeDb (freq, sr);
        return (float) db;
    }

private:
    double sampleRate = 48000.0;
    Settings current;
    bool dirty = true;
    Biquad bands[6];
};

} // namespace ampstack
