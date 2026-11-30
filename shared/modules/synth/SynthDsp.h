#pragma once

#include <juce_dsp/juce_dsp.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace diesl::synth
{

constexpr float twoPi = 6.283185307f;

// --- Oscillators ----------------------------------------------------------------------------------

enum class Wave { saw, square, triangle, sine, table };

// PolyBLEP: the residual that turns a naive step into a band-limited one (t: phase 0..1, dt: phase step).
inline float polyBlep (float t, float dt)
{
    if (t < dt)
    {
        t /= dt;
        return t + t - t * t - 1.0f;
    }
    if (t > 1.0f - dt)
    {
        t = (t - 1.0f) / dt;
        return t * t + t + t + 1.0f;
    }
    return 0.0f;
}

// Shape on the saw, triangle and sine: phase distortion (the Casio CZ trick). The first half of the cycle runs
// faster, so the wave leans over and gets brighter; 0 leaves it alone. Corners only, no new steps.
inline float bendPhase (float p, float shape)
{
    const float d = 0.5f - 0.45f * shape;
    return p < d ? p * 0.5f / d : 0.5f + (p - d) * 0.5f / (1.0f - d);
}

// One sample of the basic waves; shape is the pulse width on the square (0: 50 %, 1: 5 %), the bend on the others.
inline float basicWave (Wave wave, float p, float dt, float shape)
{
    switch (wave)
    {
        case Wave::saw:
            return 2.0f * bendPhase (p, shape) - 1.0f - polyBlep (p, dt);
        case Wave::square:
        {
            const float width = 0.5f - 0.45f * shape;
            float q = p - width;
            if (q < 0.0f)
                q += 1.0f;
            return (p < width ? 1.0f : -1.0f) + polyBlep (p, dt) - polyBlep (q, dt);
        }
        case Wave::triangle:
        {
            const float b = bendPhase (p, shape);
            return 1.0f - 4.0f * std::abs (b - 0.5f);
        }
        case Wave::sine:
        case Wave::table:
            break;
    }
    return std::sin (twoPi * bendPhase (p, shape));
}

// --- Wavetable-lite -------------------------------------------------------------------------------

// A few single-cycle tables, each a row of frames the Shape knob moves through (crossfading neighbours). Every
// frame is stored once per octave with only the harmonics that fit under Nyquist there (a mipmap), so high notes
// do not alias. Built once, on first use, off the audio thread; about 3 MB.
class Wavetables
{
public:
    static constexpr int size = 2048, frames = 8, levels = 11;
    static const juce::StringArray& names()
    {
        static const juce::StringArray n { "Analog", "Vowel", "Sweep", "Organ" };
        return n;
    }
    static int count() { return names().size(); }

    static const Wavetables& get()
    {
        static const Wavetables tables;
        return tables;
    }

    // The mipmap level for a phase step: the one with the most harmonics that stay under Nyquist.
    static int levelFor (float dt)
    {
        // Level k holds 1024 >> k harmonics; harmonic h sits at h * dt of the sample rate.
        const float h = 1024.0f * dt * 2.0f;
        const int k = h <= 1.0f ? 0 : (int) std::ceil (std::log2 (h));
        return juce::jlimit (0, levels - 1, k);
    }

    // One sample: table, position 0..1 through its frames, phase 0..1, mipmap level.
    float sample (int table, float position, float p, int level) const
    {
        const float f = juce::jlimit (0.0f, 1.0f, position) * (float) (frames - 1);
        const int f0 = std::min ((int) f, frames - 2);
        const float ff = f - (float) f0;
        const float x = p * (float) size;
        const int i = std::min ((int) x, size - 1);
        const float xf = x - (float) i;
        auto read = [&] (int frame) {
            const float* t = data.data() + offset (table, frame, level);
            return t[i] + xf * (t[i + 1] - t[i]);
        };
        const float a = read (f0), b = read (f0 + 1);
        return a + ff * (b - a);
    }

private:
    Wavetables()
    {
        data.assign ((size_t) count() * frames * levels * (size + 1), 0.0f);
        juce::dsp::FFT fft (11);
        std::vector<float> buffer ((size_t) size * 2);
        std::array<float, 1024> amps {};
        for (int table = 0; table < count(); ++table)
            for (int frame = 0; frame < frames; ++frame)
            {
                spectrum (table, (float) frame / (float) (frames - 1), amps);
                float norm = 0.0f;
                for (int level = 0; level < levels; ++level)
                {
                    const int harmonics = 1024 >> level;
                    std::fill (buffer.begin(), buffer.end(), 0.0f);
                    for (int h = 1; h < std::min (harmonics, 1024); ++h)
                        buffer[(size_t) (2 * h + 1)] = -amps[(size_t) h]; // sine phase
                    fft.performRealOnlyInverseTransform (buffer.data());
                    if (level == 0)
                    {
                        for (int i = 0; i < size; ++i)
                            norm = std::max (norm, std::abs (buffer[(size_t) i]));
                        norm = norm > 0.0f ? 1.0f / norm : 1.0f;
                    }
                    float* t = data.data() + offset (table, frame, level);
                    for (int i = 0; i < size; ++i)
                        t[i] = buffer[(size_t) i] * norm;
                    t[size] = t[0];
                }
            }
    }

    static size_t offset (int table, int frame, int level) { return (size_t) (((table * frames) + frame) * levels + level) * (size + 1); }

    // The harmonic amplitudes of a table at position t (0..1).
    static void spectrum (int table, float t, std::array<float, 1024>& a)
    {
        a.fill (0.0f);
        for (int h = 1; h < 1024; ++h)
        {
            const float n = (float) h;
            switch (table)
            {
                case 0: // Analog: sine, triangle, saw, square
                {
                    const bool odd = h % 2 == 1;
                    const float sine = h == 1 ? 1.0f : 0.0f;
                    const float tri = odd ? ((h / 2) % 2 == 0 ? 1.0f : -1.0f) / (n * n) : 0.0f;
                    const float saw = 1.0f / n, square = odd ? 1.0f / n : 0.0f;
                    const float s = t * 3.0f;
                    a[(size_t) h] = s < 1.0f ? sine + s * (tri - sine)
                                  : s < 2.0f ? tri + (s - 1.0f) * (saw - tri)
                                             : saw + (s - 2.0f) * (square - saw);
                    break;
                }
                case 1: // Vowel: a saw through two formants that walk from "oo" over "ah" to "ee" (at about 110 Hz)
                {
                    static constexpr float f1[] { 300.0f, 700.0f, 400.0f, 270.0f }, f2[] { 870.0f, 1220.0f, 2000.0f, 2300.0f };
                    const float s = t * 3.0f;
                    const int k = std::min ((int) s, 2);
                    const float u = s - (float) k;
                    const float hz = 110.0f * n;
                    const float a1 = f1[k] + u * (f1[k + 1] - f1[k]), a2 = f2[k] + u * (f2[k + 1] - f2[k]);
                    auto peak = [hz] (float f, float w) { return std::exp (-0.5f * std::pow ((hz - f) / w, 2.0f)); };
                    a[(size_t) h] = (0.15f + peak (a1, 90.0f) + 0.6f * peak (a2, 140.0f)) / n;
                    break;
                }
                case 2: // Sweep: a resonant peak moving up the harmonics, like a filter sweep or hard sync
                {
                    const float centre = 1.0f + t * 40.0f;
                    a[(size_t) h] = 0.6f / n + std::exp (-0.5f * std::pow ((n - centre) / (1.0f + 0.15f * centre), 2.0f)) * 0.5f;
                    break;
                }
                default: // Organ: drawbars pulled out one by one (16', 8', 4', 2 2/3', 2', 1 3/5', 1')
                {
                    static constexpr int bars[] { 1, 2, 3, 4, 6, 8, 5, 10 };
                    for (int b = 0; b < 8; ++b)
                        if (h == bars[b])
                            a[(size_t) h] = juce::jlimit (0.0f, 1.0f, t * 7.0f - (float) b + 1.0f) * (b == 0 ? 1.0f : 0.7f);
                    break;
                }
            }
        }
    }

    std::vector<float> data;
};

// --- Filter ---------------------------------------------------------------------------------------

enum class FilterType { lowPass, highPass, bandPass };

// State-variable filter (Zavalishin's TPT / Simper's form): 12 dB, stays stable when the cutoff jumps.
struct Svf
{
    float g = 0.0f, k = 2.0f, a1 = 0.0f, a2 = 0.0f, a3 = 0.0f;
    float ic1 = 0.0f, ic2 = 0.0f;

    void set (float cutoff, float resonance, float sampleRate)
    {
        g = std::tan (juce::MathConstants<float>::pi * juce::jlimit (10.0f, 0.48f * sampleRate, cutoff) / sampleRate);
        k = 2.0f - 1.96f * resonance; // resonance 1: almost self-oscillating
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }

    float process (float x, FilterType type)
    {
        const float v3 = x - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        switch (type)
        {
            case FilterType::highPass: return x - k * v1 - v2;
            case FilterType::bandPass: return v1 * k;
            case FilterType::lowPass: break;
        }
        return v2;
    }

    void reset() { ic1 = ic2 = 0.0f; }
};

// --- Envelope -------------------------------------------------------------------------------------

// ADSR: a linear attack from wherever it is (a stolen or retriggered voice does not jump), exponential decay and
// release. The release aims a little below zero so it ends at the release time, then the voice is idle.
struct Adsr
{
    enum class Stage { idle, attack, decay, sustain, release };
    Stage stage = Stage::idle;
    float level = 0.0f;

    void setTimes (float attackMs, float decayMs, float sustain, float releaseMs, float sampleRate)
    {
        attackStep = 1000.0f / (std::max (1.0f, attackMs) * sampleRate);
        decayCoeff = 1.0f - std::exp (-5.0f * 1000.0f / (std::max (1.0f, decayMs) * sampleRate));
        sustainLevel = sustain;
        releaseCoeff = 1.0f - std::exp (-6.9f * 1000.0f / (std::max (3.0f, releaseMs) * sampleRate));
    }

    void noteOn() { stage = Stage::attack; }
    void noteOff()
    {
        if (stage != Stage::idle)
            stage = Stage::release;
    }
    void reset()
    {
        stage = Stage::idle;
        level = 0.0f;
    }
    bool isActive() const { return stage != Stage::idle; }

    float next()
    {
        switch (stage)
        {
            case Stage::attack:
                level += attackStep;
                if (level >= 1.0f)
                {
                    level = 1.0f;
                    stage = Stage::decay;
                }
                break;
            case Stage::decay:
                level += decayCoeff * (sustainLevel - level);
                if (std::abs (level - sustainLevel) < 1.0e-4f)
                {
                    level = sustainLevel;
                    stage = Stage::sustain;
                }
                break;
            case Stage::sustain:
                level += decayCoeff * (sustainLevel - level); // follows the Sustain knob smoothly
                break;
            case Stage::release:
                level += releaseCoeff * (-0.001f - level);
                if (level <= 0.0f)
                    reset();
                break;
            case Stage::idle:
                break;
        }
        return level;
    }

private:
    float attackStep = 0.01f, decayCoeff = 0.01f, sustainLevel = 1.0f, releaseCoeff = 0.01f;
};

// Small fast noise (xorshift), -1..1.
struct Noise
{
    uint32_t state = 0x9e3779b9u;
    float next()
    {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return (float) (int32_t) state * (1.0f / 2147483648.0f);
    }
};

} // namespace diesl::synth
