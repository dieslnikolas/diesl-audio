#include "MixModule.h"

#include "shared/core/Spectrum.h"
#include "shared/ui/ModulePage.h"

#include <map>

namespace diesl
{

const ModuleInfo MixModule::info {
    "Mix Overview", "MIX", "Diesl Mix",
    "The whole mix on the master: each group's level, share and spectrum, where they clash, a gain per group, tilt and the master limiter.",
    ids::on, 0xff6fa8f5
};

const juce::StringArray& MixModule::modeNames()
{
    static const juce::StringArray names { "Sum", "Watch" };
    return names;
}

juce::Colour MixModule::laneColour (int lane)
{
    static constexpr juce::uint32 colours[MixLanes::count] { 0xff9aa0aa, 0xfff5a524, 0xff9b7bf0, 0xff3ec9b6, 0xfff06fb0 };
    return juce::Colour (colours[std::clamp (lane, 0, MixLanes::count - 1)]);
}

void MixModule::addParameters (juce::AudioProcessorValueTreeState::ParameterLayout& layout) const
{
    using namespace params;
    addBool (layout, ids::on, "Mix On", true);
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ids::mode, 1 }, "Mix Mode", modeNames(), 0));
    for (auto [id, name] : { std::pair { ids::drums, "Mix Drums" }, std::pair { ids::bass, "Mix Bass" },
                             std::pair { ids::guitars, "Mix Guitars" }, std::pair { ids::vox, "Mix Vox" } })
        addFloat (layout, id, name, Range (-24.0f, 6.0f, 0.1f), 0.0f, formatDb);
    addFloat (layout, ids::tilt, "Mix Tilt", Range (-6.0f, 6.0f, 0.1f), 0.0f, formatDb);
    addFloat (layout, ids::input, "Mix Input", Range (-12.0f, 24.0f, 0.1f), 0.0f, formatDb);
    addFloat (layout, ids::ceiling, "Mix Ceiling", Range (-12.0f, 0.0f, 0.1f), -1.0f, formatDb);
}

juce::String MixModule::getHelp (const juce::String& id) const
{
    static const std::map<juce::String, juce::String> texts {
        { ids::mode, "Sum: the group buses go only to the plugin's channels 3-10 (in Reaper: the bus's master send on 3/4, 5/6, "
                     "7/8 or 9/10, the master track with 10 channels) and it mixes them in, so the group knobs steer them. "
                     "Watch: the groups are already in 1/2 (a mix bus with sends to 3-10); it only measures them." },
        { ids::drums, "The drum bus (channels 3/4) in the mix. Sum mode only." },
        { ids::bass, "The bass (channels 5/6) in the mix. Sum mode only." },
        { ids::guitars, "The guitar bus (channels 7/8) in the mix. Sum mode only." },
        { ids::vox, "The vocals (channels 9/10) in the mix. Sum mode only." },
        { ids::tilt, "The whole song brighter (+) or darker (-): half of it as a boost above 1 kHz, half as a cut below, gently." },
        { ids::input, "Gain into the master limiter: this sets how loud the song is. More Input, more limiting, louder." },
        { ids::ceiling, "Highest level the song reaches. -1 dB leaves room for the conversion to MP3 and streaming." },
    };
    const auto it = texts.find (id);
    return it != texts.end() ? it->second : juce::String();
}

void MixModule::attach (juce::AudioProcessorValueTreeState& s)
{
    enable = param (s, ids::on);
    mode = param (s, ids::mode);
    gains = { param (s, ids::drums), param (s, ids::bass), param (s, ids::guitars), param (s, ids::vox) };
    tilt = param (s, ids::tilt);
    input = param (s, ids::input);
    ceiling = param (s, ids::ceiling);
}

void MixModule::process (float* const* channels, int numChannels, int numSamples)
{
    MixBus::Settings s;
    for (int g = 0; g < MixLanes::groups; ++g)
        s.groupDb[(size_t) g] = val (gains[(size_t) g]);
    s.sum = isSum();
    s.tiltDb = val (tilt);
    s.inputDb = val (input);
    s.ceilingDb = val (ceiling);
    bus.process (channels[0], numChannels > 1 ? channels[1] : nullptr, numSamples, groups, groupChannels, s);
}

namespace
{
    constexpr int bands = 48;
    constexpr float minHz = 20.0f, maxHz = 20000.0f;

