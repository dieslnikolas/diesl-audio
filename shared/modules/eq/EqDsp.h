#pragma once

#include "shared/core/Biquad.h"

namespace diesl
{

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

} // namespace diesl
