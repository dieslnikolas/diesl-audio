#include "TunerModule.h"

#include "shared/ui/ModulePage.h"
#include "shared/ui/TunerDisplay.h"

namespace diesl
{

const ModuleInfo TunerModule::info {
    "Tuner", "TUNER", "Diesl Tuner",
    "Tune a guitar, a bass or check a sung note: play one string at a time. Mute silences the track while you tune.",
    ids::on, 0xff3ec9b6
};

void TunerModule::addParameters (juce::AudioProcessorValueTreeState::ParameterLayout& layout) const
{
    using namespace params;
    addBool (layout, ids::on, "Tuner On", true);
    addBool (layout, ids::mute, "Tuner Mute", false);
    addFloat (layout, ids::a4, "Tuner A4", Range (430.0f, 450.0f, 0.5f), 440.0f,
              [] (float v, int) { return juce::String (v, std::abs (v - std::round (v)) < 0.05f ? 0 : 1) + " Hz"; });
}

juce::String TunerModule::help (const juce::String& id)
{
    if (id == ids::mute)
        return "Silences the output while tuning, so the band and the recording do not hear it.";
    if (id == ids::a4)
        return "The reference pitch: 440 Hz is standard; some bands and orchestras tune to 442 or 432.";
    return {};
}

void TunerModule::attach (juce::AudioProcessorValueTreeState& s)
{
    enable = param (s, ids::on);
    mute = param (s, ids::mute);
    a4 = param (s, ids::a4);
}

void TunerModule::prepare (double sampleRate, int maxBlock, int)
{
    rate = sampleRate;
    mono.assign ((size_t) maxBlock, 0.0f);
}

void TunerModule::process (float* const* channels, int numChannels, int n)
{
    for (int i = 0; i < n; ++i)
    {
        float s = 0.0f;
        for (int c = 0; c < numChannels; ++c)
            s += channels[c][i];
        mono[(size_t) i] = s / (float) std::max (1, numChannels);
    }
    input.push (mono.data(), n);
    if (val (mute) > 0.5f)
        for (int c = 0; c < numChannels; ++c)
            std::fill (channels[c], channels[c] + n, 0.0f);
}

namespace
{
    // The tuner face over the whole page, Mute and A4 in a row under it.
    class TunerPage : public juce::Component
    {
    public:
        TunerPage (juce::AudioProcessorValueTreeState& s, TunerModule& m)
            : display ([&m] (float* d, int n) { m.input.read (d, n); }, [&m] { return m.getSampleRate(); }, [&m] { return m.getA4(); }),
              a4 (s, TunerModule::ids::a4, "A4", juce::Colour (TunerModule::info.colour), TunerModule::help (TunerModule::ids::a4))
        {
            muteButton.setTooltip (TunerModule::help (TunerModule::ids::mute));
            muteAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (s, TunerModule::ids::mute, muteButton);
            for (auto* c : std::initializer_list<juce::Component*> { &display, &muteButton, &a4 })
                addAndMakeVisible (c);
            m.input.active = true;
            display.start();
        }

        void resized() override
        {
            auto r = getLocalBounds();
            auto bottom = r.removeFromBottom (120);
            display.setBounds (r);
            muteButton.setBounds (bottom.removeFromLeft (180).withSizeKeepingCentre (180, 36));
            a4.setBounds (bottom.withSizeKeepingCentre (110, 120));
        }

    private:
        TunerDisplay display;
        OnOffButton muteButton { "Mute" };
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> muteAttachment;
        Knob a4;
    };
} // namespace

std::unique_ptr<juce::Component> TunerModule::createPage (juce::AudioProcessorValueTreeState& state)
{
    return std::make_unique<TunerPage> (state, *this);
}

} // namespace diesl
