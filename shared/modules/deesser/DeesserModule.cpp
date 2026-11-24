#include "DeesserModule.h"

#include "shared/ui/ModulePage.h"

#include <map>

namespace diesl
{

const ModuleInfo DeesserModule::info {
    "De-esser", "DE-ESS", "Diesl De-esser",
    "Tames harsh S and T sounds in a vocal: only the hiss is turned down, and only while it is too loud.",
    ids::on, 0xff4fd6c8
};

void DeesserModule::addParameters (juce::AudioProcessorValueTreeState::ParameterLayout& layout) const
{
    using namespace params;
    addBool (layout, ids::on, "De-esser On", false);
    addFloat (layout, ids::freq, "De-esser Frequency", skewed (3000.0f, 12000.0f, 6500.0f), 6500.0f, formatHz);
    addFloat (layout, ids::threshold, "De-esser Threshold", Range (-60.0f, 0.0f, 0.1f), -30.0f, formatDb);
    addFloat (layout, ids::range, "De-esser Range", Range (0.0f, 18.0f, 0.1f), 8.0f, formatDb);
}

juce::String DeesserModule::help (const juce::String& id)
{
    static const std::map<juce::String, juce::String> texts {
        { ids::freq, "Where the hiss starts: about 5-6 kHz for low voices, 7-9 kHz for high ones. Listen helps find it." },
        { ids::threshold, "How loud an S must be before it is turned down. Lower it until the harsh S sounds calm down." },
        { ids::range, "The most it turns an S down. 6-10 dB is natural; more starts to sound lispy." },
    };
    const auto it = texts.find (id);
    return it != texts.end() ? it->second : juce::String();
}

void DeesserModule::attach (juce::AudioProcessorValueTreeState& s)
{
    enable = param (s, ids::on);
    freq = param (s, ids::freq);
    threshold = param (s, ids::threshold);
    range = param (s, ids::range);
}

void DeesserModule::process (float* const* channels, int numChannels, int n)
{
    deesser.process (channels, numChannels, n, val (freq), val (threshold), val (range), listen.load());
}

namespace
{
    // The voice's spectrum from 1 to 16 kHz with the band the de-esser works on, and how much it takes off right now.
    class DeesserPicture : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
    {
    public:
        DeesserPicture (DeesserModule& m, juce::AudioProcessorValueTreeState& s, juce::Colour c) : module (m), state (s), colour (c)
        {
            setTooltip ("The shaded band is where the de-esser works (from Frequency up). The bar on the right shows how far it "
                        "turns that band down right now; it should move only on S and T sounds.");
            startTimerHz (30);
        }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            g.setColour (palette::background);
            g.fillRoundedRectangle (r, 8.0f);
            auto area = r.reduced (14.0f, 12.0f);
            auto meter = area.removeFromRight (70.0f);
            area.removeFromRight (16.0f);

            auto xFor = [&] (float hz) { return area.getX() + area.getWidth() * std::log (hz / 1000.0f) / std::log (16.0f); };
            g.setFont (DieslLookAndFeel::font (11.0f));
            for (float hz : { 1000.0f, 2000.0f, 4000.0f, 8000.0f, 16000.0f })
            {
                g.setColour (palette::outline.withAlpha (0.6f));
                g.drawVerticalLine ((int) xFor (hz), area.getY(), area.getBottom());
                g.setColour (palette::textDim.withAlpha (0.8f));
                g.drawText (juce::String ((int) (hz / 1000.0f)) + "k", juce::Rectangle<float> (xFor (hz) + 3.0f, area.getBottom() - 14.0f, 30.0f, 12.0f),
                            juce::Justification::left);
            }
            const float f = state.getRawParameterValue (DeesserModule::ids::freq)->load();
            const bool on = state.getRawParameterValue (DeesserModule::ids::on)->load() > 0.5f;
            auto band = area.withLeft (xFor (f));
            g.setGradientFill (juce::ColourGradient (colour.withAlpha (on ? 0.45f : 0.15f), band.getX(), 0.0f,
                                                     colour.withAlpha (on ? 0.12f : 0.04f), band.getRight(), 0.0f, false));
            g.fillRect (band);
            g.setColour (colour.withAlpha (on ? 1.0f : 0.4f));
            g.drawVerticalLine ((int) band.getX(), area.getY(), area.getBottom());
            g.setColour (palette::text);
            g.setFont (DieslLookAndFeel::font (12.5f, true));
            g.drawText ("S / T BAND FROM " + juce::String (f / 1000.0f, 1) + " kHz", band.withHeight (18.0f).translated (8.0f, 4.0f),
                        juce::Justification::left);

