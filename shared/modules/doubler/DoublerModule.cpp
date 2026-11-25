#include "DoublerModule.h"

#include "shared/ui/ModulePage.h"

#include <map>

namespace diesl
{

const ModuleInfo DoublerModule::info {
    "Doubler", "DOUBLE", "Diesl Doubler",
    "Turns one take into a wide double-tracked pair. Works best on rhythm parts and backing vocals.",
    ids::on, 0xffff6fae
};

void DoublerModule::addParameters (juce::AudioProcessorValueTreeState::ParameterLayout& layout) const
{
    using namespace params;
    addBool (layout, ids::on, "Doubler On", false);
    addFloat (layout, ids::mix, "Double Mix", Range (0.0f, 1.0f), 0.7f, formatPercent);
    addFloat (layout, ids::width, "Double Width", Range (0.0f, 1.0f), 1.0f, formatPercent);
    addFloat (layout, ids::spread, "Double Spread", skewed (5.0f, 40.0f, 15.0f), 16.0f, formatMs);
    addFloat (layout, ids::humanize, "Double Humanize", Range (0.0f, 1.0f), 0.5f, formatPercent);
    if (returnAvailable)
        addBool (layout, ids::wetOnly, "Double Return", false);
}

juce::String DoublerModule::help (const juce::String& id)
{
    static const std::map<juce::String, juce::String> texts {
        { ids::mix, "How loud the doubled copies are. 100 % sounds like two guitarists left and right." },
        { ids::wetOnly, "Return: only the doubles, no dry sound. For an ADT track that the original sends to." },
        { ids::width, "How far apart the copies are spread left and right." },
        { ids::spread, "Time gap between the copies. Short is tight, long sounds looser." },
        { ids::humanize, "How much the copies drift in timing and pitch, like a real second take." },
    };
    const auto it = texts.find (id);
    return it != texts.end() ? it->second : juce::String();
}

void DoublerModule::attach (juce::AudioProcessorValueTreeState& s)
{
    enable = param (s, ids::on);
    mix = param (s, ids::mix);
    width = param (s, ids::width);
    spread = param (s, ids::spread);
    humanize = param (s, ids::humanize);
    wetOnly = s.getRawParameterValue (ids::wetOnly);
}

void DoublerModule::prepare (double sampleRate, int maxBlock, int)
{
    doubler.prepare (sampleRate);
    mono.assign ((size_t) maxBlock, 0.0f);
}

void DoublerModule::process (float* const* channels, int numChannels, int n)
{
    if (numChannels < 2)
        return;
    // The doubler reads the mono sound while it writes both sides; a stereo input is summed first.
    for (int i = 0; i < n; ++i)
        mono[(size_t) i] = 0.5f * (channels[0][i] + channels[1][i]);
    doubler.process (mono.data(), channels[0], channels[1], n, val (mix), val (width), val (spread), val (humanize));
    // Return: take the dry voice (1 - 0.35 mix on both sides) off again.
    if (wetOnly != nullptr && wetOnly->load() > 0.5f)
    {
        const float dry = 1.0f - 0.35f * val (mix);
        for (int i = 0; i < n; ++i)
        {
            channels[0][i] -= dry * mono[(size_t) i];
            channels[1][i] -= dry * mono[(size_t) i];
        }
    }
}

namespace
{
// Left: the stage from above - your guitar in the middle, the two doubles left and right as far out as
// Width puts them, as big as Double makes them. Right: their timing against your note, live, with a fading
// trail that shows how much Humanize lets them wander.
class DoublerPicture : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    DoublerPicture (DoublerModule& m, juce::AudioProcessorValueTreeState& s, juce::Colour c) : module (m), state (s), colour (c)
    {
        setTooltip ("Left: where the sound sits - you in the middle, the two doubles left and right. "
                    "Right: how late each double plays after you, live; the trail shows the timing drift (Humanize).");
        for (auto& h : history)
            h.fill (-1.0f);
        startTimerHz (30);
    }

