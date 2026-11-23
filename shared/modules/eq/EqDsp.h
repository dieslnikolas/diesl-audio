#pragma once

#include "shared/core/Biquad.h"

namespace diesl
{

// Post-cab EQ: high-pass, low shelf, two sweepable mids, high shelf, low-pass.
// The cuts are 12 dB/oct, or 24 dB/oct (4th-order Butterworth, two biquads each) with steep on.
// Coefficients are recomputed only when a value changes, so a static EQ costs six biquads per sample (eight steep).
class Equalizer
{
public:
    struct Settings
    {
        float lowCut = 70, low = 0, mid1Freq = 500, mid1 = 0, mid2Freq = 2000, mid2 = 0, high = 0, highCut = 12000;
        bool steep = false;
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
        // Butterworth Qs: one stage 0.707, two stages 0.541 and 1.307.
        const double q1 = s.steep ? 0.5412 : 0.7071, q2 = 1.3066;
        bands[0].set (Biquad::Type::highPass, sampleRate, s.lowCut, q1);
        bands[1].set (Biquad::Type::highPass, sampleRate, s.lowCut, q2);
        bands[2].set (Biquad::Type::lowShelf, sampleRate, 100.0, 0.707, s.low);
        bands[3].set (Biquad::Type::peak, sampleRate, s.mid1Freq, 0.9, s.mid1);
        bands[4].set (Biquad::Type::peak, sampleRate, s.mid2Freq, 0.9, s.mid2);
        bands[5].set (Biquad::Type::highShelf, sampleRate, 5000.0, 0.707, s.high);
        bands[6].set (Biquad::Type::lowPass, sampleRate, s.highCut, q1);
        bands[7].set (Biquad::Type::lowPass, sampleRate, s.highCut, q2);
        if (! s.steep) // the second stages stay out of the chain; cleared so turning steep on starts from rest
        {
            bands[1].reset();
            bands[7].reset();
        }
    }

    // Stage 1 and 7 only run with steep on.
    bool runs (int band) const { return current.steep || (band != 1 && band != 7); }

    void process (float* data, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            float x = data[i];
            for (int b = 0; b < numBands; ++b)
                if (runs (b))
                    x = bands[b].processSample (x);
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
        for (int b = 0; b < numBands; ++b)
            if (eq.runs (b))
                db += eq.bands[b].magnitudeDb (freq, sr);
        return (float) db;
    }

private:
    double sampleRate = 48000.0;
    Settings current;
    bool dirty = true;
    static constexpr int numBands = 8;
    Biquad bands[numBands];
};

} // namespace diesl
