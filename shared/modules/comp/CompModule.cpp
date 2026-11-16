#include "CompModule.h"

#include "shared/modules/dynamics/DynamicsGraph.h"
#include "shared/ui/ModulePage.h"

namespace diesl
{

const ModuleInfo CompModule::info {
    "Compressor", "COMP", "Diesl Comp",
    "Evens out picking dynamics before the amp. Great for clean and funk parts.",
    ids::on, 0xff4f9dff
};

void CompModule::addParameters (juce::AudioProcessorValueTreeState::ParameterLayout& layout) const
{
    using namespace params;
    addBool (layout, ids::on, "Comp On", false);
    addFloat (layout, ids::threshold, "Comp Threshold", Range (-50.0f, 0.0f, 0.1f), -24.0f, formatDb);
    addFloat (layout, ids::ratio, "Comp Ratio", skewed (1.0f, 20.0f, 4.0f), 4.0f, formatRatio);
    addFloat (layout, ids::attack, "Comp Attack", skewed (0.1f, 100.0f, 10.0f), 8.0f, formatMs);
    addFloat (layout, ids::release, "Comp Release", skewed (10.0f, 1000.0f, 150.0f), 120.0f, formatMs);
    addFloat (layout, ids::makeup, "Comp Makeup", Range (0.0f, 24.0f, 0.1f), 6.0f, formatDb);
}

juce::String CompModule::help (const juce::String& id)
{
    if (id == ids::threshold)
        return "Level where squeezing starts. Lower it for a more even, sustaining sound.";
    if (id == ids::ratio)
        return "How hard loud notes are pushed down. 2:1 is gentle, 8:1 and more is a strong squash.";
    if (id == ids::attack)
        return "How fast the compressor grabs a note. Slower lets the pick attack through.";
    if (id == ids::release)
        return "How fast it lets go again. Faster sounds livelier, slower smoother.";
    if (id == ids::makeup)
        return "Brings the volume back up after compressing.";
    return {};
}

void CompModule::attach (juce::AudioProcessorValueTreeState& s)
{
    enable = param (s, ids::on);
    threshold = param (s, ids::threshold);
    ratio = param (s, ids::ratio);
    attack = param (s, ids::attack);
    release = param (s, ids::release);
    makeup = param (s, ids::makeup);
}

void CompModule::prepare (double sampleRate, int, int) { comp.prepare (sampleRate); }

void CompModule::process (float* const* channels, int numChannels, int n)
{
    comp.setParameters (val (threshold), val (ratio), val (attack), val (release), val (makeup));
    storeMax (inputPeak, peakOf (channels, numChannels, n));
    comp.process (channels, numChannels, n);
    storeMin (maxReduction, comp.reduction.load());
}

float CompModule::transferDb (float in) const
{
    const float slope = 1.0f - 1.0f / std::max (val (ratio), 1.0f);
    return in - Compressor::reductionFor (in - thresholdDb(), slope) + val (makeup);
}

std::unique_ptr<juce::Component> CompModule::createPage (juce::AudioProcessorValueTreeState& state)
{
    auto page = std::make_unique<ModulePage> (state, *this);
    page->addPicture (std::make_unique<DynamicsGraph> (*this, juce::Colour (info.colour)), 190);
    page->addKnob (ids::threshold, "Threshold");
    page->addKnob (ids::ratio, "Ratio");
    page->addKnob (ids::attack, "Attack");
    page->addKnob (ids::release, "Release");
    page->addKnob (ids::makeup, "Makeup");
    return page;
}

std::vector<FactoryBlockPreset> CompModule::getFactoryPresets() const
{
    return {
        { "Gentle leveling", { { ids::threshold, -18.0f }, { ids::ratio, 2.0f }, { ids::attack, 15.0f }, { ids::release, 200.0f }, { ids::makeup, 3.0f } }, "Guitar", "cleans, even dynamics" },
        { "Country squash", { { ids::threshold, -30.0f }, { ids::ratio, 8.0f }, { ids::attack, 2.0f }, { ids::release, 100.0f }, { ids::makeup, 9.0f } }, "Guitar", "chicken picking, clean leads" },
        { "Sustain for leads", { { ids::threshold, -32.0f }, { ids::ratio, 6.0f }, { ids::attack, 20.0f }, { ids::release, 400.0f }, { ids::makeup, 9.0f } }, "Guitar", "solos, long notes" },
        { "Funk clean", { { ids::threshold, -26.0f }, { ids::ratio, 4.0f }, { ids::attack, 5.0f }, { ids::release, 80.0f }, { ids::makeup, 6.0f } }, "Guitar", "funk strumming" },
        { "Vocal leveler", { { ids::threshold, -22.0f }, { ids::ratio, 3.0f }, { ids::attack, 10.0f }, { ids::release, 150.0f }, { ids::makeup, 4.0f } },
          "Vox", "even lead vocal" },
        { "Vocal upfront", { { ids::threshold, -28.0f }, { ids::ratio, 5.0f }, { ids::attack, 4.0f }, { ids::release, 90.0f }, { ids::makeup, 8.0f } },
          "Vox", "punk, rock, loud mixes" },
        { "Vocal gentle", { { ids::threshold, -14.0f }, { ids::ratio, 1.8f }, { ids::attack, 20.0f }, { ids::release, 250.0f }, { ids::makeup, 2.0f } },
          "Vox", "soft singing, acoustic" },
    };
}

} // namespace diesl
