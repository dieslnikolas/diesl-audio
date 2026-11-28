#include "BassDriveModule.h"

#include "shared/core/DspMath.h"
#include "shared/ui/ModulePage.h"

#include <map>

namespace bassstack
{

const ModuleInfo BassDriveModule::info {
    "Bass Drive", "DRIVE", "Diesl Bass Drive",
    "Grit for bass that keeps the lows clean: only the sound above Crossover is driven.",
    ids::on, 0xffe8705b
};

float BassDriveModule::shape (float x, float g)
{
    // Biased tanh (even harmonics, a growl), brought back by about g^0.75 so more drive is more grit, not just louder.
    constexpr float bias = 0.25f;
    static const float t0 = std::tanh (bias), slope = 1.0f - t0 * t0;
    return (std::tanh (g * x + bias) - t0) / (slope * std::pow (g, 0.75f));
}

void BassDriveModule::addParameters (juce::AudioProcessorValueTreeState::ParameterLayout& layout) const
{
    using namespace params;
    addBool (layout, ids::on, "Bass Drive On", false);
    addFloat (layout, ids::drive, "Bass Drive", Range (0.0f, 36.0f, 0.1f), 12.0f, formatDb);
    addFloat (layout, ids::crossover, "Bass Drive Crossover", skewed (60.0f, 600.0f, 200.0f), 200.0f, formatHz);
    addFloat (layout, ids::blend, "Bass Drive Blend", Range (0.0f, 1.0f), 1.0f, formatPercent);
    addFloat (layout, ids::tone, "Bass Drive Tone", skewed (1000.0f, 12000.0f, 4000.0f), 5000.0f, formatHz);
    addFloat (layout, ids::level, "Bass Drive Level", Range (-12.0f, 12.0f, 0.1f), 0.0f, formatDb);
}

juce::String BassDriveModule::getHelp (const juce::String& id) const
{
    static const std::map<juce::String, juce::String> texts {
        { ids::drive, "How hard the sound above Crossover is driven. 6-12 dB is growl, 20 dB and more is punk fuzz." },
        { ids::crossover, "Below this the bass stays clean (the fundamental, the weight), above it is driven. 150-250 Hz "
                          "is the usual spot; higher keeps more of the low mids clean." },
        { ids::blend, "How much of the driven highs: below 100 % the clean highs come back in, for grit with the note's attack kept." },
        { ids::tone, "Darkens the driven part only: lower takes the fizz off, higher is more bite and clank." },
        { ids::level, "Level after the drive, to match the block on and off." },
    };
    const auto it = texts.find (id);
    return it != texts.end() ? it->second : juce::String();
}

void BassDriveModule::attach (juce::AudioProcessorValueTreeState& s)
{
    enable = param (s, ids::on);
    drive = param (s, ids::drive);
    crossover = param (s, ids::crossover);
    blend = param (s, ids::blend);
    tone = param (s, ids::tone);
    level = param (s, ids::level);
}

void BassDriveModule::prepare (double sampleRate, int maxBlock, int)
{
    rate = sampleRate;
    split.prepare ({ sampleRate, (juce::uint32) maxBlock, (juce::uint32) maxChannels });
    if (diTap != nullptr)
        diTap->mono.assign ((size_t) maxBlock, 0.0f);
    lastCrossover = lastTone = -1.0f;
    reset();
}

void BassDriveModule::reset()
{
    split.reset();
    for (auto& f : toneFilter)
        f.reset();
}

void BassDriveModule::process (float* const* channels, int numChannels, int n)
{
    numChannels = std::min (numChannels, maxChannels);
    if (diTap != nullptr && (int) diTap->mono.size() >= n)
    {
        const float share = 1.0f / (float) numChannels;
        for (int i = 0; i < n; ++i)
        {
            float sum = 0.0f;
            for (int c = 0; c < numChannels; ++c)
                sum += channels[c][i];
            diTap->mono[(size_t) i] = sum * share;
        }
        diTap->fresh = true;
    }

    if (const float x = val (crossover); x != lastCrossover)
    {
        split.setCutoffFrequency (x);
        lastCrossover = x;
    }
    if (const float t = val (tone); t != lastTone)
    {
        for (auto& f : toneFilter)
            f.set (Biquad::Type::lowPass, rate, std::min (t, (float) rate * 0.45f), 0.7);
        lastTone = t;
    }
    const float g = dbToGain (val (drive)), wet = val (blend), out = dbToGain (val (level));
    for (int c = 0; c < numChannels; ++c)
    {
        float* x = channels[c];
        for (int i = 0; i < n; ++i)
        {
            float low = 0.0f, high = 0.0f;
            split.processSample (c, x[i], low, high);
            const float driven = toneFilter[c].processSample (shape (high, g));
            x[i] = (low + high + wet * (driven - high)) * out;
        }
    }
}

namespace
{
    // The spectrum split at the crossover: clean below, driven above, and how hard.
    class DrivePicture : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
    {
    public:
        DrivePicture (juce::AudioProcessorValueTreeState& s, juce::Colour c) : state (s), colour (c)
        {
            setTooltip ("Clean below the crossover (the weight of the bass), driven above it (the growl). "
                        "The taller the right side, the harder the drive.");
            startTimerHz (10);
        }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            g.setColour (palette::background);
            g.fillRoundedRectangle (r, 8.0f);
            const auto area = r.reduced (16.0f, 28.0f);
            auto v = [this] (const char* id) { return state.getRawParameterValue (id)->load(); };
            const float xover = v (BassDriveModule::ids::crossover), driveDb = v (BassDriveModule::ids::drive);
            const auto xAt = [&area] (float hz) { return area.getX() + area.getWidth() * std::log (hz / 30.0f) / std::log (10000.0f / 30.0f); };
            const float split = xAt (xover);

