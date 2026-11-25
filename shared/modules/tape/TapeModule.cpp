#include "TapeModule.h"

#include "shared/core/DspMath.h"
#include "shared/ui/ModulePage.h"

#include <cmath>
#include <map>

namespace diesl
{

const ModuleInfo TapeModule::info {
    "Tape", "TAPE", "Diesl Tape",
    "Lo-fi tape: soft saturation, wow and flutter, hiss and age. From a fresh reel to a worn cassette.",
    ids::on, 0xffc59d5f
};

void TapeModule::addParameters (juce::AudioProcessorValueTreeState::ParameterLayout& layout) const
{
    using namespace params;
    addBool (layout, ids::on, "Tape On", true);
    addFloat (layout, ids::drive, "Tape Drive", Range (0.0f, 18.0f, 0.1f), 4.0f, formatDb);
    addFloat (layout, ids::wow, "Tape Wow", Range (0.0f, 1.0f), 0.3f, formatPercent);
    addFloat (layout, ids::flutter, "Tape Flutter", Range (0.0f, 1.0f), 0.2f, formatPercent);
    addFloat (layout, ids::hiss, "Tape Hiss", Range (0.0f, 1.0f), 0.15f, formatPercent);
    addFloat (layout, ids::age, "Tape Age", Range (0.0f, 1.0f), 0.3f, formatPercent);
    addFloat (layout, ids::output, "Tape Output", Range (-12.0f, 12.0f, 0.1f), 0.0f, formatDb);
}

juce::String TapeModule::help (const juce::String& id)
{
    static const std::map<juce::String, juce::String> texts {
        { ids::drive, "How hard the tape is pushed: soft rounding of the peaks, more warmth and glue as you turn it up." },
        { ids::wow, "Slow pitch wobble of a worn transport (about half a second per swing). A little = lo-fi, a lot = seasick." },
        { ids::flutter, "Fast, fine pitch shake (about 7 Hz): the grainy unsteadiness of cheap cassette decks." },
        { ids::hiss, "Tape noise under everything. It plays even in the gaps, as real tape does." },
        { ids::age, "Takes the highs and the deep lows away: 0 is a fresh reel, 100 % an old cassette (about 3 kHz on top)." },
        { ids::output, "Level after the tape." },
    };
    const auto it = texts.find (id);
    return it != texts.end() ? it->second : juce::String();
}

void TapeModule::attach (juce::AudioProcessorValueTreeState& s)
{
    enable = param (s, ids::on);
    drive = param (s, ids::drive);
    wow = param (s, ids::wow);
    flutter = param (s, ids::flutter);
    hiss = param (s, ids::hiss);
    age = param (s, ids::age);
    output = param (s, ids::output);
}

void TapeModule::prepare (double sampleRate, int, int)
{
    rate = sampleRate;
    for (auto& l : line)
        l.assign ((size_t) (sampleRate * (2.0 * baseMs + 2.0) / 1000.0) + 4, 0.0f);
    lastAge = -1.0f;
    reset();
}

void TapeModule::reset()
{
    for (auto& l : line)
        std::fill (l.begin(), l.end(), 0.0f);
    write = 0;
    wowPhase = flutterPhase = 0.0;
    drift = driftTarget = 0.0f;
    driftCounter = 0;
    hissState[0] = hissState[1] = 0.0f;
    for (int c = 0; c < 2; ++c)
    {
        lowCut[c].reset();
        highCut[c].reset();
    }
}

void TapeModule::setFilters (float a)
{
    lastAge = a;
    const double top = 20000.0 * std::pow (0.15, (double) a); // 20 kHz fresh, 3 kHz old
    const double bottom = 20.0 + 110.0 * a;
    for (int c = 0; c < 2; ++c)
    {
        highCut[c].set (Biquad::Type::lowPass, rate, std::min (top, rate * 0.45), 0.707);
        lowCut[c].set (Biquad::Type::highPass, rate, bottom, 0.707);
    }
}

void TapeModule::process (float* const* channels, int numChannels, int n)
{
    if (const float a = val (age); std::abs (a - lastAge) > 1.0e-4f)
        setFilters (a);
    const int chans = std::min (numChannels, 2);
    const int size = (int) line[0].size();
    const float g = dbToGain (val (drive));
    const float out = dbToGain (val (output));
    const float wowDepth = val (wow), flutterDepth = val (flutter);
    const float hissLevel = val (hiss) > 0.001f ? dbToGain (-80.0f + 42.0f * val (hiss)) : 0.0f;
    const double wowStep = 0.55 / rate, flutterStep = 7.1 / rate;
    const float base = baseMs * 0.001f * (float) rate;

    for (int i = 0; i < n; ++i)
    {
        // Wow: a slow sine plus a wandering drift; flutter: a fast sine.
        if (--driftCounter <= 0)
        {
            seed ^= seed << 13;
            seed ^= seed >> 17;
            seed ^= seed << 5;
            driftTarget = (float) (seed & 0xffff) / 32767.5f - 1.0f;
            driftCounter = (int) (rate * 0.7);
        }
        drift += 0.00002f * (driftTarget - drift);
        const float wowNow = 0.7f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * wowPhase) + 0.3f * drift;
        const float flutterNow = (float) std::sin (2.0 * juce::MathConstants<double>::pi * flutterPhase);
        wowPhase += wowStep;
        flutterPhase += flutterStep;
        if (wowPhase >= 1.0)
            wowPhase -= 1.0;
        if (flutterPhase >= 1.0)
            flutterPhase -= 1.0;
        const float delay = base + (wowMs * wowDepth * wowNow + flutterMs * flutterDepth * flutterNow) * 0.001f * (float) rate;

        float pos = (float) write - delay;
        while (pos < 0.0f)
            pos += (float) size;
        const int i0 = (int) pos;
        const float frac = pos - (float) i0;
        const int i1 = (i0 + 1) % size;

        for (int c = 0; c < chans; ++c)
        {
            // Soft tape saturation: tanh, normalised so quiet sounds pass at their level.
            const float x = channels[c][i];
            line[c][(size_t) write] = g > 1.0001f ? std::tanh (g * x) / g : x;
            float y = line[c][(size_t) i0] + frac * (line[c][(size_t) i1] - line[c][(size_t) i0]);
            if (hissLevel > 0.0f)
            {
                seed ^= seed << 13;
                seed ^= seed >> 17;
                seed ^= seed << 5;
                const float noise = (float) (seed & 0xffff) / 32767.5f - 1.0f;
                hissState[c] = noise - 0.6f * hissState[c]; // tilted towards the highs, like tape hiss
                y += hissLevel * hissState[c];
            }
            y = highCut[c].processSample (lowCut[c].processSample (y));
            channels[c][i] = y * out;
        }
        write = (write + 1) % size;
    }
}

