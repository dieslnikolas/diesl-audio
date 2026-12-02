#include "MixModule.h"

#include "shared/core/Spectrum.h"
#include "shared/ui/ModulePage.h"

#include <map>

namespace diesl
{

const ModuleInfo MixModule::info {
    "Mix Overview", "MIX", "Diesl Mix",
    "The whole mix on the master: each group's level, share and spectrum, where they clash, a gain and tilt per group, a dip "
    "where two clash, a tilt of the whole mix and the master limiter.",
    ids::on, 0xff6fa8f5
};

juce::StringArray MixModule::dipGroupNames()
{
    return { "Dip Drums", "Dip Bass", "Dip Guitars", "Dip Vox" };
}

juce::StringArray MixModule::sourceNames()
{
    return { "Buses 3-10", "Tagged tracks" };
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
    for (auto [id, name] : { std::pair { ids::drums, "Mix Drums" }, std::pair { ids::bass, "Mix Bass" },
                             std::pair { ids::guitars, "Mix Guitars" }, std::pair { ids::vox, "Mix Vox" } })
        addFloat (layout, id, name, Range (-24.0f, 6.0f, 0.1f), 0.0f, formatDb);
    for (auto [id, name] : { std::pair { ids::drumsTilt, "Mix Drums Tilt" }, std::pair { ids::bassTilt, "Mix Bass Tilt" },
                             std::pair { ids::guitarsTilt, "Mix Guitars Tilt" }, std::pair { ids::voxTilt, "Mix Vox Tilt" },
                             std::pair { ids::tilt, "Mix Tilt" } })
        addFloat (layout, id, name, Range (-6.0f, 6.0f, 0.1f), 0.0f, formatDb);
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ids::dipGroup, 1 }, "Mix Dip Group", dipGroupNames(), 2));
    addFloat (layout, ids::dipFreq, "Mix Dip Freq", skewed (60.0f, 12000.0f, 1000.0f), 2500.0f, formatHz);
    addFloat (layout, ids::dipDepth, "Mix Dip", Range (-12.0f, 0.0f, 0.1f), 0.0f, formatDb);
    addFloat (layout, ids::input, "Mix Input", Range (-12.0f, 24.0f, 0.1f), 0.0f, formatDb);
    addFloat (layout, ids::ceiling, "Mix Ceiling", Range (-12.0f, 0.0f, 0.1f), -1.0f, formatDb);
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ids::source, 1 }, "Mix Groups From", sourceNames(), 0));
}

juce::String MixModule::getHelp (const juce::String& id) const
{
    static const std::map<juce::String, juce::String> texts {
        { ids::drums, "The drum bus (channels 3/4) in the mix. In Reaper: the master track with 10 channels, the bus's master "
                      "send moved from 1/2 to 3/4 (5/6, 7/8, 9/10 for the others), or the group counts twice." },
        { ids::bass, "The bass (channels 5/6) in the mix." },
        { ids::guitars, "The guitar bus (channels 7/8) in the mix." },
        { ids::vox, "The vocals (channels 9/10) in the mix." },
        { ids::drumsTilt, "Tilts the drums around 1 kHz: up is brighter (more cymbals, less boom), down is darker." },
        { ids::bassTilt, "Tilts the bass around 1 kHz: up brings out the pick and string noise, down makes it rounder." },
        { ids::guitarsTilt, "Tilts the guitars around 1 kHz: down tames fizz and makes room for the vocal, up adds bite." },
        { ids::voxTilt, "Tilts the vocals around 1 kHz: up is airier and clearer, down is warmer." },
        { ids::tilt, "Tilts the whole mix around 1 kHz before the limiter: up is brighter, down is darker. "
                     "+2 dB is about +1 dB in the highs and -1 dB in the lows." },
        { ids::dipFreq, "Where the dip cuts. Dip the clash (on the spectrum, when two groups clash) sets it, and the group, to the worst clash." },
        { ids::dipDepth, "How deep the dip cuts the chosen group at its frequency, so the other group comes through there. "
                         "0 dB: no dip." },
        { ids::input, "Gain into the master limiter: this sets how loud the song is. More Input, more limiting, louder." },
        { ids::ceiling, "Highest level the song reaches. -1 dB leaves room for the conversion to MP3 and streaming." },
        { ids::source, "Where the groups come from. Buses 3-10: the group buses routed to this plugin's channels. Tagged "
                       "tracks: every Diesl plugin whose group (in its top bar) is Drums, Bass, Guitars or Vox; the tracks "
                       "stay on the master as they are, and each group's gain is set on its tracks. Tilt and dip need the buses." },
    };
    const auto it = texts.find (id);
    return it != texts.end() ? it->second : juce::String();
}

