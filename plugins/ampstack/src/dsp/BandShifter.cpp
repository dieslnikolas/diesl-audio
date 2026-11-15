#include "BandShifter.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <numbers>

namespace ampstack
{

namespace
{
    // atan for any argument: two range reductions keep the series argument below tan(pi/8), where
    // eight Taylor terms are accurate to about 1e-8 rad. Branch-free so the band loop vectorises.
    inline float fastAtan (float t)
    {
        const float a = std::abs (t);
        const bool huge = a > 2.41421356f;
        const bool big = a > 0.41421356f;
        const float z = huge ? -1.0f / a : (big ? (a - 1.0f) / (a + 1.0f) : a);
        const float base = huge ? 1.57079633f : (big ? 0.78539816f : 0.0f);
        const float z2 = z * z;
        const float p = z * (1.0f + z2 * (-1.0f / 3 + z2 * (1.0f / 5 + z2 * (-1.0f / 7 + z2 * (1.0f / 9
                      + z2 * (-1.0f / 11 + z2 * (1.0f / 13 + z2 * (-1.0f / 15))))))));
        return std::copysign (base + p, t);
    }
} // namespace

void BandShifter::prepare (double sampleRate, int numVoices, float minHz, float maxHz, int bandsPerOctave)
{
    voices = std::clamp (numVoices, 1, maxVoices);
    maxHz = std::min (maxHz, (float) sampleRate * 0.12f); // keeps the per-sample phase step small
    bands = std::clamp ((int) std::ceil (std::log2 (maxHz / minHz) * bandsPerOctave) + 1, 1, maxBands);

    // Bandwidth matched to the spacing so neighbouring bands overlap and the bank sums flat.
    const double spacing = std::pow (2.0, 1.0 / bandsPerOctave);
    for (int b = 0; b < bands; ++b)
    {
        const double fc = minHz * std::pow (spacing, b);
        const double bw = fc * (std::sqrt (spacing) - 1.0 / std::sqrt (spacing)) * 1.6;
        const double r = std::exp (-std::numbers::pi * bw / sampleRate);
        const double w = 2.0 * std::numbers::pi * fc / sampleRate;
        poleRe[b] = (float) (r * std::cos (w));
        poleIm[b] = (float) (r * std::sin (w));
        inGain[b] = (float) (1.0 - r); // unity gain at the centre for each one-pole stage
        centre[b + 1] = (float) w;
        radius[b + 1] = (float) r;
        slopeScale[b + 1] = (float) (1.0 / ((1.0 - r) * (1.0 - r)));
    }

    // A real sine puts half its amplitude into the analytic band.
    norm = 2.0f;
    reset();
}

void BandShifter::reset()
{
    for (auto* a : { s1Re, s1Im, s2Re, s2Im })
        std::fill (a, a + maxBands, 0.0f);
    for (int v = 0; v < maxVoices; ++v)
        for (int k = 0; k < 2; ++k)
        {
            std::fill (std::begin (phRe[v][k]), std::end (phRe[v][k]), 1.0f);
            std::fill (std::begin (phIm[v][k]), std::end (phIm[v][k]), 0.0f);
        }
}

void BandShifter::process (const float* input, float* const* outputs, int numSamples)
{
    const int nb = bands;
    // Per-band analysis of the current sample; index b + 1 holds band b, the ends stay zero.
    alignas (32) float amp[maxBands + 2] {}, magSq[maxBands + 2] {}, dTheta[maxBands + 2] {};
    alignas (32) float follow[maxBands + 2] {}; // -1 left neighbour, +1 right neighbour, 0 own phasor
    constexpr float sameFrequency = 0.03f;      // within ~half a semitone counts as the same partial
    constexpr float floorSq = 1.0e-12f;         // about -120 dBFS: below this a band is silent

    for (int i = 0; i < numSamples; ++i)
    {
        const float x = input[i];

        // Analysis: two complex one-pole stages per band, then the phase step since the last sample.
        for (int b = 0; b < nb; ++b)
        {
            const int j = b + 1;
            const float pr = poleRe[b], pi = poleIm[b], g = inGain[b];
            const float a1 = pr * s1Re[b] - pi * s1Im[b] + g * x;
            const float a2 = pr * s1Im[b] + pi * s1Re[b];
            const float yr = pr * s2Re[b] - pi * s2Im[b] + g * a1;
            const float yi = pr * s2Im[b] + pi * s2Re[b] + g * a2;

            // y * conj(previous y): its angle is the instantaneous frequency in radians per sample.
            const float dr = yr * s2Re[b] + yi * s2Im[b];
            const float di = yi * s2Re[b] - yr * s2Im[b];
            const float t = std::clamp (di / (std::abs (dr) + 1.0e-30f), -1.0e6f, 1.0e6f);
            const float dth = dr >= 0.0f ? fastAtan (t) : std::copysign (3.14159265f, di) - fastAtan (t);
            dTheta[j] = dth;

            s1Re[b] = a1; s1Im[b] = a2; s2Re[b] = yr; s2Im[b] = yi;
            const float m2 = yr * yr + yi * yi;
            magSq[j] = m2;

            // Undo the band's own slope: |H(w)|^-1 = (1 - 2r cos d + r^2) / (1 - r)^2 for d = w - centre.
            const float d = std::clamp (dth - centre[j], -1.5f, 1.5f);
            const float d2 = d * d;
            const float cosd = 1.0f + d2 * (-0.5f + d2 * (1.0f / 24 + d2 * (-1.0f / 720)));
            const float r = radius[j];
            const float inv = std::min ((1.0f - 2.0f * r * cosd + r * r) * slopeScale[j], 4.0f);
            amp[j] = std::sqrt (m2) * inv;
        }

        // Peaks and phase inheritance.
        for (int j = 1; j <= nb; ++j)
        {
            const float m = magSq[j], mL = magSq[j - 1], mR = magSq[j + 1];
            const float tol = sameFrequency * std::abs (dTheta[j]) + 1.0e-6f;
            const bool left = mL > m && mL >= mR && std::abs (dTheta[j - 1] - dTheta[j]) < tol;
            const bool right = ! left && mR > m && std::abs (dTheta[j + 1] - dTheta[j]) < tol;
            follow[j] = left ? -1.0f : (right ? 1.0f : 0.0f);
            // A peak is louder than both neighbours; only peaks are heard.
            amp[j] = (m >= mL && m > mR && m > floorSq) ? amp[j] : 0.0f;
        }

        // Synthesis per voice: each band's phasor advances by k times the band frequency.
        for (int v = 0; v < voices; ++v)
        {
            const float k = ratio[v];
            const float* __restrict srcRe = phRe[v][bufferIndex];
            const float* __restrict srcIm = phIm[v][bufferIndex];
            float* __restrict dstRe = phRe[v][bufferIndex ^ 1];
            float* __restrict dstIm = phIm[v][bufferIndex ^ 1];
            float sum = 0.0f;

            for (int j = 1; j <= nb; ++j)
            {
                const float phi = std::clamp (k * dTheta[j], -1.6f, 1.6f);
                const float p2 = phi * phi;
                const float c = 1.0f + p2 * (-0.5f + p2 * (1.0f / 24 + p2 * (-1.0f / 720 + p2 * (1.0f / 40320 + p2 * (-1.0f / 3628800)))));
                const float s = phi * (1.0f + p2 * (-1.0f / 6 + p2 * (1.0f / 120 + p2 * (-1.0f / 5040 + p2 * (1.0f / 362880)))));

                const float f = follow[j];
                const float qr = f < 0.0f ? srcRe[j - 1] : (f > 0.0f ? srcRe[j + 1] : srcRe[j]);
                const float qi = f < 0.0f ? srcIm[j - 1] : (f > 0.0f ? srcIm[j + 1] : srcIm[j]);
                float nr = qr * c - qi * s;
                float ni = qr * s + qi * c;
                const float fix = 1.5f - 0.5f * (nr * nr + ni * ni); // keep |phasor| = 1
                nr *= fix;
                ni *= fix;
                dstRe[j] = nr;
                dstIm[j] = ni;

                sum += amp[j] * nr;
            }

            if (outputs[v] != nullptr)
                outputs[v][i] = sum * norm;
        }

        bufferIndex ^= 1;
    }
}

} // namespace ampstack
