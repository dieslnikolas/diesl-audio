#pragma once

#include "shared/core/Biquad.h"
#include "shared/core/DspMath.h"

#include <array>
#include <atomic>
#include <cmath>
#include <numbers>

namespace diesl
{

// Diesl Space's DSP (#24, trackspacer-style): the key (the vocal on the sidechain) is split into bands; wherever it is
// loud right now, a bell on the main signal (the guitars) dips there, by as much as the key's level in that band asks
// for and at most Range x Amount. Where the key is quiet nothing moves, so the guitars keep their full sound between
// the phrases and around the voice.
class SpaceDsp
{
public:
    static constexpr int numBands = 24;
    static constexpr float lowestHz = 40.0f, highestHz = 16000.0f;
    // A band's key level from which it starts to cut, and how far above that the cut is complete (dBFS).
    static constexpr float floorDb = -60.0f, kneeDb = 30.0f;
    // And against the key's loudest band: within shapeFullDb of it a band cuts fully, shapeSpanDb below it not at all,
    // so the dip follows the source's own spectrum (and the band filters' leakage does not cut).
    static constexpr float shapeFullDb = 6.0f, shapeSpanDb = 30.0f;
    static constexpr int updateEvery = 32; // samples between bell updates

    struct Settings
    {
        float amount = 0.5f;   // 0..1
        float rangeDb = 9.0f;  // the deepest cut at full Amount
        float speedMs = 150.0f; // how fast a cut lets go again
        float lowHz = 40.0f, highHz = 16000.0f; // only bands inside dip
    };

    // Instead of a key signal: band levels another instance publishes (dBFS, `count` bands log-spaced from firstHz
    // to lastHz, centre to centre). Each of Space's bands reads the level at its frequency between them.
    struct ExternalBands
    {
        const float* db = nullptr;
        int count = 0;
        float firstHz = 20.0f, lastHz = 20000.0f;
    };

    static float bandHz (int band)
    {
        return lowestHz * std::pow (highestHz / lowestHz, (float) band / (float) (numBands - 1));
    }
    // The key's band filters are as wide as the spacing of the bands (about 0.38 octaves); the bells half as wide
    // again, so neighbours join into one smooth dip.
    static double qFor (double octaves) { return std::sqrt (std::pow (2.0, octaves)) / (std::pow (2.0, octaves) - 1.0); }
    static double spacing() { return std::log2 ((double) highestHz / lowestHz) / (numBands - 1); }
    static double bandQ() { return qFor (spacing()); }
    static double bellQ() { return qFor (1.5 * spacing()); }

    void prepare (double sampleRate)
    {
        rate = sampleRate;
        for (int b = 0; b < numBands; ++b)
        {
            const double w0 = 2.0 * std::numbers::pi * std::min ((double) bandHz (b), sampleRate * 0.45) / sampleRate;
            cosW[b] = (float) std::cos (w0);
            alpha[b] = (float) (std::sin (w0) / (2.0 * bellQ()));
            keyFilter[b].set (Biquad::Type::bandPass, sampleRate, bandHz (b), bandQ());
        }
        // Neighbouring bells add up: scale each so that all bands at once cut by what they are asked for.
        std::array<Biquad, numBands> probe;
        for (int b = 0; b < numBands; ++b)
            probe[(size_t) b].set (Biquad::Type::peak, sampleRate, bandHz (b), bellQ(), -6.0);
        double total = 0.0;
        for (auto& f : probe)
            total += f.magnitudeDb (bandHz (numBands / 2), sampleRate);
        overlap = (float) (-6.0 / total);
        reset();
    }

    void reset()
    {
        for (int b = 0; b < numBands; ++b)
        {
            keyFilter[b].reset();
            env[b] = 0.0f;
            cutDb[b] = 0.0f;
            active[b] = false;
            setBell (b, 0.0f);
            shownCut[b].store (0.0f, std::memory_order_relaxed);
            shownKey[b].store (-100.0f, std::memory_order_relaxed);
        }
        for (auto& ch : state)
            for (auto& s : ch)
                s = {};
        countdown = 0;
    }

