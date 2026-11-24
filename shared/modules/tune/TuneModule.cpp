#include "TuneModule.h"

#include "shared/ui/ModulePage.h"

#include <map>

namespace diesl
{

const ModuleInfo TuneModule::info {
    "Tune", "TUNE", "Diesl Tune",
    "Pitch correction: pulls the voice to the notes of the key. Gentle and natural, or the hard robotic snap at Speed 0.",
    ids::on, 0xffff9f43
};

const juce::StringArray& TuneModule::keyNames()
{
    static const juce::StringArray names { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return names;
}

const juce::StringArray& TuneModule::scaleNames()
{
    static const juce::StringArray names { "Chromatic", "Major", "Minor", "Pentatonic major", "Pentatonic minor", "Blues",
                                           "Harmonic minor", "Dorian" };
    return names;
}

int TuneModule::scaleMask (int s)
{
    // Bit n = n semitones above the key.
    static const int masks[] {
        0xFFF,                                                        // chromatic
        (1 << 0) | (1 << 2) | (1 << 4) | (1 << 5) | (1 << 7) | (1 << 9) | (1 << 11), // major
        (1 << 0) | (1 << 2) | (1 << 3) | (1 << 5) | (1 << 7) | (1 << 8) | (1 << 10), // natural minor
        (1 << 0) | (1 << 2) | (1 << 4) | (1 << 7) | (1 << 9),        // pentatonic major
        (1 << 0) | (1 << 3) | (1 << 5) | (1 << 7) | (1 << 10),       // pentatonic minor
        (1 << 0) | (1 << 3) | (1 << 5) | (1 << 6) | (1 << 7) | (1 << 10), // blues
        (1 << 0) | (1 << 2) | (1 << 3) | (1 << 5) | (1 << 7) | (1 << 8) | (1 << 11), // harmonic minor
        (1 << 0) | (1 << 2) | (1 << 3) | (1 << 5) | (1 << 7) | (1 << 9) | (1 << 10), // dorian
    };
    return masks[juce::jlimit (0, (int) std::size (masks) - 1, s)];
}

int TuneModule::nearestNote (double midi, int k, int s)
{
    const int mask = scaleMask (s);
    const int centre = (int) std::lround (midi);
    int best = centre;
    double bestDistance = 1.0e9;
    for (int n = centre - 6; n <= centre + 6; ++n)
        if ((mask >> (((n - k) % 12 + 12) % 12)) & 1)
            if (const double d = std::abs (midi - n); d < bestDistance)
            {
                bestDistance = d;
                best = n;
            }
    return best;
}

void TuneModule::addParameters (juce::AudioProcessorValueTreeState::ParameterLayout& layout) const
{
    using namespace params;
    addBool (layout, ids::on, "Tune On", false);
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ids::key, 1 }, "Tune Key", keyNames(), 0));
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ids::scale, 1 }, "Tune Scale", scaleNames(), 0));
    addFloat (layout, ids::speed, "Tune Speed", skewed (0.0f, 400.0f, 40.0f), 25.0f, formatMs);
    addFloat (layout, ids::amount, "Tune Amount", Range (0.0f, 1.0f), 1.0f, formatPercent);
}

juce::String TuneModule::help (const juce::String& id)
{
    static const std::map<juce::String, juce::String> texts {
        { ids::key, "The key of the song (the Key button in the Nikous toolbar sets it from the detected key)." },
        { ids::scale, "Which notes the voice may land on. Chromatic: every semitone, safe for any song. Major / Minor: "
                      "only the notes of the key, tighter but wrong notes jump to a neighbour." },
        { ids::speed, "How fast the voice is pulled onto the note. 0 ms is the hard robotic snap (T-Pain); 15-40 ms is "
                      "tight but natural; 80 ms and more lets vibrato and slides through." },
        { ids::amount, "How much of the way to the note it goes. Below 100 % the voice stays a bit off, more human." },
    };
    const auto it = texts.find (id);
    return it != texts.end() ? it->second : juce::String();
}

void TuneModule::attach (juce::AudioProcessorValueTreeState& s)
{
    enable = param (s, ids::on);
    key = param (s, ids::key);
    scale = param (s, ids::scale);
    speed = param (s, ids::speed);
    amount = param (s, ids::amount);
}

