#include "GateModule.h"

#include "shared/modules/dynamics/DynamicsGraph.h"
#include "shared/ui/ModulePage.h"

namespace diesl
{

const ModuleInfo GateModule::info {
    "Noise Gate", "GATE", "Diesl Gate",
    "Silences hum and pick noise between phrases. Set the threshold just above the noise you hear.",
    ids::on, 0xff3ec9b6
};

void GateModule::addParameters (juce::AudioProcessorValueTreeState::ParameterLayout& layout) const
{
    using namespace params;
    addBool (layout, ids::on, "Gate On", true);
    addFloat (layout, ids::threshold, "Gate Threshold", Range (-90.0f, -20.0f, 0.1f), -60.0f, formatDb);
    addFloat (layout, ids::attack, "Gate Attack", skewed (0.1f, 50.0f, 2.0f), 0.8f, formatMs);
    addFloat (layout, ids::release, "Gate Release", skewed (5.0f, 500.0f, 60.0f), 60.0f, formatMs);
}

juce::String GateModule::help (const juce::String& id)
{
    if (id == ids::threshold)
        return "Below this level the sound is muted, which kills hum and hiss between notes. Raise it until the noise is gone, lower it if note endings get cut.";
    if (id == ids::attack)
        return "How fast the gate opens when you hit a string. Fast keeps the pick attack, slower gives a soft swell.";
    if (id == ids::release)
        return "How fast the gate closes after you stop playing. Short is tight for metal, long lets notes ring out.";
    return {};
}

void GateModule::attach (juce::AudioProcessorValueTreeState& s)
{
    enable = param (s, ids::on);
    threshold = param (s, ids::threshold);
    release = param (s, ids::release);
    attack = param (s, ids::attack);
}

void GateModule::prepare (double sampleRate, int, int) { gate.prepare (sampleRate); }

void GateModule::process (float* const* channels, int numChannels, int n)
{
    gate.setParameters (val (threshold), val (release), val (attack));
    storeMax (inputPeak, peakOf (channels, numChannels, n));
    gate.process (channels, numChannels, n);
    storeMin (maxReduction, gate.reduction.load());
}

// Above the threshold the level passes, in the 6 dB of hysteresis below it the gate closes, under that it is shut.
float GateModule::transferDb (float in) const
{
    const float thr = thresholdDb();
    return in >= thr ? in : (in >= thr - 6.0f ? in - 12.0f * (thr - in) / 6.0f : -72.0f);
}

std::unique_ptr<juce::Component> GateModule::createPage (juce::AudioProcessorValueTreeState& state)
{
    auto page = std::make_unique<ModulePage> (state, *this);
    page->addPicture (std::make_unique<DynamicsGraph> (*this, juce::Colour (info.colour)), 190);
    page->addKnob (ids::threshold, "Threshold");
    page->addKnob (ids::attack, "Attack");
    page->addKnob (ids::release, "Release");
    return page;
}

std::vector<FactoryBlockPreset> GateModule::getFactoryPresets() const
{
    return {
        { "Live drums", { { ids::threshold, -35.0f }, { ids::attack, 0.5f }, { ids::release, 120.0f } }, "Drums", "snare / toms with bleed" },

        { "Light (cleans)", { { ids::threshold, -70.0f }, { ids::attack, 2.0f }, { ids::release, 150.0f } }, "Guitar", "cleans, low noise" },
        { "Tight (metal)", { { ids::threshold, -50.0f }, { ids::attack, 0.3f }, { ids::release, 25.0f } }, "Guitar", "palm mutes, high gain" },
        { "Swell", { { ids::threshold, -60.0f }, { ids::attack, 40.0f }, { ids::release, 120.0f } }, "Guitar", "volume swells, ambient" },
        { "Vocal breaths down", { { ids::threshold, -55.0f }, { ids::attack, 5.0f }, { ids::release, 200.0f } }, "Vox", "noisy rooms, between lines" },
    };
}

} // namespace diesl