            // Reduction now, 0 to -18 dB, falling slowly so short S sounds are seen.
            g.setColour (palette::panelRaised);
            g.fillRoundedRectangle (meter, 4.0f);
            const float depth = juce::jlimit (0.0f, 1.0f, -shown / 18.0f);
            g.setColour (colour);
            g.fillRoundedRectangle (meter.withHeight (meter.getHeight() * depth), 4.0f);
            g.setColour (palette::text);
            g.setFont (DieslLookAndFeel::font (12.0f, true));
            g.drawText (juce::String (shown, 1) + " dB", meter.withTrimmedBottom (4.0f), juce::Justification::centredBottom);
        }

    private:
        void timerCallback() override
        {
            const float now = module.getReduction();
            shown = now < shown ? now : std::min (0.0f, shown + 0.6f);
            repaint();
        }

        DeesserModule& module;
        juce::AudioProcessorValueTreeState& state;
        juce::Colour colour;
        float shown = 0.0f;
    };

    class DeesserPage : public ModulePage
    {
    public:
        DeesserPage (juce::AudioProcessorValueTreeState& s, DeesserModule& m) : ModulePage (s, m), module (m) {}
        ~DeesserPage() override { module.listen = false; }

    private:
        DeesserModule& module;
    };
} // namespace

std::unique_ptr<juce::Component> DeesserModule::createPage (juce::AudioProcessorValueTreeState& state)
{
    listen = false;
    auto page = std::make_unique<DeesserPage> (state, *this);
    page->addPicture (std::make_unique<DeesserPicture> (*this, state, juce::Colour (info.colour)), 170);
    auto* listenButton = page->addSwitch ("Listen", "Plays only what the de-esser takes away: set Frequency so you hear just the S sounds.");
    listenButton->onClick = [this, listenButton] { listen = listenButton->getToggleState(); };
    page->addKnob (ids::freq, "Frequency");
    page->addKnob (ids::threshold, "Threshold");
    page->addKnob (ids::range, "Range");
    return page;
}

std::vector<FactoryBlockPreset> DeesserModule::getFactoryPresets() const
{
    return {
        { "Gentle", { { ids::freq, 6500 }, { ids::threshold, -28 }, { ids::range, 5 } }, "Vox", "most vocals, a light touch" },
        { "Low voice", { { ids::freq, 5200 }, { ids::threshold, -30 }, { ids::range, 8 } }, "Vox", "deep male voices" },
        { "High voice", { { ids::freq, 8000 }, { ids::threshold, -30 }, { ids::range, 8 } }, "Vox", "female and high voices" },
        { "Bright mic", { { ids::freq, 7000 }, { ids::threshold, -36 }, { ids::range, 10 } }, "Vox", "condenser mics, harsh S" },
        { "Heavy", { { ids::freq, 6000 }, { ids::threshold, -40 }, { ids::range, 14 } }, "Vox", "very sibilant takes" },
        { "Guitar fizz", { { ids::freq, 4500 }, { ids::threshold, -34 }, { ids::range, 6 } }, "Guitar", "pick noise, harsh top" },
    };
}

} // namespace diesl