    // Processes the main channels in place; key may be null (no source: every cut lets go). With ext the key is not
    // read: the band levels follow ext's levels instead.
    void process (float* const* channels, int numChannels, int n, const float* const* key, int keyChannels, const Settings& s,
                  const ExternalBands* ext = nullptr)
    {
        if (ext != nullptr && (ext->db == nullptr || ext->count < 2))
            ext = nullptr;
        numChannels = std::min (numChannels, 2);
        const float attack = timeCoeff (std::max (2.0f, s.speedMs / 20.0f), rate), release = timeCoeff (s.speedMs, rate);
        const float maxCut = s.amount * s.rangeDb;
        for (int start = 0; start < n;)
        {
            if (countdown <= 0)
            {
                updateBells (s, maxCut);
                countdown = updateEvery;
            }
            const int len = std::min (countdown, n - start);
            // The source's band levels from another instance, followed with the same attack and release.
            if (ext != nullptr)
            {
                const float spanOct = std::log2 (ext->lastHz / ext->firstHz);
                for (int b = 0; b < numBands; ++b)
                {
                    const float pos = std::clamp (std::log2 (bandHz (b) / ext->firstHz) / spanOct * (float) (ext->count - 1), 0.0f,
                                                  (float) (ext->count - 1));
                    const int i0 = std::min ((int) pos, ext->count - 2);
                    const float frac = pos - (float) i0;
                    const float level = dbToGain (ext->db[i0] + frac * (ext->db[i0 + 1] - ext->db[i0]));
                    env[b] = level + std::pow (level > env[b] ? attack : release, (float) len) * (env[b] - level);
                }
            }
            // Or the key's band levels (peak followers).
            else
            {
                for (int i = start; i < start + len; ++i)
                {
                    float x = 0.0f;
                    for (int c = 0; c < keyChannels; ++c)
                        x += key[c][i];
                    if (keyChannels > 1)
                        x /= (float) keyChannels;
                    for (int b = 0; b < numBands; ++b)
                    {
                        const float level = std::abs (keyFilter[b].processSample (x));
                        env[b] = level + (level > env[b] ? attack : release) * (env[b] - level);
                    }
                }
            }
            // The main signal through the active bells only.
            for (int b = 0; b < numBands; ++b)
            {
                if (! active[b])
                    continue;
                for (int c = 0; c < numChannels; ++c)
                {
                    auto& z = state[(size_t) c][(size_t) b];
                    const auto& k = coeffs[b];
                    float* d = channels[c] + start;
                    for (int i = 0; i < len; ++i)
                    {
                        const float x = d[i];
                        const float y = k.b0 * x + z.z1;
                        z.z1 = k.b1 * x - k.a1 * y + z.z2;
                        z.z2 = k.b2 * x - k.a2 * y;
                        d[i] = y;
                    }
                }
            }
            start += len;
            countdown -= len;
        }
        for (int b = 0; b < numBands; ++b)
        {
            shownCut[b].store (cutDb[b], std::memory_order_relaxed);
            shownKey[b].store (gainToDb (env[b]), std::memory_order_relaxed);
        }
    }

    // The cut a band asks for at a key level, with the key's loudest band at peakDb (dB, >= 0).
    static float cutFor (float keyDb, float peakDb, float maxCut)
    {
        const float level = std::clamp ((keyDb - floorDb) / kneeDb, 0.0f, 1.0f);
        const float shape = std::clamp ((keyDb - peakDb + shapeSpanDb) / (shapeSpanDb - shapeFullDb), 0.0f, 1.0f);
        return maxCut * level * shape;
    }

    // The bells' response in dB at a frequency, for cuts per band (the page draws the curve with it).
    static float responseDb (float hz, const float* cuts, double sampleRate, float overlapScale)
    {
        double total = 0.0;
        for (int b = 0; b < numBands; ++b)
            if (cuts[b] > 0.01f)
            {
                Biquad f;
                f.set (Biquad::Type::peak, sampleRate, bandHz (b), bellQ(), -cuts[b] * overlapScale);
                total += f.magnitudeDb (hz, sampleRate);
            }
        return (float) total;
    }

    float getOverlap() const { return overlap; }

    // For the page: each band's cut (dB, >= 0) and the key's level there (dBFS).
    std::array<std::atomic<float>, numBands> shownCut {}, shownKey {};

private:
    struct Coeffs { float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };
    struct State { float z1 = 0, z2 = 0; };

    void updateBells (const Settings& s, float maxCut)
    {
        float peakDb = -200.0f;
        for (int b = 0; b < numBands; ++b)
            peakDb = std::max (peakDb, gainToDb (env[b]));
        for (int b = 0; b < numBands; ++b)
        {
            const float hz = bandHz (b);
            const bool inside = hz >= s.lowHz && hz <= s.highHz;
            const float cut = inside ? cutFor (gainToDb (env[b]), peakDb, maxCut) : 0.0f;
            // A bell that just let go runs one more update at 0 dB, then rests (an exact pass-through) with a clean state.
            const bool wasActive = active[b];
            active[b] = cut > 0.01f || cutDb[b] > 0.01f;
            if (wasActive && ! active[b])
                for (auto& ch : state)
                    ch[(size_t) b] = {};
            cutDb[b] = cut;
            setBell (b, -cut * overlap);
        }
    }

    // RBJ peak with fixed frequency and width; only the gain moves.
    void setBell (int b, float gainDb)
    {
        const float A = std::pow (10.0f, gainDb / 40.0f);
        const float a0 = 1.0f + alpha[b] / A;
        coeffs[b] = { (1.0f + alpha[b] * A) / a0, -2.0f * cosW[b] / a0, (1.0f - alpha[b] * A) / a0, -2.0f * cosW[b] / a0,
                      (1.0f - alpha[b] / A) / a0 };
    }

    double rate = 48000.0;
    std::array<Biquad, numBands> keyFilter;
    float env[numBands] {}, cutDb[numBands] {}, cosW[numBands] {}, alpha[numBands] {};
    Coeffs coeffs[numBands];
    bool active[numBands] {};
    std::array<std::array<State, numBands>, 2> state {};
    float overlap = 1.0f;
    int countdown = 0;
};

} // namespace diesl