    void paint (juce::Graphics& g) override
    {
        auto v = [this] (const char* id) { return state.getRawParameterValue (id)->load(); };
        const float mix = v (DoublerModule::ids::mix), width = v (DoublerModule::ids::width);
        const bool isOn = v (DoublerModule::ids::on) > 0.5f;

        auto r = getLocalBounds().toFloat();
        auto stage = r.removeFromLeft (r.getWidth() * 0.42f);
        r.removeFromLeft (12.0f);
        for (auto box : { stage, r })
        {
            g.setColour (palette::background);
            g.fillRoundedRectangle (box, 8.0f);
        }

        // Stage: listener at the bottom, an arc of positions from hard left to hard right.
        auto s = stage.reduced (16.0f, 14.0f);
        const juce::Point<float> listener (s.getCentreX(), s.getBottom() - 6.0f);
        const float radius = std::min (s.getWidth() * 0.46f, s.getHeight() - 20.0f);
        juce::Path arc;
        arc.addCentredArc (listener.x, listener.y, radius, radius, 0.0f, -1.3f, 1.3f, true);
        g.setColour (palette::outline);
        g.strokePath (arc, juce::PathStrokeType (1.2f));
        g.setColour (palette::textDim);
        g.fillEllipse (juce::Rectangle<float> (8.0f, 8.0f).withCentre (listener));

        auto drawVoice = [&] (float pan, float gain, juce::Colour c, const char* label) {
            const float angle = pan * 1.3f;
            const auto pos = listener.getPointOnCircumference (radius, angle);
            const float dotSize = 10.0f + 16.0f * gain;
            juce::Path dot;
            dot.addEllipse (juce::Rectangle<float> (dotSize, dotSize).withCentre (pos));
            if (isOn)
                juce::DropShadow (c.withAlpha (0.7f), 12, {}).drawForPath (g, dot);
            g.setColour (c.withAlpha (isOn ? 1.0f : 0.35f));
            g.fillPath (dot);
            g.setColour (palette::textDim);
            g.setFont (DieslLookAndFeel::font (11.0f, true));
            g.drawText (label, juce::Rectangle<float> (70.0f, 14.0f).withCentre (pos.translated (0.0f, -dotSize * 0.5f - 10.0f)),
                        juce::Justification::centred);
        };
        drawVoice (0.0f, 1.0f - 0.35f * mix, palette::text, "YOU");
        drawVoice (-(0.25f + 0.75f * width), mix, colour, "DOUBLE L");
        drawVoice (0.25f + 0.75f * width, mix, colour.withRotatedHue (0.08f), "DOUBLE R");

        // Timing lanes: 0..45 ms.
        auto t = r.reduced (14.0f, 12.0f);
        t.removeFromTop (14.0f);
        g.setColour (palette::textDim);
        g.setFont (DieslLookAndFeel::font (11.5f, true));
        g.drawText ("HOW LATE THE DOUBLES PLAY", r.reduced (14.0f, 8.0f).withHeight (14.0f), juce::Justification::topLeft);
        const auto labels = t.removeFromLeft (72.0f);
        auto xFor = [&] (float ms) { return t.getX() + t.getWidth() * juce::jlimit (0.0f, 45.0f, ms) / 45.0f; };
        g.setFont (DieslLookAndFeel::font (11.0f));
        for (float ms : { 0.0f, 10.0f, 20.0f, 30.0f, 40.0f })
        {
            g.setColour (palette::outline.withAlpha (0.5f));
            g.drawVerticalLine ((int) xFor (ms), t.getY(), t.getBottom() - 14.0f);
            g.setColour (palette::textDim.withAlpha (0.7f));
            g.drawText (juce::String ((int) ms) + " ms", juce::Rectangle<float> (xFor (ms) + 3.0f, t.getBottom() - 13.0f, 50.0f, 12.0f),
                        juce::Justification::left);
        }
        const float laneH = (t.getHeight() - 16.0f) / 3.0f;
        const char* names[] { "YOU", "DOUBLE L", "DOUBLE R" };
        for (int lane = 0; lane < 3; ++lane)
        {
            const float y = t.getY() + laneH * ((float) lane + 0.5f);
            g.setColour (palette::textDim);
            g.drawText (names[lane], juce::Rectangle<float> (labels.getX(), y - 7.0f, 70.0f, 14.0f), juce::Justification::left);
            const auto c = lane == 0 ? palette::text : (lane == 1 ? colour : colour.withRotatedHue (0.08f));
            if (lane == 0)
            {
                g.setColour (c);
                g.fillRoundedRectangle (juce::Rectangle<float> (4.0f, laneH * 0.6f).withCentre ({ xFor (0.0f) + 2.0f, y }), 2.0f);
                continue;
            }
            const auto& h = history[(size_t) (lane - 1)];
            for (int i = 0; i < trail; ++i)
            {
                const float ms = h[(size_t) ((pos + i) % trail)];
                if (ms < 0.0f)
                    continue;
                const float age = (float) i / (float) trail; // 0 = oldest
                g.setColour (c.withAlpha ((isOn ? 0.6f : 0.2f) * age * age));
                g.fillEllipse (juce::Rectangle<float> (4.0f, 4.0f).withCentre ({ xFor (ms), y }));
            }
            const float now = h[(size_t) ((pos + trail - 1) % trail)];
            if (now >= 0.0f)
            {
                juce::Path mark;
                mark.addRoundedRectangle (juce::Rectangle<float> (4.0f, laneH * 0.6f).withCentre ({ xFor (now), y }), 2.0f);
                if (isOn)
                    juce::DropShadow (c.withAlpha (0.8f), 10, {}).drawForPath (g, mark);
                g.setColour (c.withAlpha (isOn ? 1.0f : 0.35f));
                g.fillPath (mark);
            }
        }
    }

private:
    static constexpr int trail = 90;

