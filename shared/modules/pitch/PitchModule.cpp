#include "PitchModule.h"

#include "shared/ui/ModulePage.h"

#include <map>

namespace diesl
{

const ModuleInfo PitchModule::info {
    "Pitch", "PITCH", "Diesl Pitch",
    "Shifts the sound -12 to +12 semitones: a bass line from your guitar, drop tunings, harmonies, a whammy.",
    ids::on, 0xffa57bff
};

namespace
{
    juce::String formatSemitones (float v, int)
    {
        const bool whole = std::abs (v - std::round (v)) < 0.05f;
        const auto text = whole ? juce::String (juce::roundToInt (v)) : juce::String (v, 1);
        return (v > 0.05f ? "+" : "") + text + " st";
    }
} // namespace

void PitchModule::addParameters (juce::AudioProcessorValueTreeState::ParameterLayout& layout) const
{
    for (auto id : { ids::on, ids::semitones, ids::mix, ids::glide, ids::tone })
        addParameter (layout, id);
}

void PitchModule::addParameter (juce::AudioProcessorValueTreeState::ParameterLayout& layout, const juce::String& id)
{
    using namespace params;
    if (id == ids::on)
        addBool (layout, ids::on, "Pitch On", false);
    else if (id == ids::semitones)
        addFloat (layout, ids::semitones, "Shift", Range (-12.0f, 12.0f, 1.0f), -12.0f, formatSemitones);
    else if (id == ids::mix)
        addFloat (layout, ids::mix, "Shift Mix", Range (0.0f, 1.0f), 0.5f, formatPercent);
    else if (id == ids::glide)
        addFloat (layout, ids::glide, "Shift Glide", skewed (0.0f, 1000.0f, 150.0f), 60.0f, formatMs);
    else if (id == ids::tone)
        addFloat (layout, ids::tone, "Pitch Tone", skewed (200.0f, 20000.0f, 1500.0f), 20000.0f, [] (float v, int) {
            return v >= 19900.0f ? juce::String ("Open") : (v < 1000.0f ? juce::String (juce::roundToInt (v)) + " Hz" : juce::String (v / 1000.0f, 1) + " kHz");
        });
    else
        jassertfalse;
}

juce::String PitchModule::help (const juce::String& id)
{
    static const std::map<juce::String, juce::String> texts {
        { ids::semitones, "How far the shifted sound is moved, in semitones: -12 is an octave down (a bass line from your guitar), -2 drop D, -5 or +7 a harmony a fourth below or a fifth above, +12 an octave up." },
        { ids::glide, "How long a change of Interval takes. 0 jumps at once, 50-150 ms is a quick whammy bend, longer is a slow dive." },
        { ids::mix, "0 % = only your guitar, 50 % = guitar and shifted sound equally loud, 100 % = only the shifted sound (drop tuning, bass only)." },
        { ids::tone, "Darkens the shifted sound only. 400-800 Hz turns an octave down into a round bass, fully open keeps it as bright as the guitar." },
    };
    const auto it = texts.find (id);
    return it != texts.end() ? it->second : juce::String();
}

void PitchModule::attach (juce::AudioProcessorValueTreeState& s)
{
    enable = param (s, ids::on);
    semitones = param (s, ids::semitones);
    mix = param (s, ids::mix);
    glide = param (s, ids::glide);
    tone = param (s, ids::tone);
}

void PitchModule::prepare (double sampleRate, int maxBlock, int)
{
    for (auto& s : shifters)
    {
        s.prepare (sampleRate, maxBlock);
        s.setFast (fast.load());
    }
    // Both latencies up front, so the host hears of a change right away (the shifters switch at the next block).
    PitchShifter probe;
    probe.prepare (sampleRate, maxBlock);
    normalLatency = probe.latencySamples();
    probe.setFast (true);
    fastLatency = probe.latencySamples();
}

void PitchModule::reset()
{
    for (auto& s : shifters)
        s.reset();
}

void PitchModule::process (float* const* channels, int numChannels, int n)
{
    const bool isFast = fast.load();
    for (int c = 0; c < std::min (numChannels, maxChannels); ++c)
    {
        auto& s = shifters[(size_t) c];
        s.setFast (isFast); // starts over when it changes
        s.process (channels[c], n, val (semitones), val (mix), true, val (glide), val (tone));
    }
}

namespace
{
    class PitchPage : public ModulePage
    {
    public:
        PitchPage (juce::AudioProcessorValueTreeState& s, PitchModule& m) : ModulePage (s, m)
        {
            if (m.ownLowLatencySwitch)
            {
                auto* b = addSwitch ("Low latency", "About 3 ms instead of 10.6 on pick attacks and about half the delay on held "
                                                    "notes, for a little more wobble. Fast licks stay playable.");
                b->setToggleState (m.fast.load(), juce::dontSendNotification);
                b->onClick = [&m, b] { m.fast = b->getToggleState(); };
            }
            addKnob (PitchModule::ids::semitones, "Interval");
            addKnob (PitchModule::ids::mix, "Dry / Wet");
            addKnob (PitchModule::ids::tone, "Tone");
            addKnob (PitchModule::ids::glide, "Glide");
        }
    };
} // namespace

std::unique_ptr<juce::Component> PitchModule::createPage (juce::AudioProcessorValueTreeState& state)
{
    return std::make_unique<PitchPage> (state, *this);
}

std::vector<FactoryBlockPreset> PitchModule::getFactoryPresets() const
{
    return {
        { "Bass from guitar", { { ids::semitones, -12 }, { ids::mix, 1.0f }, { ids::tone, 500 }, { ids::glide, 0 } }, "Guitar", "bass lines, amp off" },
        { "Octave down blend", { { ids::semitones, -12 }, { ids::mix, 0.45f }, { ids::tone, 2500 }, { ids::glide, 0 } }, "Guitar", "fat riffs, fuzz" },
        { "Drop D", { { ids::semitones, -2 }, { ids::mix, 1.0f }, { ids::glide, 0 } }, "Guitar", "drop tuning without retuning" },
        { "Fifth harmony", { { ids::semitones, 7 }, { ids::mix, 0.4f }, { ids::glide, 0 } }, "Guitar", "power leads" },
        { "Octave up", { { ids::semitones, 12 }, { ids::mix, 0.35f }, { ids::tone, 8000 }, { ids::glide, 0 } }, "Guitar", "shimmer, solos" },
        { "Whammy dive", { { ids::semitones, -12 }, { ids::mix, 1.0f }, { ids::glide, 600 } }, "Guitar", "automate Interval for dives" },
        { "Vocal octave below", { { ids::semitones, -12 }, { ids::mix, 0.25f }, { ids::tone, 1500 }, { ids::glide, 0 } }, "Vox", "deep doubles, hooks" },
        { "Vocal fifth above", { { ids::semitones, 7 }, { ids::mix, 0.2f }, { ids::tone, 7000 }, { ids::glide, 0 } }, "Vox", "harmony effects" },
    };
}

} // namespace diesl