    float bandHz (int b) { return minHz * std::pow (maxHz / minHz, ((float) b + 0.5f) / (float) bands); }

    juce::String hzText (float hz)
    {
        return hz >= 1000.0f ? juce::String (hz / 1000.0f, hz >= 10000.0f ? 0 : 1) + " kHz" : juce::String (juce::roundToInt (hz)) + " Hz";
    }

    // Lanes the page counts as playing: heard in the last second, and in Watch mode not the main input (it holds the
    // groups as well, so it would clash with each of them).
    std::array<bool, MixLanes::count> presentLanes (MixModule& m, const std::array<float, MixLanes::count>& level)
    {
        std::array<bool, MixLanes::count> present {};
        for (int l = 0; l < MixLanes::count; ++l)
            present[(size_t) l] = level[(size_t) l] > -70.0f && (l > 0 || m.isSum());
        return present;
    }

    // Every lane's spectrum on top of each other, with the bands where two of them fight shaded red, and the worst
    // clash spelled out. Without anything on 3-10 it says how to route the groups.
    class MixSpectrum : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
    {
    public:
        explicit MixSpectrum (MixModule& m) : module (m)
        {
            setTooltip ("Each group's spectrum (pink-noise flat: a line that slopes down is dark). Red bands: two groups "
                        "about as loud at the same frequencies; one of them should give way there.");
            for (auto& tap : module.getBus().taps)
                tap.active = true;
            for (auto& s : smooth)
                s.fill (SpectrumAnalyser<bands>::floorDb);
            startTimerHz (15);
        }

        ~MixSpectrum() override
        {
            for (auto& tap : module.getBus().taps)
                tap.active = false;
        }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            g.setColour (palette::background);
            g.fillRoundedRectangle (r, 8.0f);
            auto area = r.reduced (16.0f, 14.0f);
            auto legend = area.removeFromTop (18.0f);
            area.removeFromTop (6.0f);
            auto footer = area.removeFromBottom (18.0f);

            const auto xFor = [&] (float hz) { return area.getX() + area.getWidth() * std::log (hz / minHz) / std::log (maxHz / minHz); };
            const float top = std::ceil (topDb / 6.0f) * 6.0f + 6.0f, range = 72.0f;
            const auto yFor = [&] (float db) { return area.getY() + area.getHeight() * juce::jlimit (0.0f, 1.0f, (top - db) / range); };

            g.setFont (DieslLookAndFeel::font (10.5f));
            for (float hz : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
            {
                g.setColour (palette::outline.withAlpha (0.6f));
                g.drawVerticalLine ((int) xFor (hz), area.getY(), area.getBottom());
                g.setColour (palette::textDim);
                g.drawText (hzText (hz), juce::Rectangle<float> (xFor (hz) - 30.0f, footer.getY(), 60.0f, footer.getHeight()), juce::Justification::centred);
            }

            const float bandW = area.getWidth() / (float) bands;
            for (int b = 0; b < bands; ++b)
                if (const float a = clashes.amount[(size_t) b]; a > 0.25f)
                {
                    g.setColour (palette::danger.withAlpha (0.08f + 0.3f * a));
                    g.fillRect (juce::Rectangle<float> (area.getX() + bandW * (float) b, area.getY(), bandW + 0.5f, area.getHeight()));
                }

            for (int l = 0; l < MixLanes::count; ++l)
            {
                if (! present[(size_t) l] && ! (l == 0 && ! module.isSum() && level[0] > -70.0f))
                    continue;
                juce::Path p;
                for (int b = 0; b < bands; ++b)
                {
                    const float x = area.getX() + bandW * ((float) b + 0.5f), y = yFor (smooth[(size_t) l][(size_t) b]);
                    b == 0 ? p.startNewSubPath (x, y) : p.lineTo (x, y);
                }
                // Watch mode: the main input is the whole mix, drawn as a dim backdrop.
                const bool backdrop = l == 0 && ! module.isSum();
                g.setColour (MixModule::laneColour (l).withAlpha (backdrop ? 0.35f : 0.95f));
                g.strokePath (p, juce::PathStrokeType (backdrop ? 1.2f : 2.0f, juce::PathStrokeType::curved));
            }

            auto row = legend;
            g.setFont (DieslLookAndFeel::font (12.0f, true));
            for (int l = 0; l < MixLanes::count; ++l)
            {
                const juce::String name = l == 0 && ! module.isSum() ? "Mix" : MixLanes::name (l);
                auto cell = row.removeFromLeft (84.0f);
                g.setColour (MixModule::laneColour (l).withAlpha (level[(size_t) l] > -70.0f ? 1.0f : 0.3f));
                g.fillRoundedRectangle (cell.removeFromLeft (12.0f).withSizeKeepingCentre (12.0f, 4.0f), 2.0f);
                cell.removeFromLeft (6.0f);
                g.drawText (name, cell, juce::Justification::centredLeft);
            }
            g.setColour (palette::text);
            g.drawText (message(), row, juce::Justification::centredRight);
        }