void MixModule::attach (juce::AudioProcessorValueTreeState& s)
{
    enable = param (s, ids::on);
    gains = { param (s, ids::drums), param (s, ids::bass), param (s, ids::guitars), param (s, ids::vox) };
    tilts = { param (s, ids::drumsTilt), param (s, ids::bassTilt), param (s, ids::guitarsTilt), param (s, ids::voxTilt) };
    tilt = param (s, ids::tilt);
    dipGroup = param (s, ids::dipGroup);
    dipFreq = param (s, ids::dipFreq);
    dipDepth = param (s, ids::dipDepth);
    input = param (s, ids::input);
    ceiling = param (s, ids::ceiling);
    source = param (s, ids::source);
    startTimerHz (MixTags::resendTicks);
}

void MixModule::tick()
{
    std::array<float, MixLanes::groups> db {};
    for (int g = 0; g < MixLanes::groups; ++g)
        db[(size_t) g] = gains[(size_t) g] != nullptr ? gains[(size_t) g]->load() : 0.0f;
    tags.update (db, isOn() && usesTags());
}

void MixModule::process (float* const* channels, int numChannels, int numSamples)
{
    // With tagged tracks the group gains go to the tracks themselves; anything still on 3-10 is summed as it is.
    const bool tagged = usesTags();
    MixBus::Settings s;
    for (int g = 0; g < MixLanes::groups && ! tagged; ++g)
    {
        s.groupDb[(size_t) g] = val (gains[(size_t) g]);
        s.groupTiltDb[(size_t) g] = val (tilts[(size_t) g]);
    }
    s.tiltDb = val (tilt);
    s.dipGroup = juce::jlimit (0, MixLanes::groups - 1, (int) val (dipGroup));
    s.dipHz = val (dipFreq);
    s.dipDb = tagged ? 0.0f : val (dipDepth);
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

    void setParameter (juce::AudioProcessorValueTreeState& state, const char* id, float value)
    {
        if (auto* p = state.getParameter (id))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 (value));
            p->endChangeGesture();
        }
    }

    // Every lane's spectrum on top of each other, with the bands where two of them fight shaded red, and the worst
    // clash spelled out; the dip, when on, as a line in its group's colour. Without anything on 3-10 it says how to
    // route the groups.
    class MixSpectrum : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
    {
    public:
        MixSpectrum (MixModule& m, juce::AudioProcessorValueTreeState& s) : module (m), state (s)
        {
            setTooltip ("Each group's spectrum (pink-noise flat: a line that slopes down is dark). Red bands: two groups "
                        "about as loud at the same frequencies; one of them should give way there (Dip the clash).");
            for (auto& tap : module.getBus().taps)
                tap.active = true;
            for (auto& s : smooth)
                s.fill (SpectrumAnalyser<bands>::floorDb);
            dipButton.setTooltip ("Points the dip at the worst clash: the group that should give way, at its frequency "
                                  "(3 dB deep unless it already cuts)");
            dipButton.setColour (juce::TextButton::buttonColourId, palette::danger.withAlpha (0.3f));
            dipButton.setColour (juce::TextButton::textColourOffId, palette::text);
            dipButton.onClick = [this] { dipWorstClash(); };
            addChildComponent (dipButton);
            startTimerHz (15);
        }

        ~MixSpectrum() override
        {
            for (auto& tap : module.getBus().taps)
                tap.active = false;
        }

        // Points the dip at the worst clash: the group that should give way, at its frequency, 3 dB deep unless it
        // already cuts. Does nothing without a clash.
        void dipWorstClash()
        {
            const int b = clashes.worstBand, group = clashes.groupToDip (b);
            if (group < 0)
                return;
            setParameter (state, MixModule::ids::dipGroup, (float) group);
            setParameter (state, MixModule::ids::dipFreq, bandHz (b));
            if (state.getRawParameterValue (MixModule::ids::dipDepth)->load() > -0.5f)
                setParameter (state, MixModule::ids::dipDepth, -3.0f);
        }

        void resized() override
        {
            dipButton.setBounds (getLocalBounds().reduced (16, 12).removeFromTop (22).removeFromRight (110));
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
                if (! present[(size_t) l])
                    continue;
                juce::Path p;
                for (int b = 0; b < bands; ++b)
                {
                    const float x = area.getX() + bandW * ((float) b + 0.5f), y = yFor (smooth[(size_t) l][(size_t) b]);
                    b == 0 ? p.startNewSubPath (x, y) : p.lineTo (x, y);
                }
                g.setColour (MixModule::laneColour (l).withAlpha (0.95f));
                g.strokePath (p, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved));
            }

            if (const float depth = state.getRawParameterValue (MixModule::ids::dipDepth)->load(); depth < -0.05f)
            {
                const int lane = 1 + juce::jlimit (0, MixLanes::groups - 1, (int) state.getRawParameterValue (MixModule::ids::dipGroup)->load());
                const float x = xFor (state.getRawParameterValue (MixModule::ids::dipFreq)->load());
                g.setColour (MixModule::laneColour (lane));
                const float dashes[] { 4.0f, 3.0f };
                g.drawDashedLine (juce::Line<float> (x, area.getY(), x, area.getBottom()), dashes, 2, 1.5f);
                g.setFont (DieslLookAndFeel::font (10.5f, true));
                g.drawText ("dip " + juce::String (MixLanes::name (lane)) + " " + juce::String (depth, 1) + " dB",
                            juce::Rectangle<float> (x + 4.0f, area.getY() + 2.0f, 140.0f, 14.0f), juce::Justification::centredLeft);
            }

            auto row = legend;
            g.setFont (DieslLookAndFeel::font (12.0f, true));
            for (int l = 0; l < MixLanes::count; ++l)
            {
                const juce::String name = MixLanes::name (l);
                auto cell = row.removeFromLeft (84.0f);
                g.setColour (MixModule::laneColour (l).withAlpha (level[(size_t) l] > -70.0f ? 1.0f : 0.3f));
                g.fillRoundedRectangle (cell.removeFromLeft (12.0f).withSizeKeepingCentre (12.0f, 4.0f), 2.0f);
                cell.removeFromLeft (6.0f);
                g.drawText (name, cell, juce::Justification::centredLeft);
            }
            if (dipButton.isVisible())
                row.removeFromRight (122.0f);
            g.setColour (palette::text);
            g.drawText (message(), row, juce::Justification::centredRight);
        }

    private:
        juce::String message() const
        {
            if (module.usesTags())
            {
                if (module.getTags().trackCount() == 0)
                    return "No tagged tracks: pick a group (Drums, Bass, ...) in a Diesl plugin's top bar";
            }
            else if (module.getBus().groupChannelsSeen.load() == 0)
                return "No groups on 3-10: route the group buses to the plugin's channels (hover a group knob)";
            if (const int b = clashes.worstBand; b >= 0)
                return juce::String (MixLanes::name (clashes.first[(size_t) b])) + " and " + MixLanes::name (clashes.second[(size_t) b])
                       + " clash around " + hzText (bandHz (b)) + (module.usesTags() ? ": turn one down" : ": turn one down, or dip one there");
            return "No clashes";
        }

        void timerCallback() override
        {
            auto& bus = module.getBus();
            // With tagged tracks the groups' levels and spectra come from the registry, the rest from the bus.
            const bool tagged = module.usesTags();
            for (int l = 0; l < MixLanes::count; ++l)
                level[(size_t) l] = tagged && l > 0 ? module.getTags().lane (l - 1).levelDb : bus.levelDb[(size_t) l].load();
            for (int l = 0; l < MixLanes::count; ++l)
                present[(size_t) l] = level[(size_t) l] > -70.0f;
            topDb = -60.0f;
            std::array<float, bands> fresh {};
            for (int l = 0; l < MixLanes::count; ++l)
            {
                if (level[(size_t) l] > -70.0f)
                {
                    if (tagged && l > 0)
                        MixTags::resample (module.getTags().lane (l - 1).spectrumDb, fresh);
                    else
                    {
                        bus.taps[(size_t) l].read (samples.data(), SpectrumAnalyser<bands>::size);
                        analyser.analyse (samples.data(), sampleRate(), fresh);
                    }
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
            dipButton.setVisible (clashes.worstBand >= 0 && ! tagged); // the dip needs the buses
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
        juce::AudioProcessorValueTreeState& state;
        SpectrumAnalyser<bands> analyser;
        std::array<float, SpectrumAnalyser<bands>::size> samples {};
        std::array<std::array<float, bands>, MixLanes::count> smooth {};
        std::array<float, MixLanes::count> level {};
        std::array<bool, MixLanes::count> present {};
        MixClashes<bands> clashes;
        juce::TextButton dipButton { "Dip the clash" };
        float topDb = -60.0f;
    };

    // One row per lane: its level as a bar, the peak, and its share of the mix; then the output and the limiter.
    class MixLevels : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
    {
    public:
        explicit MixLevels (MixModule& m) : module (m)
        {
            peakDb.fill (-100.0f);
            setTooltip ("Each group's level (RMS, the bar; the tick is the peak) and its share of the mix's energy; with "
                        "tagged tracks, the tracks in each group. OUT: the song after the limiter, and how much the limiter takes off.");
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
            for (int l = 0; l < MixLanes::count; ++l)
                if (level[(size_t) l] > -70.0f)
                    total += std::pow (10.0, level[(size_t) l] / 10.0);

            for (int i = 0; i <= MixLanes::count; ++i)
            {
                auto row = area.removeFromTop (rowH).reduced (0.0f, 2.0f);
                const bool out = i == MixLanes::count;
                const juce::Colour c = out ? juce::Colour (MixModule::info.colour) : MixModule::laneColour (i);
                const float lvl = out ? outLevel : level[(size_t) i], pk = out ? outPeakDb : peakDb[(size_t) i];
                const juce::String name = out ? "OUT" : MixLanes::name (i);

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
                const bool fromTags = tagged && ! out && i > 0; // the registry has no peak
                if (lvl > -70.0f && ! fromTags)
                {
                    g.setColour (palette::text);
                    g.fillRect (juce::Rectangle<float> (xFor (pk) - 1.0f, bar.getY(), 2.0f, bar.getHeight()));
                }
                if (fromTags)
                {
                    g.setFont (DieslLookAndFeel::font (11.0f, true));
                    g.setColour (palette::text);
                    g.drawFittedText (tracks[(size_t) i].isEmpty() ? juce::String ("no tagged tracks") : tracks[(size_t) i],
                                      bar.toNearestInt().reduced (6, 0), juce::Justification::centredLeft, 1, 1.0f);
                }

                g.setFont (DieslLookAndFeel::font (11.5f));
                g.setColour (palette::textDim);
                juce::String text = lvl <= -70.0f ? juce::String ("silent")
                                  : fromTags     ? juce::String (lvl, 1) + " dB RMS"
                                                 : juce::String (lvl, 1) + " dB RMS   peak " + juce::String (pk, 1);
                if (out)
                    text += "   limiter " + juce::String (module.getBus().getReduction(), 1) + " dB";
                else if (lvl > -70.0f && total > 0.0)
                    text += "   " + juce::String (juce::roundToInt (100.0 * std::pow (10.0, lvl / 10.0) / total)) + " %";
                g.drawText (text, right.withTrimmedLeft (12.0f), juce::Justification::centredLeft);
            }
        }

    private:
        void timerCallback() override
        {
            auto& bus = module.getBus();
            tagged = module.usesTags();
            for (int l = 0; l < MixLanes::count; ++l)
            {
                level[(size_t) l] = bus.levelDb[(size_t) l].load();
                const float p = gainToDb (bus.peak[(size_t) l].exchange (0.0f));
                peakDb[(size_t) l] = std::max (p, peakDb[(size_t) l] - 0.5f);
                if (tagged && l > 0)
                {
                    const auto& lane = module.getTags().lane (l - 1);
                    level[(size_t) l] = lane.levelDb;
                    juce::StringArray names;
                    for (auto& t : lane.tracks)
                        names.add (t.name);
                    tracks[(size_t) l] = names.joinIntoString (", ");
                }
            }
            outLevel = bus.outLevelDb.load();
            outPeakDb = std::max (gainToDb (bus.outPeak.exchange (0.0f)), outPeakDb - 0.5f);
            repaint();
        }

        MixModule& module;
        std::array<float, MixLanes::count> level {}, peakDb {};
        std::array<juce::String, MixLanes::count> tracks;
        float outLevel = -100.0f, outPeakDb = -100.0f;
        bool tagged = false;
    };
} // namespace

std::unique_ptr<juce::Component> MixModule::createPage (juce::AudioProcessorValueTreeState& state)
{
    auto page = std::make_unique<ModulePage> (state, *this);
    page->addPicture (std::make_unique<MixSpectrum> (*this, state), -1);
    page->addPicture (std::make_unique<MixLevels> (*this), 170);
    page->addChoice (ids::source, sourceNames(), "Where the groups come from: the buses on 3-10, or the Diesl plugins tagged with a group");
    page->addChoice (ids::dipGroup, dipGroupNames(), "Which group the dip cuts");
    page->addKnob (ids::drums, "Drums");
    page->addKnob (ids::bass, "Bass");
    page->addKnob (ids::guitars, "Guitars");
    page->addKnob (ids::vox, "Vox");
    page->addKnob (ids::drumsTilt, "Drums tilt");
    page->addKnob (ids::bassTilt, "Bass tilt");
    page->addKnob (ids::guitarsTilt, "Gtr tilt");
    page->addKnob (ids::voxTilt, "Vox tilt");
    page->addKnob (ids::dipFreq, "Dip at");
    page->addKnob (ids::dipDepth, "Dip");
    page->addKnob (ids::tilt, "Mix tilt");
    page->addKnob (ids::input, "Input");
    page->addKnob (ids::ceiling, "Ceiling");
    return page;
}

std::vector<FactoryBlockPreset> MixModule::getFactoryPresets() const
{
    return {
        { "Master -1 dB", { { ids::ceiling, -1.0f } }, "Master", "groups summed, no moves, safe ceiling" },
        { "Master loud", { { ids::input, 4.0f }, { ids::ceiling, -1.0f } }, "Master", "punk, rock, -9 LUFS area" },
        { "Vocal forward", { { ids::vox, 1.5f }, { ids::guitars, -1.0f } }, "Master", "the voice a step ahead" },
        { "Vocal space", { { ids::vox, 1.0f }, { ids::voxTilt, 1.5f }, { ids::guitarsTilt, -1.0f }, { ids::dipGroup, 2.0f },
                           { ids::dipFreq, 2500.0f }, { ids::dipDepth, -3.0f } },
          "Master", "guitars give way to the voice around 2.5 kHz" },
    };
}

} // namespace diesl
