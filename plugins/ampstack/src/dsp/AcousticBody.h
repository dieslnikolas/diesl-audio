#pragma once

#include <juce_audio_formats/juce_audio_formats.h>

#include <cmath>
#include <numbers>

namespace ampstack
{

// An electric guitar made to sound acoustic: impulse responses of a guitar body, built from its resonances
// (the air in the body around 100 Hz, the top and back plates, wood modes higher up) plus a short burst of
// "wood" noise, on top of the direct sound. Played through the Cab block with the amp off, then the EQ lifts the
// string sparkle an electric pickup does not have. Written into the library (Cabs/Diesl Acoustic Body) on start,
// so the Acoustic sim presets find them like any other IR.
struct AcousticBody
{
    struct Mode
    {
        float freq, decayMs, peakDb; // a resonance: how long it rings and how far it stands over the direct sound
    };
    struct Body
    {
        const char* fileName;
        Mode modes[10];
        float woodMs, woodGain, direct;
    };

    // Dreadnought: big body, deep air resonance, boomy low mids. Parlor: small, bright, boxy, less bass.
    static constexpr Body bodies[] {
        { "dreadnought body",
          { { 98, 140, 9 }, { 185, 110, 8 }, { 230, 80, 5 }, { 380, 60, 4 }, { 520, 45, 3 },
            { 800, 35, 2 }, { 1150, 28, 2 }, { 1900, 18, 1 }, { 2900, 12, 1 }, { 4300, 8, 0 } },
          30.0f, 0.03f, 1.0f },
        { "parlor body",
          { { 140, 80, 3 }, { 230, 80, 8 }, { 310, 60, 6 }, { 470, 50, 5 }, { 660, 40, 4 },
            { 980, 30, 3 }, { 1500, 22, 3 }, { 2300, 15, 2 }, { 3400, 10, 2 }, { 5200, 7, 1 } },
          22.0f, 0.03f, 1.0f },
    };

    static juce::AudioBuffer<float> make (const Body& body, double sr)
    {
        const int n = (int) (sr * 0.3);
        juce::AudioBuffer<float> ir (1, n);
        auto* d = ir.getWritePointer (0);
        juce::Random rng (2611);
        double lp = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const double t = i / sr;
            double v = 0.0;
            for (const auto& m : body.modes)
            {
                // A decaying sine of amplitude a peaks at about a * tau * rate / 2 over the direct impulse.
                const double tau = m.decayMs / 1000.0 / 6.9;
                const double a = std::pow (10.0, m.peakDb / 20.0) * 2.0 / (tau * sr);
                v += a * std::sin (2.0 * std::numbers::pi * m.freq * t) * std::exp (-t / tau);
            }
            // Wood: noise, softened above a few kHz, fading fast.
            const double noise = rng.nextFloat() * 2.0 - 1.0;
            lp += 0.35 * (noise - lp);
            v += body.woodGain * lp * std::exp (-6.9 * t * 1000.0 / body.woodMs);
            d[i] = (float) v;
        }
        d[0] += body.direct;
        // Fade the last 20 ms so the IR ends at silence.
        const int fade = (int) (sr * 0.02);
        for (int i = 0; i < fade; ++i)
            d[n - 1 - i] *= (float) i / (float) fade;
        // The Cab normalises every IR when it loads it; the presets set the level (Cab level, Output).
        return ir;
    }

    // Writes the bodies into folder (created if needed); a file that is there already is left alone.
    static void writeInto (const juce::File& folder, double sr = 48000.0)
    {
        if (! folder.createDirectory())
            return;
        for (const auto& body : bodies)
        {
            const auto file = folder.getChildFile (juce::String (body.fileName) + ".wav");
            if (file.existsAsFile())
                continue;
            const auto ir = make (body, sr);
            juce::WavAudioFormat wav;
            if (auto out = std::unique_ptr<juce::OutputStream> (file.createOutputStream()))
                if (auto writer = std::unique_ptr<juce::AudioFormatWriter> (
                        wav.createWriterFor (out.get(), sr, 1, 24, {}, 0)))
                {
                    out.release();
                    writer->writeFromAudioSampleBuffer (ir, 0, ir.getNumSamples());
                }
        }
    }
};

} // namespace ampstack
