#include "SpaceModule.h"

#include "shared/ui/ModulePage.h"

#include <map>

namespace diesl
{

const ModuleInfo SpaceModule::info {
    "Space", "SPACE", "Diesl Space",
    "Makes room for another track: dips this one where the source on the sidechain (3/4) plays right now.",
    ids::on, 0xff4fc3a1
};

void SpaceModule::addParameters (juce::AudioProcessorValueTreeState::ParameterLayout& layout) const
{
    using namespace params;
    addBool (layout, ids::on, "Space On", true);
    addFloat (layout, ids::amount, "Space Amount", Range (0.0f, 1.0f), 0.5f, formatPercent);
    addFloat (layout, ids::range, "Space Range", Range (1.0f, 24.0f), 9.0f, formatDb);
    addFloat (layout, ids::speed, "Space Speed", skewed (20.0f, 1000.0f, 150.0f), 150.0f, formatMs);
    addFloat (layout, ids::low, "Space Low", skewed (20.0f, 2000.0f, 200.0f), 40.0f, formatHz);
    addFloat (layout, ids::high, "Space High", skewed (100.0f, 20000.0f, 5000.0f), 16000.0f, formatHz);
}

juce::String SpaceModule::help (const juce::String& id)
{
    static const std::map<juce::String, juce::String> texts {
        { ids::amount, "How much room to make. The track dips only where the source on the sidechain (channels 3/4) plays, and "
                       "only while it plays; 0 % leaves it alone (Reaper: Side > Make room (Diesl Space))." },
        { ids::range, "The deepest dip at full Amount. 6-9 dB is plenty for guitars under a vocal; more for a pad or a bass." },
        { ids::speed, "How fast a dip lets go after the source stops. Short follows every syllable or kick, long is smoother." },
        { ids::low, "Below this the track never dips (keep the guitars' body, or the bass's sub under the kick)." },
        { ids::high, "Above this the track never dips (keep the cymbals' or guitars' air)." },
    };
    const auto it = texts.find (id);
    return it != texts.end() ? it->second : juce::String();
}

void SpaceModule::attach (juce::AudioProcessorValueTreeState& s)
{
    enable = param (s, ids::on);
    amount = param (s, ids::amount);
    range = param (s, ids::range);
    speed = param (s, ids::speed);
    low = param (s, ids::low);
    high = param (s, ids::high);
}

void SpaceModule::prepare (double sampleRate, int, int)
{
    rate = sampleRate;
    dsp.prepare (sampleRate);
}

void SpaceModule::process (float* const* channels, int numChannels, int n)
{
    const SpaceDsp::Settings settings { val (amount), val (range), val (speed), val (low), val (high) };
    const bool hasKey = key != nullptr && keyChannels > 0;
    dsp.process (channels, numChannels, n, hasKey ? key : nullptr, hasKey ? keyChannels : 0, settings);

    // Heard: anything above -70 dBFS in the last two seconds.
    float peak = 0.0f;
    for (int c = 0; c < (hasKey ? keyChannels : 0); ++c)
        for (int i = 0; i < n; ++i)
            peak = std::max (peak, std::abs (key[c][i]));
    silentSamples = peak > 3.0e-4f ? 0 : std::min (silentSamples + n, 1 << 30);
    sourceHeard.store (silentSamples < (int) (2.0 * rate), std::memory_order_relaxed);
}

void SpaceModule::processBypassed()
{
    for (int b = 0; b < SpaceDsp::numBands; ++b)
        dsp.shownCut[(size_t) b].store (0.0f, std::memory_order_relaxed);
}

namespace
{
    // The spectrum from 20 Hz to 20 kHz: the source's level per band (bars, up from the floor where it starts to cut)
    // and this track's dip right now (the curve, from 0 dB down). The range outside Low / High is shaded.
    class SpacePicture : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
    {
    public:
        SpacePicture (SpaceModule& m, juce::AudioProcessorValueTreeState& s, juce::Colour c) : module (m), state (s), colour (c)
        {
            setTooltip ("Bars: how loud the source on the sidechain is in each band right now. Curve: how far this track "
                        "dips there. Shaded: outside Low and High, where it never dips.");
            startTimerHz (30);
        }