            g.setColour (palette::textDim.withAlpha (0.25f));
            g.fillRect (juce::Rectangle<float> (area.getX(), area.getBottom() - area.getHeight() * 0.35f, split - area.getX(), area.getHeight() * 0.35f));
            const float h = area.getHeight() * juce::jlimit (0.1f, 1.0f, 0.2f + driveDb / 40.0f);
            g.setColour (colour.withAlpha (0.55f));
            g.fillRect (juce::Rectangle<float> (split, area.getBottom() - h, area.getRight() - split, h));
            g.setColour (colour);
            g.drawVerticalLine ((int) split, area.getY(), area.getBottom());

            g.setFont (DieslLookAndFeel::font (11.5f, true));
            g.setColour (palette::textDim);
            g.drawText ("CLEAN", juce::Rectangle<float> (area.getX(), r.getY() + 6.0f, split - area.getX() - 6.0f, 18.0f), juce::Justification::centredRight);
            g.setColour (colour);
            g.drawText ("DRIVEN +" + juce::String (driveDb, 1) + " dB", juce::Rectangle<float> (split + 6.0f, r.getY() + 6.0f, 200.0f, 18.0f),
                        juce::Justification::centredLeft);
            g.setColour (palette::textDim);
            g.drawText (params::formatHz (xover, 0), juce::Rectangle<float> (split - 60.0f, area.getBottom() + 4.0f, 120.0f, 18.0f), juce::Justification::centred);
        }

    private:
        void timerCallback() override { repaint(); }
        juce::AudioProcessorValueTreeState& state;
        juce::Colour colour;
    };
} // namespace

std::unique_ptr<juce::Component> BassDriveModule::createPage (juce::AudioProcessorValueTreeState& state)
{
    auto page = std::make_unique<ModulePage> (state, *this);
    page->addPicture (std::make_unique<DrivePicture> (state, juce::Colour (info.colour)), 170);
    page->addKnob (ids::drive, "Drive");
    page->addKnob (ids::crossover, "Crossover");
    page->addKnob (ids::blend, "Blend");
    page->addKnob (ids::tone, "Tone");
    page->addKnob (ids::level, "Level");
    return page;
}

std::vector<FactoryBlockPreset> BassDriveModule::getFactoryPresets() const
{
    return {
        { "Growl", { { ids::drive, 10 }, { ids::crossover, 200 }, { ids::blend, 0.7f }, { ids::tone, 4000 } }, "Bass", "indie, a little hair" },
        { "Punk grit", { { ids::drive, 22 }, { ids::crossover, 250 }, { ids::blend, 1.0f }, { ids::tone, 4500 } }, "Bass", "pick, under distorted guitars" },
        { "Fuzz top", { { ids::drive, 32 }, { ids::crossover, 300 }, { ids::blend, 0.8f }, { ids::tone, 3000 } }, "Bass", "fuzz over a clean low end" },
    };
}

} // namespace bassstack
