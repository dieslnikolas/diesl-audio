#include "ChorusModule.h"

#include "shared/core/DspMath.h"
#include "shared/ui/ModulePage.h"

#include <cmath>
#include <map>

namespace diesl
{

const ModuleInfo ChorusModule::info {
    "Chorus", "CHORUS", "Diesl Chorus",
    "The Juno chorus: a moving, wide copy of the sound next to it. Pads, clean guitars, backing vocals.",
    ids::on, 0xff7c83fd
};

void ChorusModule::addParameters (juce::AudioProcessorValueTreeState::ParameterLayout& layout) const
{
    using namespace params;
    addBool (layout, ids::on, "Chorus On", true);
    addFloat (layout, ids::rate, "Chorus Rate", skewed (0.1f, 10.0f, 1.0f), 0.5f,
              [] (float v, int) { return juce::String (v, v < 1.0f ? 2 : 1) + " Hz"; });
    addFloat (layout, ids::depth, "Chorus Depth", Range (0.0f, 1.0f), 0.6f, formatPercent);
    addFloat (layout, ids::mix, "Chorus Mix", Range (0.0f, 1.0f), 0.5f, formatPercent);
    addFloat (layout, ids::tone, "Chorus Tone", skewed (2000.0f, 20000.0f, 8000.0f), 9000.0f, formatHz);
    addFloat (layout, ids::width, "Chorus Width", Range (0.0f, 1.0f), 1.0f, formatPercent);
}

juce::String ChorusModule::help (const juce::String& id)
{
    static const std::map<juce::String, juce::String> texts {
        { ids::rate, "How fast the copy moves: 0.5 Hz is the Juno's mode I, 0.8 Hz mode II, around 8 Hz the shimmering I+II." },
        { ids::depth, "How far the copy's pitch swings. Low is a gentle thickening, high a seasick wobble." },
        { ids::mix, "How loud the moving copy is next to the original. 50 % is the classic Juno." },
        { ids::tone, "Darkens the copy, like the old chips did; lower sits further behind the original." },
        { ids::width, "100 %: left and right move against each other (wide). 0 %: both the same (mono chorus)." },
    };
    const auto it = texts.find (id);
    return it != texts.end() ? it->second : juce::String();
}

void ChorusModule::attach (juce::AudioProcessorValueTreeState& s)
{
    enable = param (s, ids::on);
    rateHz = param (s, ids::rate);
    depth = param (s, ids::depth);
    mix = param (s, ids::mix);
    tone = param (s, ids::tone);
    width = param (s, ids::width);
}

void ChorusModule::prepare (double sampleRate, int, int)
{
    rate = sampleRate;
    line.assign ((size_t) (sampleRate * (baseMs + depthMs + 4.0f) / 1000.0) + 4, 0.0f);
    reset();
}

void ChorusModule::reset()
{
    std::fill (line.begin(), line.end(), 0.0f);
    write = 0;
    phase = 0.0;
    toneState[0] = toneState[1] = 0.0f;
}

void ChorusModule::process (float* const* channels, int numChannels, int n)
{
    const int size = (int) line.size();
    const double step = val (rateHz) / rate;
    const float d = val (depth), m = val (mix), w = val (width);
    const float toneCoeff = 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi * val (tone) / (float) rate);
    const float dryGain = 1.0f - 0.5f * m, wetGain = 0.7f * m;
    auto readAt = [&] (float delaySamples) {
        float pos = (float) write - delaySamples;
        while (pos < 0.0f)
            pos += (float) size;
        const int i0 = (int) pos;
        const float frac = pos - (float) i0;
        return line[(size_t) i0] + frac * (line[(size_t) ((i0 + 1) % size)] - line[(size_t) i0]);
    };
    for (int i = 0; i < n; ++i)
    {
        float in = 0.0f;
        for (int c = 0; c < numChannels; ++c)
            in += channels[c][i];
        in /= (float) std::max (1, numChannels);
        line[(size_t) write] = in;

        // Triangle LFO, -1..1; the right side runs mirrored as far as Width says.
        const float tri = (float) (4.0 * std::abs (phase - 0.5) - 1.0);
        phase += step;
        if (phase >= 1.0)
            phase -= 1.0;
        const float lfo[2] { tri, tri * (1.0f - 2.0f * w) };
        for (int c = 0; c < std::min (numChannels, 2); ++c)
        {
            const float ms = baseMs + depthMs * d * lfo[c];
            float wet = readAt (ms * 0.001f * (float) rate);
            toneState[c] += toneCoeff * (wet - toneState[c]);
            wet = toneState[c];
            channels[c][i] = dryGain * channels[c][i] + wetGain * wet;
        }
        write = (write + 1) % size;
    }
    lfoShown.store ((float) (4.0 * std::abs (phase - 0.5) - 1.0), std::memory_order_relaxed);
}

std::unique_ptr<juce::Component> ChorusModule::createPage (juce::AudioProcessorValueTreeState& state)
{
    auto page = std::make_unique<ModulePage> (state, *this);
    page->addKnob (ids::rate, "Rate");
    page->addKnob (ids::depth, "Depth");
    page->addKnob (ids::width, "Width");
    page->addKnob (ids::tone, "Tone");
    page->addKnob (ids::mix, "Mix");
    return page;
}

std::vector<FactoryBlockPreset> ChorusModule::getFactoryPresets() const
{
    return {
        { "Juno I", { { ids::rate, 0.5f }, { ids::depth, 0.6f }, { ids::mix, 0.5f }, { ids::tone, 9000 }, { ids::width, 1.0f } }, "Synth", "the classic pad chorus" },
        { "Juno II", { { ids::rate, 0.83f }, { ids::depth, 0.8f }, { ids::mix, 0.5f }, { ids::tone, 9000 }, { ids::width, 1.0f } }, "Synth", "deeper, more motion" },
        { "Juno I+II", { { ids::rate, 8.0f }, { ids::depth, 0.15f }, { ids::mix, 0.5f }, { ids::tone, 9000 }, { ids::width, 1.0f } }, "Synth", "fast shimmer" },
        { "Subtle widen", { { ids::rate, 0.3f }, { ids::depth, 0.3f }, { ids::mix, 0.3f }, { ids::tone, 12000 }, { ids::width, 1.0f } }, "Mix", "width without wobble" },
        { "Clean guitar shimmer", { { ids::rate, 1.2f }, { ids::depth, 0.5f }, { ids::mix, 0.4f }, { ids::tone, 12000 }, { ids::width, 1.0f } }, "Guitar", "80s cleans, arpeggios" },
        { "Vocal thicken", { { ids::rate, 0.4f }, { ids::depth, 0.25f }, { ids::mix, 0.25f }, { ids::tone, 10000 }, { ids::width, 0.8f } }, "Vox", "backing vocals, doubles" },
    };
}

} // namespace diesl
