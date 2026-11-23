#pragma once

#include "shared/core/Biquad.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>
#include <vector>

namespace ampstack
{

// Moves the mic on the cabinet without a second IR (issue #29): a few filters after the convolution.
//
//   Mic        0 = the centre of the cone (brighter), 0.5 = as the IR was measured, 1 = the edge (darker):
//              a broad high shelf around 2.5 kHz, +-6 dB.
//   Distance   0 = as measured (close), 1 = backed off: up to 8 dB less proximity bass below about 250 Hz
//              and a floor reflection 2.2 ms late (up to 35 %), the small comb of a mic further away.
//   Resonance  the cabinet's low bump around 110 Hz, -6..+6 dB.
//
// At the neutral settings it does nothing at all (not even run), so presets without it sound as before.
class CabVoicing
{
public:
    struct Settings
    {
        float mic = 0.5f, distance = 0.0f, resonance = 0.0f;
        bool operator== (const Settings&) const = default;
        bool neutral() const { return std::abs (mic - 0.5f) < 1.0e-4f && distance < 1.0e-4f && std::abs (resonance) < 0.01f; }
    };

    static constexpr double reflectionMs = 2.2, reflectionMax = 0.35;

    void prepare (double sr)
    {
        rate = sr;
        delay.assign ((size_t) std::ceil (reflectionMs * sr / 1000.0) + 2, 0.0f);
        delaySamples = (int) std::lround (reflectionMs * sr / 1000.0);
        current = {};
        set (current);
        reset();
    }

    void reset()
    {
        for (auto& f : filters)
            f.reset();
        std::fill (delay.begin(), delay.end(), 0.0f);
        pos = 0;
        reflection = (float) (current.distance * reflectionMax);
    }

    void process (float* x, int n, const Settings& s)
    {
        if (! (s == current))
            set (s);
        const float target = (float) (s.distance * reflectionMax);
        const float step = (target - reflection) / (float) std::max (1, n);
        const int size = (int) delay.size();
        for (int i = 0; i < n; ++i)
        {
            const float in = x[i];
            delay[(size_t) pos] = in;
            int read = pos - delaySamples;
            if (read < 0)
                read += size;
            reflection += step;
            float y = in + reflection * delay[(size_t) read];
            pos = pos + 1 == size ? 0 : pos + 1;
            for (auto& f : filters)
                y = f.processSample (y);
            x[i] = y;
        }
        reflection = target;
    }

    // Magnitude in dB at a frequency, for the Cab page's curve.
    static float responseDb (const Settings& s, double sr, double freq)
    {
        CabVoicing v;
        v.rate = sr;
        v.set (s);
        double db = 0.0;
        for (auto& f : v.filters)
            db += f.magnitudeDb (freq, sr);
        const double w = 2.0 * std::numbers::pi * freq * std::lround (reflectionMs * sr / 1000.0) / sr;
        db += 20.0 * std::log10 (std::max (1.0e-9, std::abs (1.0 + s.distance * reflectionMax * std::polar (1.0, -w))));
        return (float) db;
    }

private:
    void set (const Settings& s)
    {
        current = s;
        filters[0].set (diesl::Biquad::Type::highShelf, rate, 2500.0, 0.6, (0.5 - s.mic) * 12.0);
        filters[1].set (diesl::Biquad::Type::lowShelf, rate, 250.0, 0.7, -8.0 * s.distance);
        filters[2].set (diesl::Biquad::Type::peak, rate, 110.0, 1.4, s.resonance);
    }

    double rate = 48000.0;
    Settings current;
    diesl::Biquad filters[3];
    std::vector<float> delay;
    int delaySamples = 0, pos = 0;
    float reflection = 0.0f;
};

} // namespace ampstack
