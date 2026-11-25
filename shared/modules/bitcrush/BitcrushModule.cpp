#include "BitcrushModule.h"

#include "shared/ui/ModulePage.h"

#include <cmath>
#include <map>

namespace diesl
{

const ModuleInfo BitcrushModule::info {
    "Bitcrush", "CRUSH", "Diesl Bitcrush",
    "Fewer bits, lower sample rate: old samplers, game consoles, robots and broken radios.",
    ids::on, 0xfff7b731
};

void BitcrushModule::addParameters (juce::AudioProcessorValueTreeState::ParameterLayout& layout) const
{
    using namespace params;
    addBool (layout, ids::on, "Bitcrush On", true);
    addFloat (layout, ids::bits, "Bitcrush Bits", Range (2.0f, 16.0f, 0.1f), 8.0f,
              [] (float v, int) { return juce::String (v, 1) + " bit"; });
    addFloat (layout, ids::rate, "Bitcrush Rate", skewed (400.0f, 48000.0f, 8000.0f), 12000.0f, formatHz);
    addFloat (layout, ids::tone, "Bitcrush Tone", skewed (1000.0f, 20000.0f, 6000.0f), 20000.0f,
              [] (float v, int) { return v >= 19900.0f ? juce::String ("Open") : formatHz (v, 0); });
    addFloat (layout, ids::mix, "Bitcrush Mix", Range (0.0f, 1.0f), 1.0f, formatPercent);
}

juce::String BitcrushModule::help (const juce::String& id)
{
    static const std::map<juce::String, juce::String> texts {
        { ids::bits, "How fine the steps are: 16 bit is clean, 12 the old samplers, 8 the game consoles, under 6 falls apart." },
        { ids::rate, "The sample rate it is held at. Lower = more metallic, aliased highs (26 kHz SP-1200, 11 kHz old games, 8 kHz phone)." },
        { ids::tone, "Smooths the crushed sound after the reduction. Open keeps all the grit." },
        { ids::mix, "Crushed against the original: a little under 100 % keeps the body of the sound." },
    };
    const auto it = texts.find (id);
    return it != texts.end() ? it->second : juce::String();
}

void BitcrushModule::attach (juce::AudioProcessorValueTreeState& s)
{
    enable = param (s, ids::on);
    bits = param (s, ids::bits);
    rate = param (s, ids::rate);
    tone = param (s, ids::tone);
    mix = param (s, ids::mix);
}

void BitcrushModule::process (float* const* channels, int numChannels, int n)
{
    const float b = val (bits), m = val (mix);
    const double hold = hostRate / std::max (100.0, (double) val (rate)); // host samples per held sample
    const float t = val (tone);
    const float toneCoeff = t >= 19900.0f ? 1.0f : 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi * t / (float) hostRate);
    const int chans = std::min (numChannels, 2);
    for (int i = 0; i < n; ++i)
    {
        counter += 1.0;
        const bool take = counter >= hold;
        if (take)
            counter -= hold;
        for (int c = 0; c < chans; ++c)
        {
            const float x = channels[c][i];
            if (take)
                held[c] = quantise (x, b);
            smooth[c] += toneCoeff * (held[c] - smooth[c]);
            channels[c][i] = (1.0f - m) * x + m * smooth[c]; // at 100 % exactly the crushed value
        }
    }
}

namespace
{
    // A wave before and after: a smooth sine (the original, dim) and what the crusher makes of it - the steps of
    // Bits, the held samples of Rate, smoothed by Tone and blended by Mix. It moves slowly so you see it work.
    class BitcrushPicture : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
    {
    public:
        BitcrushPicture (juce::AudioProcessorValueTreeState& s, juce::Colour c) : state (s), colour (c)
        {
            setTooltip ("A sine wave through the crusher: the thin line is the original, the bright one what comes out. "
                        "Fewer Bits = bigger steps up and down, lower Rate = longer flat stretches.");
            startTimerHz (30);
        }