    void timerCallback() override
    {
        for (int k = 0; k < 2; ++k)
            history[(size_t) k][(size_t) pos] = module.getDoubleDelayMs (k);
        pos = (pos + 1) % trail;
        repaint();
    }

    DoublerModule& module;
    juce::AudioProcessorValueTreeState& state;
    juce::Colour colour;
    std::array<std::array<float, trail>, 2> history {};
    int pos = 0;
};

} // namespace

std::unique_ptr<juce::Component> DoublerModule::createPage (juce::AudioProcessorValueTreeState& state)
{
    auto page = std::make_unique<ModulePage> (state, *this);
    page->addPicture (std::make_unique<DoublerPicture> (*this, state, juce::Colour (info.colour)), 190);
    page->addKnob (ids::mix, "Double");
    page->addKnob (ids::width, "Width");
    page->addKnob (ids::spread, "Spread");
    page->addKnob (ids::humanize, "Humanize");
    if (state.getParameter (ids::wetOnly) != nullptr)
        page->addSwitch (ids::wetOnly, "Return", "Only the doubles, no dry sound: for an ADT track fed by a send");
    return page;
}

std::vector<FactoryBlockPreset> DoublerModule::getFactoryPresets() const
{
    return {
        { "Backing width", { { ids::mix, 0.3f }, { ids::width, 1.0f }, { ids::spread, 25 }, { ids::humanize, 0.6f } }, "Vox", "backing bus, wider" },

        { "Tight double", { { ids::mix, 0.8f }, { ids::width, 1.0f }, { ids::spread, 10 }, { ids::humanize, 0.25f } }, "Guitar", "rhythm, punk walls" },
        { "Loose double", { { ids::mix, 0.7f }, { ids::width, 1.0f }, { ids::spread, 25 }, { ids::humanize, 0.8f } }, "Guitar", "big indie chords" },
        { "Subtle widen", { { ids::mix, 0.4f }, { ids::width, 0.6f }, { ids::spread, 14 }, { ids::humanize, 0.4f } }, "Guitar", "cleans, a touch of width" },
        { "Vocal double", { { ids::mix, 0.5f }, { ids::width, 0.8f }, { ids::spread, 18 }, { ids::humanize, 0.6f } },
          "Vox", "choruses, backing vocals" },
    };
}

} // namespace diesl
