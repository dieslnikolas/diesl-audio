#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

namespace diesl
{

// YIN pitch detection (de Cheveigné & Kawahara, 2002) for the tuner, Tune and Vocoder. Covers 40 Hz (drop
// tunings, bass) to 1.3 kHz. Allocates only up to the largest lag it has seen: call reserve() first to use it
// on the audio thread.
class PitchDetector
{
public:
    void reserve (int maxLag)
    {
        diff.reserve ((size_t) maxLag + 1);
        cmnd.reserve ((size_t) maxLag + 1);
    }

    // Returns the fundamental in Hz, or 0 when there is no clear pitch.
    double detect (const float* x, int n, double sampleRate)
    {
        const int maxLag = std::min (n / 2, (int) (sampleRate / 40.0));
        const int minLag = (int) (sampleRate / 1300.0);
        const int window = n - maxLag;
        if (maxLag <= minLag + 2 || window < maxLag)
            return 0.0;

        double energy = 0.0;
        for (int i = 0; i < n; ++i)
            energy += (double) x[i] * x[i];
        if (energy / n < 1.0e-7) // about -70 dBFS: nothing is playing
            return 0.0;

        diff.assign ((size_t) maxLag + 1, 0.0f);
        for (int lag = 1; lag <= maxLag; ++lag)
        {
            double s = 0.0;
            for (int i = 0; i < window; ++i)
            {
                const double d = (double) x[i] - x[i + lag];
                s += d * d;
            }
            diff[(size_t) lag] = (float) s;
        }

        // Cumulative mean normalised difference; the first dip under the threshold is the period.
        cmnd.assign ((size_t) maxLag + 1, 1.0f);
        double running = 0.0;
        for (int lag = 1; lag <= maxLag; ++lag)
        {
            running += diff[(size_t) lag];
            cmnd[(size_t) lag] = running > 0.0 ? (float) (diff[(size_t) lag] * lag / running) : 1.0f;
        }

        int best = -1;
        for (int lag = minLag; lag < maxLag; ++lag)
        {
            if (cmnd[(size_t) lag] < threshold)
            {
                while (lag + 1 < maxLag && cmnd[(size_t) lag + 1] < cmnd[(size_t) lag])
                    ++lag;
                best = lag;
                break;
            }
        }
        if (best < 0)
            return 0.0;

        // Parabolic interpolation around the dip for sub-sample precision.
        const double a = cmnd[(size_t) best - 1], b = cmnd[(size_t) best], c = cmnd[(size_t) best + 1];
        const double denom = a - 2.0 * b + c;
        const double shift = std::abs (denom) > 1.0e-12 ? 0.5 * (a - c) / denom : 0.0;
        return sampleRate / (best + shift);
    }

    struct Note
    {
        int midi = -1;
        double cents = 0.0;
    };

    static Note noteFor (double hz, double a4 = 440.0)
    {
        if (hz <= 0.0)
            return {};
        const double exact = 69.0 + 12.0 * std::log2 (hz / a4);
        const int midi = (int) std::lround (exact);
        return { midi, (exact - midi) * 100.0 };
    }

    static const char* noteName (int midi)
    {
        static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        return midi < 0 ? "-" : names[midi % 12];
    }

private:
    static constexpr float threshold = 0.12f;
    std::vector<float> diff, cmnd;
};

} // namespace diesl