std::unique_ptr<juce::Component> TapeModule::createPage (juce::AudioProcessorValueTreeState& state)
{
    auto page = std::make_unique<ModulePage> (state, *this);
    page->addKnob (ids::drive, "Drive");
    page->addKnob (ids::wow, "Wow");
    page->addKnob (ids::flutter, "Flutter");
    page->addKnob (ids::hiss, "Hiss");
    page->addKnob (ids::age, "Age");
    page->addKnob (ids::output, "Output");
    return page;
}

std::vector<FactoryBlockPreset> TapeModule::getFactoryPresets() const
{
    return {
        { "Studio reel", { { ids::drive, 3 }, { ids::wow, 0.05f }, { ids::flutter, 0.05f }, { ids::hiss, 0 }, { ids::age, 0.05f } }, "Mix", "warmth and glue, clean" },
        { "Worn cassette", { { ids::drive, 6 }, { ids::wow, 0.5f }, { ids::flutter, 0.4f }, { ids::hiss, 0.3f }, { ids::age, 0.6f } }, "Lo-fi", "old demo, memories" },
        { "Lo-fi beat", { { ids::drive, 5 }, { ids::wow, 0.3f }, { ids::flutter, 0.2f }, { ids::hiss, 0.2f }, { ids::age, 0.45f } }, "Lo-fi", "chill beats, keys" },
        { "VHS warble", { { ids::drive, 4 }, { ids::wow, 0.9f }, { ids::flutter, 0.3f }, { ids::hiss, 0.25f }, { ids::age, 0.5f } }, "Lo-fi", "80s video, dreamy pads" },
        { "Old radio", { { ids::drive, 8 }, { ids::wow, 0.15f }, { ids::flutter, 0.3f }, { ids::hiss, 0.35f }, { ids::age, 0.9f } }, "FX", "intros, a distant song" },
    };
}

} // namespace diesl