    private:
        juce::String message() const
        {
            if (module.getBus().groupChannelsSeen.load() == 0)
                return "No groups on 3-10: route the group buses to the plugin's channels (hover the mode)";
            if (const int b = clashes.worstBand; b >= 0)
                return juce::String (MixLanes::name (clashes.first[(size_t) b])) + " and " + MixLanes::name (clashes.second[(size_t) b])
                       + " clash around " + hzText (bandHz (b)) + ": turn one down, or cut it there";
            return "No clashes";
        }

        void timerCallback() override
        {
            auto& bus = module.getBus();
            for (int l = 0; l < MixLanes::count; ++l)
                level[(size_t) l] = bus.levelDb[(size_t) l].load();
            present = presentLanes (module, level);
            topDb = -60.0f;
            std::array<float, bands> fresh {};
            for (int l = 0; l < MixLanes::count; ++l)
            {
                if (level[(size_t) l] > -70.0f)
                {
                    bus.taps[(size_t) l].read (samples.data(), SpectrumAnalyser<bands>::size);
                    analyser.analyse (samples.data(), sampleRate(), fresh);
                    for (int b = 0; b < bands; ++b)
                        smooth[(size_t) l][(size_t) b] = 0.6f * smooth[(size_t) l][(size_t) b] + 0.4f * fresh[(size_t) b];
                }
                else
                    smooth[(size_t) l].fill (SpectrumAnalyser<bands>::floorDb);
                if (level[(size_t) l] > -70.0f)
                    for (float v : smooth[(size_t) l])
                        topDb = std::max (topDb, v);
            }
            clashes = MixClashes<bands>::find (smooth, present);
            repaint();
        }

        double sampleRate() const
        {
            if (auto* editor = findParentComponentOfClass<juce::AudioProcessorEditor>())
                if (const double sr = editor->getAudioProcessor()->getSampleRate(); sr > 0.0)
                    return sr;
            return 48000.0;
        }

        MixModule& module;
        SpectrumAnalyser<bands> analyser;
        std::array<float, SpectrumAnalyser<bands>::size> samples {};
        std::array<std::array<float, bands>, MixLanes::count> smooth {};
        std::array<float, MixLanes::count> level {};
        std::array<bool, MixLanes::count> present {};
        MixClashes<bands> clashes;
        float topDb = -60.0f;
    };

    // One row per lane: its level as a bar, the peak, and its share of the mix; then the output and the limiter.
    class MixLevels : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
    {
    public:
        explicit MixLevels (MixModule& m) : module (m)
        {
            peakDb.fill (-100.0f);
            setTooltip ("Each group's level (RMS, the bar; the tick is the peak) and its share of the mix's energy. "
                        "OUT: the song after the limiter, and how much the limiter takes off.");
            startTimerHz (30);
        }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            g.setColour (palette::background);
            g.fillRoundedRectangle (r, 8.0f);
            auto area = r.reduced (16.0f, 10.0f);
            const float rowH = area.getHeight() / (float) (MixLanes::count + 1);

            double total = 0.0;
            for (int l = (module.isSum() ? 0 : 1); l < MixLanes::count; ++l)
                if (level[(size_t) l] > -70.0f)
                    total += std::pow (10.0, level[(size_t) l] / 10.0);