        void paint (juce::Graphics& g) override
        {
            auto v = [this] (const char* id) { return state.getRawParameterValue (id)->load(); };
            const bool isOn = v (SpaceModule::ids::on) > 0.5f;
            const float maxCut = v (SpaceModule::ids::amount) * v (SpaceModule::ids::range);
            const auto& dsp = module.getDsp();

            auto r = getLocalBounds().toFloat();
            g.setColour (palette::background);
            g.fillRoundedRectangle (r, 8.0f);
            auto plot = r.reduced (14.0f, 12.0f);
            g.setColour (palette::textDim);
            g.setFont (DieslLookAndFeel::font (11.5f, true));
            g.drawText ("SOURCE AND THE ROOM IT GETS", plot.removeFromTop (16.0f), juce::Justification::left);
            plot.removeFromBottom (14.0f);

            const float bottomDb = -24.0f;
            auto xFor = [&] (float hz) { return plot.getX() + plot.getWidth() * std::log (hz / 20.0f) / std::log (1000.0f); };
            auto yForCut = [&] (float db) { return plot.getY() + plot.getHeight() * db / bottomDb; };

            // Grid: frequencies and dB.
            g.setFont (DieslLookAndFeel::font (10.5f));
            for (float hz : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
            {
                g.setColour (palette::outline.withAlpha (0.5f));
                g.drawVerticalLine ((int) xFor (hz), plot.getY(), plot.getBottom());
                g.setColour (palette::textDim.withAlpha (0.7f));
                g.drawText (params::formatHz (hz, 0), juce::Rectangle<float> (xFor (hz) - 25.0f, plot.getBottom() + 1.0f, 50.0f, 12.0f),
                            juce::Justification::centred);
            }
            for (float db : { -6.0f, -12.0f, -18.0f })
            {
                g.setColour (palette::outline.withAlpha (0.4f));
                g.drawHorizontalLine ((int) yForCut (db), plot.getX(), plot.getRight());
                g.setColour (palette::textDim.withAlpha (0.7f));
                g.drawText (juce::String ((int) db) + " dB", juce::Rectangle<float> (plot.getX() + 2.0f, yForCut (db) + 1.0f, 44.0f, 12.0f),
                            juce::Justification::left);
            }

            // Outside Low / High.
            g.setColour (juce::Colours::black.withAlpha (0.35f));
            g.fillRect (plot.withRight (xFor (v (SpaceModule::ids::low))));
            g.fillRect (plot.withLeft (xFor (v (SpaceModule::ids::high))));

            // The source per band: a bar from the bottom, full height where it asks for the whole cut.
            float cuts[SpaceDsp::numBands];
            const float barW = plot.getWidth() / (float) SpaceDsp::numBands * 0.55f;
            for (int b = 0; b < SpaceDsp::numBands; ++b)
            {
                cuts[b] = dsp.shownCut[(size_t) b].load (std::memory_order_relaxed);
                const float amount = std::clamp ((dsp.shownKey[(size_t) b].load (std::memory_order_relaxed) - SpaceDsp::floorDb) / SpaceDsp::kneeDb, 0.0f, 1.0f);
                if (amount <= 0.0f)
                    continue;
                const float x = xFor (SpaceDsp::bandHz (b));
                g.setColour (colour.withRotatedHue (0.45f).withAlpha (isOn ? 0.45f : 0.2f));
                g.fillRoundedRectangle (juce::Rectangle<float> (x - barW * 0.5f, plot.getBottom() - plot.getHeight() * amount * 0.9f, barW,
                                                                plot.getHeight() * amount * 0.9f),
                                        2.0f);
            }

            // The deepest dip Amount x Range allows, dashed.
            g.setColour (colour.withAlpha (0.4f));
            const float limit[] { 5.0f, 4.0f };
            juce::Path limitLine;
            limitLine.startNewSubPath (plot.getX(), yForCut (-maxCut));
            limitLine.lineTo (plot.getRight(), yForCut (-maxCut));
            juce::Path dashed;
            juce::PathStrokeType (1.0f).createDashedStroke (dashed, limitLine, limit, 2);
            g.fillPath (dashed);

            // The dip right now.
            juce::Path curve, fill;
            for (int i = 0; i <= 200; ++i)
            {
                const float hz = 20.0f * std::pow (1000.0f, (float) i / 200.0f);
                const float db = std::max (bottomDb, SpaceDsp::responseDb (hz, cuts, module.getSampleRate(), dsp.getOverlap()));
                const juce::Point<float> p (xFor (hz), yForCut (std::min (0.0f, db)));
                i == 0 ? curve.startNewSubPath (p) : curve.lineTo (p);
            }
            fill = curve;
            fill.lineTo (plot.getRight(), plot.getY());
            fill.lineTo (plot.getX(), plot.getY());
            fill.closeSubPath();
            g.setColour (colour.withAlpha (isOn ? 0.2f : 0.08f));
            g.fillPath (fill);
            g.setColour (colour.withAlpha (isOn ? 1.0f : 0.35f));
            g.strokePath (curve, juce::PathStrokeType (2.0f));

            if (! module.sourceHeard.load())
            {
                g.setColour (palette::textDim);
                g.setFont (DieslLookAndFeel::font (13.0f));
                g.drawFittedText ("No source on the sidechain. Send the vocal (or the kick) to this plugin's channels 3/4:\n"
                                  "in Reaper, Side > Make room (Diesl Space), or a send from that track to this one, into channels 3/4.",
                                  plot.reduced (20.0f, 0.0f).toNearestInt(), juce::Justification::centred, 3);
            }
        }

    private:
        void timerCallback() override { repaint(); }
        SpaceModule& module;
        juce::AudioProcessorValueTreeState& state;
        juce::Colour colour;
    };
} // namespace

std::unique_ptr<juce::Component> SpaceModule::createPage (juce::AudioProcessorValueTreeState& state)
{
    auto page = std::make_unique<ModulePage> (state, *this);
    page->addPicture (std::make_unique<SpacePicture> (*this, state, juce::Colour (info.colour)), -1);
    page->addKnob (ids::amount, "Amount");
    page->addKnob (ids::range, "Range");
    page->addKnob (ids::speed, "Speed");
    page->addKnob (ids::low, "Low");
    page->addKnob (ids::high, "High");
    return page;
}

std::vector<FactoryBlockPreset> SpaceModule::getFactoryPresets() const
{
    auto p = [] (float amount, float range, float speed, float low, float high) {
        return std::vector<std::pair<const char*, float>> { { ids::amount, amount }, { ids::range, range }, { ids::speed, speed }, { ids::low, low }, { ids::high, high } };
    };
    return {
        { "Guitars under vocal", p (0.6f, 8.0f, 150.0f, 150.0f, 10000.0f), "Mix", "vocal on 3/4, guitar bus keeps its body" },
        { "Keys and synths under vocal", p (0.6f, 9.0f, 180.0f, 200.0f, 12000.0f), "Mix", "pads and keys around the voice" },
        { "Music under voice-over", p (0.8f, 12.0f, 250.0f, 80.0f, 12000.0f), "Mix", "speech stays clear, music stays up" },
        { "Bass under kick", p (0.8f, 9.0f, 80.0f, 30.0f, 250.0f), "Drums", "kick on 3/4, only the lows dip" },
        { "Reverb under vocal", p (0.7f, 10.0f, 200.0f, 100.0f, 16000.0f), "Mix", "on a reverb return: the tail clears the words" },
        { "Gentle room", p (0.3f, 6.0f, 200.0f, 40.0f, 16000.0f), "Mix", "a touch of space, hardly heard" },
    };
}

} // namespace diesl
