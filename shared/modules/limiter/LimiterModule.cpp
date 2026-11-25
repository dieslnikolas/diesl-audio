#include "LimiterModule.h"

#include "shared/ui/ModulePage.h"

#include <map>

namespace diesl
{

const ModuleInfo LimiterModule::info {
    "Limiter", "LIMITER", "Diesl Limiter",
    "Nothing gets over the Ceiling, so nothing clips. Safety on tracks (no latency), Master on the song (Input sets how loud).",
    ids::on, 0xffe8e8e8
};

void LimiterModule::addParameters (juce::AudioProcessorValueTreeState::ParameterLayout& layout) const
{
    using namespace params;
    addBool (layout, ids::on, "Limiter", true);
    addFloat (layout, ids::ceiling, "Limiter Ceiling", Range (-12.0f, 0.0f, 0.1f), -1.0f, formatDb);
    addFloat (layout, ids::release, "Limiter Release", skewed (10.0f, 500.0f, 80.0f), 80.0f, formatMs);
    addFloat (layout, ids::input, "Limiter Input", Range (-12.0f, 24.0f, 0.1f), 0.0f, formatDb);
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ids::mode, 1 }, "Limiter Mode", modeNames(), 0));
}

const juce::StringArray& LimiterModule::modeNames()
{
    static const juce::StringArray names { "Safety", "Master" };
    return names;
}

juce::String LimiterModule::help (const juce::String& id)
{
    static const std::map<juce::String, juce::String> texts {
        { ids::ceiling, "Highest level the limiter lets through. -1 dB leaves room for the conversion to MP3 and streaming." },
        { ids::release, "How fast the level comes back after a peak. Short is transparent on a voice, long is smoother on a bus." },
        { ids::input, "Gain into the limiter. On the master this sets how loud the song is: more Input, more limiting, louder." },
        { ids::mode, "Safety: no latency, catches what slips through (tracks, VoxStack). Master: looks 2 ms ahead, so it can "
                     "push a whole song loud and stay clean (adds 2 ms latency)." },
    };
    const auto it = texts.find (id);
    return it != texts.end() ? it->second : juce::String();
}

void LimiterModule::attach (juce::AudioProcessorValueTreeState& s)
{
    enable = param (s, ids::on);
    ceiling = param (s, ids::ceiling);
    release = param (s, ids::release);
    input = param (s, ids::input);
    mode = param (s, ids::mode);
}

void LimiterModule::process (float* const* channels, int numChannels, int n)
{
    inputGain.setTargetValue (dbToGain (val (input)));
    if (inputGain.isSmoothing() || std::abs (inputGain.getTargetValue() - 1.0f) > 1.0e-6f)
        for (int i = 0; i < n; ++i)
        {
            const float g = inputGain.getNextValue();
            for (int c = 0; c < numChannels; ++c)
                channels[c][i] *= g;
        }

    float* right = numChannels > 1 ? channels[1] : nullptr;
    const bool m = isMaster();
    if (m != wasMaster)
    {
        limiter.reset();
        master.reset();
        wasMaster = m;
    }
    if (m)
    {
        master.setRelease (val (release));
        master.process (channels[0], right, n, val (ceiling));
    }
    else
    {
        limiter.setRelease (val (release));
        limiter.process (channels[0], right, n, val (ceiling));
    }
    const int w = historyWrite.load (std::memory_order_relaxed);
    history[(size_t) w].store (getReduction(), std::memory_order_relaxed);
    historyWrite.store ((w + 1) % historySize, std::memory_order_release);
}

namespace
{
    // How much the limiter takes off, over the last seconds: flat at 0 dB means it is only watching.
    class LimiterPicture : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
    {
    public:
        LimiterPicture (LimiterModule& m, juce::Colour c) : module (m), colour (c)
        {
            setTooltip ("Gain reduction over the last seconds. A line at 0 dB with an occasional dip is right for a track; "
                        "if it digs in all the time, lower the Output (or the gain before it).");
            startTimerHz (30);
        }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            g.setColour (palette::background);
            g.fillRoundedRectangle (r, 8.0f);
            auto area = r.reduced (14.0f, 12.0f);
            auto yFor = [&] (float db) { return area.getY() + area.getHeight() * juce::jlimit (0.0f, 1.0f, -db / 12.0f); };
            g.setFont (DieslLookAndFeel::font (10.5f));
            for (float db : { 0.0f, -3.0f, -6.0f, -12.0f })
            {
                g.setColour (palette::outline.withAlpha (0.6f));
                g.drawHorizontalLine ((int) yFor (db), area.getX(), area.getRight());
                g.setColour (palette::textDim);
                g.drawText (juce::String ((int) db) + " dB", juce::Rectangle<float> (area.getX(), yFor (db) + 1.0f, 50.0f, 12.0f), juce::Justification::left);
            }
            const int w = module.historyWrite.load (std::memory_order_acquire);
            juce::Path p;
            p.startNewSubPath (area.getX(), area.getY());
            float worst = 0.0f;
            for (int i = 0; i < LimiterModule::historySize; ++i)
            {
                const float v = module.history[(size_t) ((w + i) % LimiterModule::historySize)].load (std::memory_order_relaxed);
                worst = std::min (worst, v);
                p.lineTo (area.getX() + area.getWidth() * (float) i / (float) (LimiterModule::historySize - 1), yFor (v));
            }
            p.lineTo (area.getRight(), area.getY());
            p.closeSubPath();
            g.setColour (colour.withAlpha (0.35f));
            g.fillPath (p);
            g.setColour (palette::text);
            g.setFont (DieslLookAndFeel::font (12.0f, true));
            g.drawText ("MOST " + juce::String (worst, 1) + " dB", area, juce::Justification::topRight);
        }

    private:
        void timerCallback() override { repaint(); }
        LimiterModule& module;
        juce::Colour colour;
    };
} // namespace

std::unique_ptr<juce::Component> LimiterModule::createPage (juce::AudioProcessorValueTreeState& state)
{
    auto page = std::make_unique<ModulePage> (state, *this);
    page->addPicture (std::make_unique<LimiterPicture> (*this, juce::Colour (info.colour)), 170);
    page->addChoice (ids::mode, modeNames(), "Safety: no latency, for tracks. Master: 2 ms lookahead, clean when it pushes a whole song loud.");
    page->addKnob (ids::input, "Input");
    page->addKnob (ids::ceiling, "Ceiling");
    page->addKnob (ids::release, "Release");
    return page;
}

std::vector<FactoryBlockPreset> LimiterModule::getFactoryPresets() const
{
    return {
        { "Game master -1 dB", { { ids::mode, 1.0f }, { ids::ceiling, -1.0f }, { ids::release, 40.0f } }, "Game", "every game file's ceiling" },

        { "Safety -1 dB", { { ids::ceiling, -1.0f }, { ids::release, 80.0f } }, "Vox", "every track, just in case" },
        { "Tight vocal", { { ids::ceiling, -2.0f }, { ids::release, 40.0f } }, "Vox", "loud, shouted takes" },
        { "Smooth bus", { { ids::ceiling, -1.0f }, { ids::release, 200.0f } }, "Bus", "buses, slower recovery" },
        { "Master -1 dB", { { ids::mode, 1.0f }, { ids::ceiling, -1.0f }, { ids::release, 60.0f } }, "Master", "the song, Input sets loudness" },
        { "Master loud", { { ids::mode, 1.0f }, { ids::input, 4.0f }, { ids::ceiling, -1.0f }, { ids::release, 40.0f } }, "Master", "punk, rock, -9 LUFS area" },
    };
}

} // namespace diesl