        void paint (juce::Graphics& g) override
        {
            auto v = [this] (const char* id) { return state.getRawParameterValue (id)->load(); };
            const float bits = v (BitcrushModule::ids::bits), rate = v (BitcrushModule::ids::rate), tone = v (BitcrushModule::ids::tone),
                        mix = v (BitcrushModule::ids::mix);
            const bool isOn = v (BitcrushModule::ids::on) > 0.5f;
            auto r = getLocalBounds().toFloat();
            g.setColour (palette::background);
            g.fillRoundedRectangle (r, 8.0f);
            auto plot = r.reduced (16.0f, 14.0f);
            auto head = plot.removeFromTop (18.0f);
            g.setColour (palette::textDim);
            g.setFont (DieslLookAndFeel::font (11.5f, true));
            const int steps = (int) std::round (std::pow (2.0f, bits));
            g.drawText (juce::String (bits, 1) + " BIT = " + juce::String (steps) + " STEPS     HELD AT " + juce::String (rate / 1000.0f, 1)
                            + " kHz     MIX " + juce::String (juce::roundToInt (mix * 100.0f)) + " %",
                        head, juce::Justification::left);

            // A 600 Hz sine at 48 kHz, two and a half cycles, crushed like the plugin does it.
            constexpr int n = 200;
            const double hold = 48000.0 / std::max (100.0f, rate);
            const float coeff = tone >= 19900.0f ? 1.0f : 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi * tone / 48000.0f);
            double counter = hold;
            float held = 0.0f, smooth = 0.0f;
            juce::Path original, crushed;
            for (int i = 0; i < n; ++i)
            {
                const float x = 0.85f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 600.0 * (i + offset) / 48000.0);
                counter += 1.0;
                if (counter >= hold)
                {
                    counter -= hold;
                    held = BitcrushModule::quantise (x, bits);
                }
                smooth += coeff * (held - smooth);
                const float y = (1.0f - mix) * x + mix * smooth;
                const float px = plot.getX() + plot.getWidth() * (float) i / (float) (n - 1);
                const juce::Point<float> a (px, plot.getCentreY() - x * plot.getHeight() * 0.5f), b (px, plot.getCentreY() - y * plot.getHeight() * 0.5f);
                i == 0 ? original.startNewSubPath (a) : original.lineTo (a);
                i == 0 ? crushed.startNewSubPath (b) : crushed.lineTo (b);
            }
            g.setColour (palette::outline);
            g.drawHorizontalLine ((int) plot.getCentreY(), plot.getX(), plot.getRight());
            g.setColour (palette::textDim.withAlpha (0.6f));
            g.strokePath (original, juce::PathStrokeType (1.2f));
            juce::Path stroke;
            juce::PathStrokeType (2.2f).createStrokedPath (stroke, crushed);
            if (isOn)
                juce::DropShadow (colour.withAlpha (0.6f), 8, {}).drawForPath (g, stroke);
            g.setColour (isOn ? colour : palette::textDim);
            g.fillPath (stroke);
        }

    private:
        void timerCallback() override
        {
            offset = (offset + 1) % 80; // one cycle of 600 Hz at 48 kHz
            repaint();
        }
        juce::AudioProcessorValueTreeState& state;
        juce::Colour colour;
        int offset = 0;
    };
} // namespace

std::unique_ptr<juce::Component> BitcrushModule::createPage (juce::AudioProcessorValueTreeState& state)
{
    auto page = std::make_unique<ModulePage> (state, *this);
    page->addPicture (std::make_unique<BitcrushPicture> (state, juce::Colour (info.colour)), 200);
    page->addKnob (ids::bits, "Bits");
    page->addKnob (ids::rate, "Rate");
    page->addKnob (ids::tone, "Tone");
    page->addKnob (ids::mix, "Mix");
    return page;
}

std::vector<FactoryBlockPreset> BitcrushModule::getFactoryPresets() const
{
    return {
        { "12-bit sampler", { { ids::bits, 12 }, { ids::rate, 26040 }, { ids::tone, 12000 }, { ids::mix, 1 } }, "Drums", "SP-1200 style, beats" },
        { "8-bit console", { { ids::bits, 8 }, { ids::rate, 22050 }, { ids::tone, 20000 }, { ids::mix, 1 } }, "Synth", "chiptune, game sounds" },
        { "Old game", { { ids::bits, 8 }, { ids::rate, 11025 }, { ids::tone, 8000 }, { ids::mix, 1 } }, "Synth", "lo-fi game music" },
        { "Robot voice", { { ids::bits, 10 }, { ids::rate, 11025 }, { ids::tone, 20000 }, { ids::mix, 0.7f } }, "Vox", "machines, androids" },
        { "Telephone crush", { { ids::bits, 6 }, { ids::rate, 8000 }, { ids::tone, 3500 }, { ids::mix, 1 } }, "Vox", "broken line, radio" },
        { "Subtle grit", { { ids::bits, 10 }, { ids::rate, 32000 }, { ids::tone, 14000 }, { ids::mix, 0.35f } }, "Mix", "a little dirt on a bus" },
        { "Destroy", { { ids::bits, 3 }, { ids::rate, 2000 }, { ids::tone, 20000 }, { ids::mix, 1 } }, "FX", "noise, breakdowns" },
    };
}

} // namespace diesl