void TuneModule::prepare (double sampleRate, int maxBlock, int)
{
    rate = sampleRate;
    tracker.prepare (sampleRate);
    for (auto& s : shifters)
    {
        s.prepare (sampleRate, maxBlock);
        s.setFast (true); // corrections are small: the fast shifter is clean there and keeps the latency at ~3 ms
    }
    alignSamples = tracker.lagSamples();
    for (auto& a : align)
        a.assign ((size_t) alignSamples + 1, 0.0f);
    latency = shifters[0].latencySamples() + alignSamples;
    mono.assign ((size_t) maxBlock, 0.0f);
    reset();
}

void TuneModule::reset()
{
    tracker.reset();
    for (auto& s : shifters)
        s.reset();
    note = -1;
    unvoicedHops = 0;
    correction = 0.0;
    for (auto& a : align)
        std::fill (a.begin(), a.end(), 0.0f);
    alignWrite = 0;
}

void TuneModule::process (float* const* channels, int numChannels, int n)
{
    numChannels = std::min (numChannels, maxChannels);
    const int size = alignSamples + 1;
    for (int i = 0; i < n; ++i)
    {
        float s = 0.0f;
        for (int c = 0; c < numChannels; ++c)
        {
            // Analysis gets the sound now; the shifter gets it alignSamples later.
            const float x = channels[c][i];
            s += x;
            auto& a = align[(size_t) c];
            a[(size_t) alignWrite] = x;
            channels[c][i] = a[(size_t) ((alignWrite + 1) % size)];
        }
        alignWrite = (alignWrite + 1) % size;
        mono[(size_t) i] = s / (float) numChannels;
    }

    const int k = juce::jlimit (0, 11, (int) val (key));
    const int sc = (int) val (scale);
    const double amt = val (amount);
    const double hopMs = 1000.0 * tracker.hopSamples() / rate;
    const double speedMs = val (speed);
    const double follow = speedMs < 0.5 ? 1.0 : 1.0 - std::exp (-hopMs / speedMs);

    // Sub-blocks of at most one hop: the correction moves once per pitch estimate.
    constexpr int sub = 64;
    for (int start = 0; start < n; start += sub)
    {
        const int len = std::min (sub, n - start);
        if (tracker.push (mono.data() + start, len))
        {
            const double sung = tracker.midi();
            double wanted = 0.0;
            if (sung > 0.0)
            {
                unvoicedHops = 0;
                // Stay on the note until the voice is clearly closer to another one (no flutter between two).
                if (note < 0 || std::abs (sung - note) > 0.65)
                    note = nearestNote (sung, k, sc);
                wanted = (note - sung) * amt;
            }
            else if (++unvoicedHops > 3)
                note = -1; // a breath or an S: let the correction go, start fresh on the next note
            else
                wanted = correction; // short gaps (consonants) keep it
            correction += follow * (wanted - correction);

            const int w = historyWrite.load (std::memory_order_relaxed);
            history[(size_t) w].sung.store ((float) sung, std::memory_order_relaxed);
            history[(size_t) w].target.store (sung > 0.0 && note >= 0 ? (float) note : -1.0f, std::memory_order_relaxed);
            history[(size_t) w].out.store (sung > 0.0 ? (float) (sung + correction) : -1.0f, std::memory_order_relaxed);
            historyWrite.store ((w + 1) % historySize, std::memory_order_release);
        }
        for (int c = 0; c < numChannels; ++c)
            shifters[(size_t) c].process (channels[c] + start, len, (float) correction, 1.0f, false, 0.0f, 20000.0f);
    }
}

namespace
{
    // Graillon-style picture: the sung pitch (thin) and where it is pulled to (bright), the allowed notes as lanes.
    class TunePicture : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
    {
    public:
        TunePicture (TuneModule& m, juce::AudioProcessorValueTreeState& s, juce::Colour c) : module (m), state (s), colour (c)
        {
            setTooltip ("The thin line is the pitch you sing, the bright one where Tune puts it; the light rows are the notes "
                        "of the key and scale. Note names on the left.");
            startTimerHz (30);
        }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            g.setColour (palette::background);
            g.fillRoundedRectangle (r, 8.0f);
            auto area = r.reduced (12.0f, 10.0f);
            auto labels = area.removeFromLeft (34.0f);

            // Follow the voice: the view spans an octave and a half around the recent pitch.
            float lo = 1.0e9f, hi = -1.0e9f;
            const int w = module.historyWrite.load (std::memory_order_acquire);
            for (int i = 0; i < TuneModule::historySize; ++i)
                if (const float v = module.history[(size_t) i].sung.load (std::memory_order_relaxed); v > 0.0f)
                {
                    lo = std::min (lo, v);
                    hi = std::max (hi, v);
                }
            const float mid = lo < hi ? 0.5f * (lo + hi) : 57.0f;
            centre += 0.1f * (mid - centre);
            const float top = centre + 9.0f, bottom = centre - 9.0f;
            auto yFor = [&] (float midi) { return juce::jmap (midi, bottom, top, area.getBottom(), area.getY()); };

