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
    // The interval on a ladder of semitones: your note in the middle, the shifted voice above or below it (as big
    // as Dry / Wet makes it), the glide from one to the other, the name of the interval and how dark Tone makes it.
    class PitchPicture : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
    {
    public:
        PitchPicture (juce::AudioProcessorValueTreeState& s, juce::Colour c) : state (s), colour (c)
        {
            setTooltip ("Your note (white) and the shifted voice (colour), on a ladder of semitones: an octave is 12 steps. The curve "
                        "shows the Glide from your note to the new one; the bar under the name is how much of each you hear.");
            startTimerHz (10);
        }

        static juce::String intervalName (int st)
        {
            static const char* names[13] { "Unison", "Minor second", "Major second", "Minor third", "Major third", "Fourth", "Tritone",
                                           "Fifth", "Minor sixth", "Major sixth", "Minor seventh", "Major seventh", "Octave" };
            const auto name = juce::String (names[std::min (12, std::abs (st))]);
            return st == 0 ? name : name + (st > 0 ? " up" : " down");
        }

        void paint (juce::Graphics& g) override
        {
            auto v = [this] (const char* id) { return state.getRawParameterValue (id)->load(); };
            const int st = juce::roundToInt (v (PitchModule::ids::semitones));
            const float mix = v (PitchModule::ids::mix), glide = v (PitchModule::ids::glide), tone = v (PitchModule::ids::tone);
            const bool isOn = v (PitchModule::ids::on) > 0.5f;
            auto r = getLocalBounds().toFloat();
            g.setColour (palette::background);
            g.fillRoundedRectangle (r, 8.0f);
            auto area = r.reduced (16.0f, 12.0f);
            auto side = area.removeFromRight (area.getWidth() * 0.34f);

            // Ladder: -12..+12 semitones, octaves and fifths marked.
            auto yFor = [&] (float s) { return area.getCentreY() - s / 12.5f * area.getHeight() * 0.5f; };
            g.setFont (DieslLookAndFeel::font (10.5f));
            for (int s = -12; s <= 12; ++s)
            {
                const bool strong = s % 12 == 0, fifth = std::abs (s) == 7 || std::abs (s) == 5;
                g.setColour (palette::outline.withAlpha (strong ? 0.9f : (fifth ? 0.6f : 0.25f)));
                g.drawHorizontalLine ((int) yFor ((float) s), area.getX() + 40.0f, area.getRight() - 10.0f);
                if (strong || fifth)
                {
                    g.setColour (palette::textDim.withAlpha (0.7f));
                    g.drawText ((s > 0 ? "+" : "") + juce::String (s), juce::Rectangle<float> (area.getX(), yFor ((float) s) - 6.0f, 34.0f, 12.0f),
                                juce::Justification::right);
                }
            }
            const float x0 = area.getX() + 60.0f, x1 = area.getX() + area.getWidth() * 0.45f, x2 = area.getRight() - 14.0f;
            // Your note, then the glide to the shifted one (longer glide = slower curve).
            g.setColour (palette::text.withAlpha (isOn ? 1.0f : 0.4f));
            g.fillRoundedRectangle (juce::Rectangle<float> (x0, yFor (0.0f) - 4.0f, x2 - x0, 8.0f).withWidth ((x2 - x0) * (1.0f - 0.5f * mix)), 4.0f);
            juce::Path path;
            const float glideW = (x2 - x1) * juce::jlimit (0.03f, 1.0f, glide / 1000.0f);
            path.startNewSubPath (x0, yFor (0.0f));
            path.lineTo (x1, yFor (0.0f));
            path.cubicTo (x1 + glideW * 0.5f, yFor (0.0f), x1 + glideW * 0.5f, yFor ((float) st), x1 + glideW, yFor ((float) st));
            path.lineTo (x2, yFor ((float) st));
            juce::Path stroke;
            juce::PathStrokeType (4.0f + 8.0f * mix, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createStrokedPath (stroke, path);
            const auto c = colour.interpolatedWith (palette::background, juce::jlimit (0.0f, 0.6f, (20000.0f - tone) / 30000.0f));
            if (isOn)
                juce::DropShadow (c.withAlpha (0.6f), 12, {}).drawForPath (g, stroke);
            g.setColour (c.withAlpha (isOn ? 0.95f : 0.3f));
            g.fillPath (stroke);

            // The name, the balance and the tone.
            side.removeFromLeft (12.0f);
            g.setColour (palette::text);
            g.setFont (DieslLookAndFeel::font (22.0f, true));
            g.drawFittedText (intervalName (st), side.removeFromTop (60.0f).toNearestInt(), juce::Justification::bottomLeft, 2);
            g.setColour (palette::textDim);
            g.setFont (DieslLookAndFeel::font (12.0f));
            g.drawText ((st > 0 ? "+" : "") + juce::String (st) + " semitones", side.removeFromTop (20.0f), juce::Justification::left);
            side.removeFromTop (14.0f);
            auto bar = side.removeFromTop (10.0f);
            g.setColour (palette::text.withAlpha (0.8f));
            g.fillRoundedRectangle (bar, 4.0f);
            g.setColour (colour);
            g.fillRoundedRectangle (bar.withTrimmedLeft (bar.getWidth() * (1.0f - mix)), 4.0f);
            g.setColour (palette::textDim);
            g.setFont (DieslLookAndFeel::font (11.0f, true));
            g.drawText ("DRY", side.removeFromTop (16.0f), juce::Justification::left);
            g.drawText ("SHIFTED", side.withHeight (0.0f).withY (bar.getBottom()).withHeight (16.0f), juce::Justification::right);
            side.removeFromTop (8.0f);
            g.drawText (tone >= 19900.0f ? juce::String ("TONE OPEN") : "TONE " + juce::String (tone / 1000.0f, 1) + " kHz",
                        side.removeFromTop (16.0f), juce::Justification::left);
            g.drawText ("GLIDE " + juce::String (juce::roundToInt (glide)) + " ms", side.removeFromTop (16.0f), juce::Justification::left);
        }

    private:
        void timerCallback() override { repaint(); }
        juce::AudioProcessorValueTreeState& state;
        juce::Colour colour;
    };

    class PitchPage : public ModulePage
    {
    public:
        PitchPage (juce::AudioProcessorValueTreeState& s, PitchModule& m) : ModulePage (s, m)
        {
            addPicture (std::make_unique<PitchPicture> (s, juce::Colour (PitchModule::info.colour)), 200);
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
