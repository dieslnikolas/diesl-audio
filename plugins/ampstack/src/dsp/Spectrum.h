#pragma once

#include <juce_dsp/juce_dsp.h>

#include <array>
#include <cmath>

namespace ampstack
{

// Spectrum for display: log-spaced points from 20 Hz to 20 kHz. Uses a Blackman-Harris window (side lobes
// ~92 dB down, so a strong low end does not leak into the highs and hide a high cut) and averages all FFT
// bins that fall into a point, so the high end is as steady as the low end.
template <int Points>
class SpectrumAnalyser
{
public:
    static constexpr int order = 12, size = 1 << order;
    static constexpr float floorDb = -110.0f;

    // samples: the latest `size` samples. out: dB per point, slope-corrected by tiltDbPerOctave around 1 kHz.
    void analyse (const float* samples, double sampleRate, std::array<float, Points>& out, float tiltDbPerOctave = 3.0f)
    {
        std::copy (samples, samples + size, data.begin());
        std::fill (data.begin() + size, data.end(), 0.0f);
        window.multiplyWithWindowingTable (data.data(), (size_t) size);
        fft.performFrequencyOnlyForwardTransform (data.data());

        const double binHz = sampleRate / size;
        for (int i = 0; i < Points; ++i)
        {
            const double f0 = 20.0 * std::pow (1000.0, (double) i / Points);
            const double f1 = 20.0 * std::pow (1000.0, (double) (i + 1) / Points);
            const int b0 = juce::jlimit (1, size / 2 - 1, (int) std::floor (f0 / binHz));
            const int b1 = juce::jlimit (b0, size / 2 - 1, (int) std::ceil (f1 / binHz));
            double power = 0.0;
            for (int b = b0; b <= b1; ++b)
                power += (double) data[(size_t) b] * data[(size_t) b];
            power /= (b1 - b0 + 1);
            const float mag = (float) std::sqrt (power) / (float) (size / 4);
            const double fc = std::sqrt (f0 * f1);
            out[(size_t) i] = juce::Decibels::gainToDecibels (mag, floorDb) + tiltDbPerOctave * (float) std::log2 (fc / 1000.0);
        }
    }

private:
    juce::dsp::FFT fft { order };
    juce::dsp::WindowingFunction<float> window { (size_t) size, juce::dsp::WindowingFunction<float>::blackmanHarris, false };
    std::array<float, size * 2> data {};
};

} // namespace ampstack