            for (int i = 0; i <= MixLanes::count; ++i)
            {
                auto row = area.removeFromTop (rowH).reduced (0.0f, 2.0f);
                const bool out = i == MixLanes::count;
                const juce::Colour c = out ? juce::Colour (MixModule::info.colour) : MixModule::laneColour (i);
                const float lvl = out ? outLevel : level[(size_t) i], pk = out ? outPeakDb : peakDb[(size_t) i];
                const juce::String name = out ? "OUT" : (i == 0 && ! module.isSum() ? "Mix" : MixLanes::name (i));

                g.setFont (DieslLookAndFeel::font (12.0f, true));
                g.setColour (lvl > -70.0f ? c : palette::textDim);
                g.drawText (name, row.removeFromLeft (70.0f), juce::Justification::centredLeft);
                auto right = row.removeFromRight (230.0f);
                auto bar = row.reduced (0.0f, row.getHeight() * 0.25f);
                const auto xFor = [&] (float db) { return bar.getX() + bar.getWidth() * juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f); };
                g.setColour (palette::panelRaised);
                g.fillRoundedRectangle (bar, 2.0f);
                g.setColour (c.withAlpha (0.8f));
                g.fillRoundedRectangle (bar.withRight (xFor (lvl)), 2.0f);
                if (lvl > -70.0f)
                {
                    g.setColour (palette::text);
                    g.fillRect (juce::Rectangle<float> (xFor (pk) - 1.0f, bar.getY(), 2.0f, bar.getHeight()));
                }

                g.setFont (DieslLookAndFeel::font (11.5f));
                g.setColour (palette::textDim);
                juce::String text = lvl > -70.0f ? juce::String (lvl, 1) + " dB RMS   peak " + juce::String (pk, 1) : juce::String ("silent");
                if (out)
                    text += "   limiter " + juce::String (module.getBus().getReduction(), 1) + " dB";
                else if (lvl > -70.0f && total > 0.0 && (i > 0 || module.isSum()))
                    text += "   " + juce::String (juce::roundToInt (100.0 * std::pow (10.0, lvl / 10.0) / total)) + " %";
                g.drawText (text, right.withTrimmedLeft (12.0f), juce::Justification::centredLeft);
            }
        }

    private:
        void timerCallback() override
        {
            auto& bus = module.getBus();
            for (int l = 0; l < MixLanes::count; ++l)
            {
                level[(size_t) l] = bus.levelDb[(size_t) l].load();
                const float p = gainToDb (bus.peak[(size_t) l].exchange (0.0f));
                peakDb[(size_t) l] = std::max (p, peakDb[(size_t) l] - 0.5f);
            }
            outLevel = bus.outLevelDb.load();
            outPeakDb = std::max (gainToDb (bus.outPeak.exchange (0.0f)), outPeakDb - 0.5f);
            repaint();
        }

        MixModule& module;
        std::array<float, MixLanes::count> level {}, peakDb {};
        float outLevel = -100.0f, outPeakDb = -100.0f;
    };
} // namespace

std::unique_ptr<juce::Component> MixModule::createPage (juce::AudioProcessorValueTreeState& state)
{
    auto page = std::make_unique<ModulePage> (state, *this);
    page->addPicture (std::make_unique<MixSpectrum> (*this), -1);
    page->addPicture (std::make_unique<MixLevels> (*this), 170);
    page->addChoice (ids::mode, modeNames(), "Sum: the groups reach the master only through here (their knobs work). Watch: only measures.");
    page->addKnob (ids::drums, "Drums");
    page->addKnob (ids::bass, "Bass");
    page->addKnob (ids::guitars, "Guitars");
    page->addKnob (ids::vox, "Vox");
    page->addKnob (ids::tilt, "Tilt");
    page->addKnob (ids::input, "Input");
    page->addKnob (ids::ceiling, "Ceiling");
    return page;
}

std::vector<FactoryBlockPreset> MixModule::getFactoryPresets() const
{
    return {
        { "Master -1 dB", { { ids::ceiling, -1.0f } }, "Master", "groups summed, no moves, safe ceiling" },
        { "Master loud", { { ids::input, 4.0f }, { ids::ceiling, -1.0f } }, "Master", "punk, rock, -9 LUFS area" },
        { "Vocal forward", { { ids::vox, 1.5f }, { ids::guitars, -1.0f }, { ids::tilt, 0.5f } }, "Master", "the voice a step ahead" },
        { "Watch only", { { ids::mode, 1.0f }, { ids::ceiling, 0.0f } }, "Master", "measures, changes nothing below 0 dB" },
    };
}

} // namespace diesl