            const int k = (int) state.getRawParameterValue (TuneModule::ids::key)->load();
            const int mask = TuneModule::scaleMask ((int) state.getRawParameterValue (TuneModule::ids::scale)->load());
            g.setFont (DieslLookAndFeel::font (10.5f));
            for (int n = (int) std::floor (bottom); n <= (int) std::ceil (top); ++n)
            {
                const bool allowed = (mask >> (((n - k) % 12 + 12) % 12)) & 1;
                const float y = yFor ((float) n);
                g.setColour (allowed ? palette::panelRaised.brighter (0.1f) : palette::outline.withAlpha (0.25f));
                g.fillRect (juce::Rectangle<float> (area.getX(), y - (allowed ? 1.0f : 0.5f), area.getWidth(), allowed ? 2.0f : 1.0f));
                if (allowed && y > area.getY() + 4.0f && y < area.getBottom() - 4.0f)
                {
                    g.setColour (palette::textDim);
                    g.drawText (TuneModule::keyNames()[((n % 12) + 12) % 12] + juce::String (n / 12 - 1),
                                juce::Rectangle<float> (labels.getX(), y - 7.0f, 32.0f, 14.0f), juce::Justification::left);
                }
            }

            auto line = [&] (auto getter, juce::Colour c, float thickness) {
                juce::Path p;
                bool open = false;
                for (int i = 0; i < TuneModule::historySize; ++i)
                {
                    const auto& pt = module.history[(size_t) ((w + i) % TuneModule::historySize)];
                    const float v = getter (pt);
                    const float x = area.getX() + area.getWidth() * (float) i / (float) (TuneModule::historySize - 1);
                    if (v <= 0.0f)
                    {
                        open = false;
                        continue;
                    }
                    open ? p.lineTo (x, yFor (v)) : p.startNewSubPath (x, yFor (v));
                    open = true;
                }
                g.setColour (c);
                g.strokePath (p, juce::PathStrokeType (thickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            };
            line ([] (const TuneModule::Point& p) { return p.sung.load (std::memory_order_relaxed); }, palette::textDim, 1.2f);
            line ([] (const TuneModule::Point& p) { return p.out.load (std::memory_order_relaxed); }, colour, 2.2f);
        }

    private:
        void timerCallback() override { repaint(); }

        TuneModule& module;
        juce::AudioProcessorValueTreeState& state;
        juce::Colour colour;
        float centre = 57.0f;
    };
} // namespace

std::unique_ptr<juce::Component> TuneModule::createPage (juce::AudioProcessorValueTreeState& state)
{
    auto page = std::make_unique<ModulePage> (state, *this);
    page->addPicture (std::make_unique<TunePicture> (*this, state, juce::Colour (info.colour)), 190);
    page->addChoice (ids::key, keyNames(), "The key of the song");
    page->addChoice (ids::scale, scaleNames(), "Which notes the voice may land on");
    page->addKnob (ids::speed, "Speed");
    page->addKnob (ids::amount, "Amount");
    return page;
}

std::vector<FactoryBlockPreset> TuneModule::getFactoryPresets() const
{
    return {
        { "Gentle (any key)", { { ids::scale, 0 }, { ids::speed, 60 }, { ids::amount, 0.8f } }, "Vox", "natural, safe on any song" },
        { "Tight pop", { { ids::scale, 0 }, { ids::speed, 20 }, { ids::amount, 1.0f } }, "Vox", "pop, polished, still human" },
        { "Hard tune", { { ids::scale, 0 }, { ids::speed, 0 }, { ids::amount, 1.0f } }, "Vox", "the robotic T-Pain snap" },
        { "In key, natural", { { ids::scale, 1 }, { ids::speed, 40 }, { ids::amount, 0.9f } }, "Vox", "set Key first, major" },
        { "In key, hard", { { ids::scale, 1 }, { ids::speed, 0 }, { ids::amount, 1.0f } }, "Vox", "set Key first, robotic" },
        { "Slow, keeps vibrato", { { ids::scale, 0 }, { ids::speed, 150 }, { ids::amount, 0.7f } }, "Vox", "ballads, long notes" },
    };
}

} // namespace diesl
