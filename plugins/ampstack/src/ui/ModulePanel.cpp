#include "ModulePanel.h"

#include "../SoundKit.h"

#include <map>

namespace ampstack
{

// --- Amp capture info ------------------------------------------------------------------------------

// What the loaded capture is: its place in a pack, the rate it was trained at, its stored loudness (what
// Normalise does with it), its input calibration, and a meter of how hard the guitar hits it.
class ModulePanel::AmpInfo : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    AmpInfo (AmpStackProcessor& p, juce::Colour c) : processor (p), colour (c)
    {
        setTooltip ("About the loaded capture. The bar is the level going into it (after Input): "
                    "a hotter signal drives the capture harder, like turning up the guitar into a real amp.");
        startTimerHz (20);
    }

    void paint (juce::Graphics& g) override
    {
        const auto info = processor.getAmpInfo();
        const auto pack = processor.getAmpPack();
        const auto file = processor.getModelStatus().file;
        const bool normalise = processor.getState().getRawParameterValue (ids::ampNormalise)->load() > 0.5f;

        auto r = getLocalBounds().toFloat();
        g.setColour (palette::background);
        g.fillRoundedRectangle (r, 8.0f);
        auto area = r.reduced (16.0f, 12.0f);
        auto meterArea = area.removeFromBottom (34.0f);
        area.removeFromBottom (8.0f);

        auto khz = [] (double hz) {
            const bool whole = std::abs (hz - std::round (hz / 1000.0) * 1000.0) < 1.0;
            return juce::String (hz / 1000.0, whole ? 0 : 1) + " kHz";
        };
        struct Cell
        {
            juce::String title, value, detail;
        };
        Cell cells[4] { { "GAIN STEP", "Single capture", "no pack of gain steps" }, { "TRAINED AT", "-", {} },
                        { "LOUDNESS", "-", {} }, { "INPUT CALIBRATION", "-", {} } };
        // A single capture says what it is: an amp head (the speaker comes from CAB) or a full rig (cabinet inside).
        if (info.loaded && ! pack.isPack())
            cells[0] = processor.isAmpFullRig() ? Cell { "CAPTURE", "Full rig", "cabinet inside, CAB not needed" }
                                                : Cell { "CAPTURE", "Amp head", "the speaker comes from CAB" };
        if (pack.isPack())
            cells[0] = { "GAIN STEP", juce::String (pack.index + 1) + " of " + juce::String (pack.files.size()),
                         Library::packStepName (file.getFileNameWithoutExtension()) };
        if (info.loaded)
        {
            const double host = processor.getSampleRate();
            cells[1].value = khz (info.trainedRate);
            if (host <= 0.0 || std::abs (host - info.trainedRate) < 0.5)
                cells[1].detail = "same as the session";
            else if (std::abs (info.runRate - info.trainedRate) < 0.5)
                cells[1].detail = "resampled to " + khz (host);
            else
                cells[1].detail = "runs at " + khz (host) + " (low latency)";

            const bool hasLoudness = ! std::isnan (info.loudnessDb);
            cells[2].value = hasLoudness ? juce::String (info.loudnessDb, 1) + " dB" : juce::String ("not in the file");
            if (! normalise)
                cells[2].detail = "Normalise is off";
            else if (! hasLoudness)
                cells[2].detail = "Normalise leaves it";
            else
                cells[2].detail = "Normalise: " + juce::String (info.normalisationDb >= 0.0f ? "+" : "") + juce::String (info.normalisationDb, 1) + " dB";

            const bool calibrated = ! std::isnan (info.inputLevelDbu);
            cells[3].value = calibrated ? "0 dBFS = " + juce::String (info.inputLevelDbu, 1) + " dBu" : juce::String ("not calibrated");
            cells[3].detail = calibrated ? "interface level of the capture" : "the file does not say";
        }

        const float cellW = area.getWidth() / 4.0f;
        for (int i = 0; i < 4; ++i)
        {
            auto cell = area.removeFromLeft (cellW).withTrimmedLeft (i == 0 ? 0.0f : 12.0f).withTrimmedRight (4.0f);
            if (i > 0)
            {
                g.setColour (palette::outline);
                g.drawVerticalLine ((int) cell.getX() - 8, cell.getY() + 4.0f, cell.getBottom() - 4.0f);
            }
            g.setColour (palette::textDim);
            g.setFont (DieslLookAndFeel::font (11.5f, true));
            g.drawText (cells[i].title, cell.removeFromTop (16.0f), juce::Justification::left, true);
            g.setColour (info.loaded ? palette::text : palette::textDim);
            g.setFont (DieslLookAndFeel::font (17.0f, true));
            g.drawText (cells[i].value, cell.removeFromTop (24.0f), juce::Justification::left, true);
            g.setColour (palette::textDim);
            g.setFont (DieslLookAndFeel::font (12.5f));
            g.drawText (cells[i].detail, cell.removeFromTop (17.0f), juce::Justification::left, true);
            // The pack as a row of dots, the playing step lit.
            if (i == 0 && pack.isPack())
            {
                const int n = pack.files.size();
                const float dot = juce::jlimit (3.0f, 8.0f, (cell.getWidth() - 4.0f) / (float) n - 3.0f);
                for (int k = 0; k < n; ++k)
                {
                    g.setColour (k == pack.index ? colour : palette::outline.brighter (0.3f));
                    g.fillEllipse (cell.getX() + (float) k * (dot + 3.0f), cell.getY() + 4.0f, dot, dot);
                }
            }
        }

        // Level into the capture, -60 ... 0 dBFS.
        g.setColour (palette::textDim);
        g.setFont (DieslLookAndFeel::font (11.5f, true));
        auto label = meterArea.removeFromLeft (150.0f);
        g.drawText ("LEVEL INTO THE AMP", label.removeFromTop (16.0f), juce::Justification::left);
        g.setFont (DieslLookAndFeel::font (12.5f));
        g.drawText (level > -59.0f ? juce::String (level, 1) + " dBFS peak" : juce::String ("no signal"), label, juce::Justification::left);
        const auto bar = meterArea.withTrimmedRight (8.0f).withHeight (10.0f).translated (0.0f, 5.0f);
        g.setColour (palette::panelRaised);
        g.fillRoundedRectangle (bar, 5.0f);
        auto xFor = [&bar] (float db) { return bar.getX() + bar.getWidth() * (juce::jlimit (-60.0f, 0.0f, db) + 60.0f) / 60.0f; };
        if (level > -60.0f)
        {
            g.setColour (level > -3.0f ? palette::danger : colour);
            g.fillRoundedRectangle (bar.withRight (xFor (level)), 5.0f);
        }
        if (hold > -60.0f)
        {
            g.setColour (palette::text);
            g.fillRect (juce::Rectangle<float> (2.0f, bar.getHeight() + 4.0f).withCentre ({ xFor (hold), bar.getCentreY() }));
        }
        g.setFont (DieslLookAndFeel::font (10.5f));
        g.setColour (palette::textDim.withAlpha (0.8f));
        for (float db : { -48.0f, -36.0f, -24.0f, -12.0f, 0.0f })
            g.drawText (juce::String ((int) db) + (db == 0.0f ? " dB" : ""),
                        juce::Rectangle<float> (40.0f, 12.0f).withCentre ({ xFor (db) - (db == 0.0f ? 18.0f : 0.0f), bar.getBottom() + 9.0f }),
                        juce::Justification::centred);
    }

private:
    void timerCallback() override
    {
        const float peak = juce::Decibels::gainToDecibels (processor.ampInputPeak.exchange (0.0f), -100.0f);
        level = std::max (peak, level - 1.5f); // falls about 30 dB a second
        if (peak >= hold || ++holdAge > 30)
        {
            hold = peak;
            holdAge = 0;
        }
        repaint();
    }

    AmpStackProcessor& processor;
    juce::Colour colour;
    float level = -100.0f, hold = -100.0f;
    int holdAge = 0;
};

// --- Cabinet IR picture -----------------------------------------------------------------------------

// The loaded IR's frequency response (what the cabinet does to the tone), with its length and rate.
class ModulePanel::CabPicture : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    CabPicture (AmpStackProcessor& p, juce::Colour c) : processor (p), colour (c)
    {
        setTooltip ("The cabinet's frequency response: how much of each frequency the IR keeps (0 dB = its loudest point). "
                    "Most guitar cabinets fall off steeply above about 5 kHz and below about 80 Hz. With Mic, Distance or "
                    "Resonance moved, the thin line is the IR as measured and the bright one what you hear.");
        startTimerHz (15);
    }

    void timerCallback() override
    {
        if (const auto v = processor.getCabVoicing(); ! (v == shownVoicing))
        {
            shownVoicing = v;
            repaint();
        }
    }

    void paint (juce::Graphics& g) override
    {
        const auto status = processor.getImpulseStatus();
        const auto info = processor.getImpulseInfo();
        auto r = getLocalBounds().toFloat();
        g.setColour (palette::background);
        g.fillRoundedRectangle (r, 8.0f);
        auto area = r.reduced (14.0f, 10.0f);
        auto top = area.removeFromTop (18.0f);
        g.setColour (palette::textDim);
        g.setFont (DieslLookAndFeel::font (11.5f, true));
        g.drawText ("FREQUENCY RESPONSE", top, juce::Justification::left);
        if (info.length > 0)
        {
            g.setFont (DieslLookAndFeel::font (12.5f));
            g.drawText (juce::String (info.lengthMs(), 1) + " ms (" + juce::String (info.length) + " samples)   "
                            + juce::String (info.sampleRate / 1000.0, 1) + " kHz   "
                            + (info.channels > 1 ? juce::String (info.channels) + " channels, first used" : juce::String ("mono")),
                        top.withTrimmedLeft (140.0f), juce::Justification::right, true);
        }
        area.removeFromTop (6.0f);
        auto labels = area.removeFromBottom (14.0f);
        auto plot = area.withTrimmedLeft (34.0f).withTrimmedRight (6.0f);

        constexpr float floorDb = -48.0f;
        auto xFor = [&plot] (float hz) { return plot.getX() + plot.getWidth() * std::log (hz / 20.0f) / std::log (1000.0f); };
        auto yFor = [&plot] (float db) { return plot.getY() + plot.getHeight() * juce::jlimit (0.0f, 1.0f, db / floorDb); };
        g.setFont (DieslLookAndFeel::font (10.5f));
        for (float db : { 0.0f, -12.0f, -24.0f, -36.0f, -48.0f })
        {
            g.setColour (palette::outline.withAlpha (0.6f));
            g.drawHorizontalLine ((int) yFor (db), plot.getX(), plot.getRight());
            g.setColour (palette::textDim.withAlpha (0.8f));
            g.drawText (juce::String ((int) db), juce::Rectangle<float> (area.getX(), yFor (db) - 6.0f, 30.0f, 12.0f), juce::Justification::right);
        }
        for (float hz : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f, 20000.0f })
        {
            g.setColour (palette::outline.withAlpha (0.6f));
            g.drawVerticalLine ((int) xFor (hz), plot.getY(), plot.getBottom());
            g.setColour (palette::textDim.withAlpha (0.8f));
            const auto text = hz >= 1000.0f ? juce::String ((int) (hz / 1000.0f)) + "k" : juce::String ((int) hz);
            g.drawText (text, juce::Rectangle<float> (40.0f, 14.0f).withCentre ({ juce::jmin (xFor (hz), plot.getRight() - 10.0f), labels.getCentreY() }),
                        juce::Justification::centred);
        }

        // A full-rig amp capture already has its cabinet: say why CAB is off.
        if (processor.isAmpFullRig() && processor.getState().getRawParameterValue (ids::cabOn)->load() < 0.5f)
        {
            g.setColour (palette::background.withAlpha (0.82f));
            g.fillRect (plot);
            g.setColour (palette::text);
            g.setFont (DieslLookAndFeel::font (14.5f, true));
            g.drawFittedText ("The cabinet is part of the amp capture (a full rig), so CAB is off and the cabinet is not "
                              "applied twice. Turn CAB on only to stack a second cabinet on purpose.",
                              plot.reduced (30.0f, 0.0f).toNearestInt(), juce::Justification::centred, 3);
            return;
        }
        if (info.responseDb.empty())
        {
            g.setColour (palette::textDim);
            g.setFont (DieslLookAndFeel::font (14.0f));
            const bool none = status.file == juce::File();
            g.drawText (none ? "No IR loaded" : (status.state == AmpStackProcessor::LoadState::failed ? "Could not read the IR" : "Measuring..."),
                        plot, juce::Justification::centred);
            return;
        }
        // What the Mic, Distance and Resonance knobs do, on top of the measured response.
        const auto voicing = processor.getCabVoicing();
        const double rate = processor.getSampleRate() > 0.0 ? processor.getSampleRate() : 48000.0;
        auto pathOf = [&] (bool voiced) {
            juce::Path path;
            for (int i = 0; i < ImpulseInfo::responsePoints; ++i)
            {
                const float hz = ImpulseInfo::frequencyAt (i);
                const float db = info.responseDb[(size_t) i] + (voiced ? CabVoicing::responseDb (voicing, rate, hz) : 0.0f);
                const juce::Point<float> pt { xFor (hz), yFor (std::min (db, 0.0f)) };
                if (i == 0)
                    path.startNewSubPath (pt);
                else
                    path.lineTo (pt);
            }
            return path;
        };
        if (! voicing.neutral())
        {
            g.setColour (palette::textDim.withAlpha (0.7f));
            g.strokePath (pathOf (false), juce::PathStrokeType (1.0f));
        }
        juce::Path curve = pathOf (! voicing.neutral());
        auto fill = curve;
        fill.lineTo (plot.getRight(), plot.getBottom());
        fill.lineTo (plot.getX(), plot.getBottom());
        fill.closeSubPath();
        g.setGradientFill (juce::ColourGradient (colour.withAlpha (0.35f), 0.0f, plot.getY(), colour.withAlpha (0.02f), 0.0f, plot.getBottom(), false));
        g.fillPath (fill);
        g.setColour (colour);
        g.strokePath (curve, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

private:
    AmpStackProcessor& processor;
    juce::Colour colour;
    CabVoicing::Settings shownVoicing;
};

// The playing pack step under the Gain knob, cut short with "..." when it does not fit.
class ModulePanel::StepLabel : public juce::Label
{
public:
    void paint (juce::Graphics& g) override
    {
        g.setColour (palette::textDim);
        g.setFont (DieslLookAndFeel::font (12.5f));
        g.drawText (getText(), getLocalBounds(), juce::Justification::centredTop, true);
    }
};

// --- Pedalboard ---------------------------------------------------------------------------------

// The pedals of the PEDAL block side by side, in signal order (left into right, then the amp). The selected one is
// outlined: the library, Browse and the arrows load into it.
class ModulePanel::PedalBoard : public juce::Component
{
public:
    PedalBoard (AmpStackProcessor& p, juce::Colour c) : processor (p)
    {
        for (int i = 0; i < numPedals; ++i)
            addAndMakeVisible (pedals.add (new Pedal (p, i, c)));
    }

    void refresh()
    {
        for (auto* pedal : pedals)
            pedal->repaint();
    }

    void resized() override
    {
        auto r = getLocalBounds();
        const int gap = 14, w = (r.getWidth() - gap * (numPedals - 1)) / numPedals;
        for (auto* pedal : pedals)
        {
            pedal->setBounds (r.removeFromLeft (w));
            r.removeFromLeft (gap);
        }
    }

private:
    class Pedal : public juce::Component
    {
    public:
        Pedal (AmpStackProcessor& p, int i, juce::Colour c)
            : processor (p), index (i), colour (c), power ("Pedal " + juce::String (i + 1)),
              drive (p.getState(), ids::pedalSlotInput[i], "Drive", c, parameterHelp (ids::pedalSlotInput[i])),
              level (p.getState(), ids::pedalSlotOutput[i], "Level", c, parameterHelp (ids::pedalSlotOutput[i]))
        {
            setComponentID ("pedal_slot_" + juce::String (i + 1));
            power.setTooltip ("This pedal on or off; the PEDAL block switches the whole board");
            powerAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.getState(), ids::pedalSlotOn[i], power);
            for (juce::Component* child : { (juce::Component*) &power, (juce::Component*) &drive, (juce::Component*) &level })
                addAndMakeVisible (child);
            // A click anywhere on the pedal, its knobs and switch included, selects it.
            addMouseListener (this, true);
        }

        void mouseDown (const juce::MouseEvent&) override { processor.setSelectedPedal (index); }

        void paint (juce::Graphics& g) override
        {
            const bool selected = processor.getSelectedPedal() == index;
            const auto st = processor.getPedalStatus (index);
            auto r = getLocalBounds().toFloat().reduced (1.0f);
            g.setColour (palette::background);
            g.fillRoundedRectangle (r, 10.0f);
            g.setColour (selected ? colour : palette::outline);
            g.drawRoundedRectangle (r, 10.0f, selected ? 2.0f : 1.0f);

            auto text = nameArea.toFloat();
            g.setColour (selected ? colour : palette::textDim);
            g.setFont (DieslLookAndFeel::font (11.5f, true));
            g.drawText (selected ? "SLOT " + juce::String (index + 1) + "  -  LIBRARY LOADS HERE" : "SLOT " + juce::String (index + 1),
                        text.removeFromTop (16.0f), juce::Justification::left, true);
            const bool empty = st.file == juce::File();
            g.setColour (empty ? palette::textDim : palette::text);
            g.setFont (DieslLookAndFeel::font (16.0f, true));
            g.drawFittedText (empty ? juce::String ("Empty") : st.file.getFileNameWithoutExtension(),
                              text.removeFromTop (40.0f).toNearestInt(), juce::Justification::topLeft, 2, 0.85f);
            g.setFont (DieslLookAndFeel::font (12.5f));
            g.setColour (st.state == AmpStackProcessor::LoadState::failed ? palette::danger : palette::textDim);
            const juce::String detail = st.state == AmpStackProcessor::LoadState::loading ? juce::String ("Loading...")
                                        : st.state == AmpStackProcessor::LoadState::failed ? "Could not load: " + st.message
                                        : empty ? juce::String ("Select, then pick a capture") : st.file.getParentDirectory().getFileName();
            g.drawFittedText (detail, text.toNearestInt(), juce::Justification::topLeft, 1, 0.85f);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (14, 12);
            nameArea = r.removeFromTop (76);
            r.removeFromTop (6);
            power.setBounds (r.removeFromTop (36));
            r.removeFromTop (10);
            const int w = r.getWidth() / 2;
            drive.setBounds (r.removeFromLeft (w).withSizeKeepingCentre (std::min (w, Knob::maxWidth), std::min (r.getHeight(), Knob::rowHeight)));
            level.setBounds (r.withSizeKeepingCentre (std::min (w, Knob::maxWidth), std::min (r.getHeight(), Knob::rowHeight)));
        }

    private:
        AmpStackProcessor& processor;
        int index;
        juce::Colour colour;
        OnOffButton power;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> powerAttachment;
        Knob drive, level;
        juce::Rectangle<int> nameArea;
    };

    AmpStackProcessor& processor;
    juce::OwnedArray<Pedal> pedals;
};

// --- Current model / IR with prev/next ----------------------------------------------------------

class ModulePanel::FileSlot : public juce::Component
{
public:
    FileSlot (ModulePanel& owner, AmpStackProcessor& p, Library::Kind k, juce::Colour c)
        : panel (owner), processor (p), kind (k), colour (c),
          prev ("Previous (in library order)", icons::chevron (false)),
          next ("Next (in library order)", icons::chevron (true))
    {
        for (auto* b : { &prev, &next })
        {
            addAndMakeVisible (b);
            b->iconColour = palette::text;
        }
        prev.onClick = [this] { step (-1); };
        next.onClick = [this] { step (1); };

        browse.setTooltip ("Opens the library on the right; click a file there to load it");
        browse.setButtonText (kind == Library::Kind::amp ? "Browse amps" : (kind == Library::Kind::pedal ? "Browse pedals" : "Browse IRs"));
        addAndMakeVisible (browse);
        if (kind != Library::Kind::amp)
        {
            clear.setButtonText ("Remove");
            clear.onClick = [this] {
                if (kind == Library::Kind::cab)
                    processor.clearImpulse();
                else
                    processor.clearPedal (processor.getSelectedPedal());
            };
            addAndMakeVisible (clear);
        }
    }

    juce::TextButton browse, clear;

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (palette::background);
        g.fillRoundedRectangle (r, 8.0f);
        g.setColour (colour.withAlpha (0.5f));
        g.fillRoundedRectangle (r.withWidth (4.0f).reduced (0.0f, 12.0f).translated (8.0f, 0.0f), 2.0f);

        const auto st = processor.getStatus (kind);
        auto text = textArea.toFloat();
        // The pedal page names the slot it shows (the selected one on the board).
        const auto slotName = kind == Library::Kind::pedal ? "Slot " + juce::String (processor.getSelectedPedal() + 1) + ":  " : juce::String();
        const bool empty = st.file == juce::File();

        g.setColour (empty ? palette::textDim : palette::text);
        g.setFont (DieslLookAndFeel::font (20.0f, true));
        const juce::String nothing = kind == Library::Kind::amp ? "No amp model loaded" : (kind == Library::Kind::pedal ? "no pedal capture" : "No cabinet IR loaded");
        g.drawFittedText (slotName + (empty ? nothing : st.file.getFileNameWithoutExtension()),
                          text.removeFromTop (text.getHeight() * 0.55f).toNearestInt(), juce::Justification::bottomLeft, 1, 0.8f);

        juce::String detail;
        g.setColour (palette::textDim);
        switch (st.state)
        {
            case AmpStackProcessor::LoadState::loading: detail = "Loading..."; break;
            case AmpStackProcessor::LoadState::failed: detail = "Could not load: " + st.message; g.setColour (palette::danger); break;
            case AmpStackProcessor::LoadState::ready:
                detail = st.file.getParentDirectory().getFileName();
                if (const auto pack = processor.getAmpPack(); kind == Library::Kind::amp && pack.isPack())
                    detail << "   -   Gain " << (pack.index + 1) << " / " << pack.files.size() << "  "
                           << Library::packStepName (st.file.getFileNameWithoutExtension());
                break;
            case AmpStackProcessor::LoadState::empty:
                detail = kind != Library::Kind::cab ? "Pick a .nam capture in the library on the right"
                                                    : "Pick a .wav cabinet IR in the library on the right";
                break;
        }
        g.setFont (DieslLookAndFeel::font (14.0f));
        g.drawFittedText (detail, text.toNearestInt().withTrimmedTop (4), juce::Justification::topLeft, 1, 0.85f);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (12, 10);
        r.removeFromLeft (14);
        auto buttons = r.removeFromRight (kind != Library::Kind::amp ? 300 : 210);
        next.setBounds (buttons.removeFromRight (40).withSizeKeepingCentre (40, 40));
        prev.setBounds (buttons.removeFromRight (40).withSizeKeepingCentre (40, 40));
        buttons.removeFromRight (8);
        browse.setBounds (buttons.removeFromRight (120).withSizeKeepingCentre (120, 34));
        if (kind != Library::Kind::amp)
        {
            buttons.removeFromRight (8);
            clear.setBounds (buttons.removeFromRight (80).withSizeKeepingCentre (80, 34));
        }
        textArea = r.withTrimmedRight (12);
    }

private:
    void step (int delta)
    {
        auto& lib = processor.getLibrary();
        const auto current = processor.getStatus (kind).file;
        const auto file = panel.neighbour ? panel.neighbour (kind, current, delta) : lib.step (kind, current, delta);
        if (file == juce::File())
            return;
        lib.markUsed (kind, file);
        processor.loadFile (kind, file);
    }

    ModulePanel& panel;
    AmpStackProcessor& processor;
    Library::Kind kind;
    juce::Colour colour;
    IconButton prev, next;
    juce::Rectangle<int> textArea;
};

// --- Panel --------------------------------------------------------------------------------------

ModulePanel::ModulePanel (AmpStackProcessor& p) : processor (p)
{
    processor.fileStatusChanged.addChangeListener (this);
    setModule (Module::amp);
    startTimerHz (20);
}

ModulePanel::~ModulePanel()
{
    processor.getReverb().onOpenKit = nullptr;
    modulePage.reset();
    presetBar.reset();
    processor.fileStatusChanged.removeChangeListener (this);
}

void ModulePanel::setModule (Module m)
{
    module = m;
    rebuild();
}

OnOffButton* ModulePanel::addSwitch (const char* id, const char* label, const char* tooltip)
{
    auto* b = switches.add (new OnOffButton (label));
    b->setTooltip (tooltip);
    switchAttachments.add (new juce::AudioProcessorValueTreeState::ButtonAttachment (processor.getState(), id, *b));
    addAndMakeVisible (b);
    return b;
}

int ModulePanel::currentMode() const
{
    auto* param = processor.getState().getParameter (modeParamId);
    return param == nullptr ? -1 : juce::roundToInt (param->convertFrom0to1 (param->getValue()));
}

// One button per mode, in the given order; values are the parameter's choice indices. The page is
// rebuilt (from timerCallback) whenever the mode changes, so the knobs always match it.
void ModulePanel::addModeButtons (const char* paramId, const juce::StringArray& labels, const juce::Array<int>& values)
{
    modeParamId = paramId;
    builtMode = currentMode();
    auto* param = processor.getState().getParameter (paramId);

    for (int i = 0; i < labels.size(); ++i)
    {
        auto* b = modeButtons.add (new juce::TextButton (labels[i]));
        b->setClickingTogglesState (false);
        b->setColour (juce::TextButton::buttonOnColourId, colour);
        b->setToggleState (values[i] == builtMode, juce::dontSendNotification);
        const int value = values[i];
        b->onClick = [param, value] { param->setValueNotifyingHost (param->convertTo0to1 ((float) value)); };
        static const std::map<juce::String, juce::String> modeHelp {
            { "Algorithmic", "A smooth synthetic room: Size and Decay shape it freely, from a booth to an endless wash." },
            { "Real space", "A measured room, chamber, hall or cathedral (an impulse response). Size stretches it, Decay shortens it." },
        };
        if (auto it = modeHelp.find (labels[i]); it != modeHelp.end())
            b->setTooltip (it->second);
        addAndMakeVisible (b);
    }
}

Knob* ModulePanel::addKnob (const char* id, const char* label)
{
    auto* k = knobs.add (new Knob (processor.getState(), id, label, colour, parameterHelp (id)));
    addAndMakeVisible (k);
    return k;
}

juce::String ModulePanel::descriptionFor (Module m)
{
    switch (m)
    {
        case Module::gate: return GateModule::info.description;
        case Module::comp: return CompModule::info.description;
        case Module::amp: return "The amp itself (a NAM capture). An amp head gets its speaker from CAB; a full rig has the cabinet inside, and CAB switches off.";
        case Module::cab: return "The speaker cabinet (an impulse response). Leave it off only for amp captures that already include a cabinet.";
        case Module::pedal: return "A small pedalboard in front of the amp: up to three captured boost, drive or fuzz pedals in series.";
        case Module::eq: return EqModule::info.description;
        case Module::pitch: return PitchModule::info.description;
        case Module::doubler: return DoublerModule::info.description;
        case Module::delay: return DelayModule::info.description;
        case Module::reverb: return ReverbModule::info.description;
    }
    return {};
}

void ModulePanel::rebuild()
{
    const auto& info = infoFor (module);
    colour = juce::Colour (info.colour);

    knobs.clear();
    modulePage.reset();
    switchAttachments.clear();
    switches.clear();
    divisionAttachment.reset();
    divisionBox.reset();
    fileSlot.reset();
    builtPackSize = 0;
    ampInfo.reset();
    cabPicture.reset();
    pedalBoard.reset();
    stepLabel.reset();
    normaliseAttachment.reset();
    normaliseButton.reset();
    modeButtons.clear();
    modeParamId = {};

    power = std::make_unique<PowerButton> (processor.getState(), info.enableId, colour);
    addAndMakeVisible (*power);
    presetBar.reset();
    if (auto spec = blockPresetSpec (module))
    {
        // A block that is a module brings its own presets, and the Reverb its space with them.
        if (auto* m = processor.getEffectModule (module))
            spec = diesl::BlockPresetSpec::forModule (*m);
        // Every AmpStack preset that uses this block is also a preset of the block, under its own name: a block
        // loaded with a genre preset shows that preset's name.
        auto& pm = processor.getPresets();
        for (const auto& name : pm.getPresetNames())
            if (auto xml = juce::XmlDocument::parse (pm.fileFor (name)))
            {
                diesl::DerivedBlockPreset d { name, "AmpStack presets", {}, xml->getStringAttribute ("space") };
                for (auto* p : xml->getChildWithTagNameIterator ("PARAM"))
                    d.values[p->getStringAttribute ("id")] = (float) p->getDoubleAttribute ("value");
                if (const auto on = d.values.find (info.enableId); on != d.values.end() && on->second > 0.5f)
                    spec->derived.push_back (std::move (d));
            }
        presetBar = std::make_unique<BlockPresetBar> (processor.getState(), std::move (*spec), colour);
        addAndMakeVisible (*presetBar);
    }

    switch (module)
    {
        case Module::gate:
        case Module::comp:
        case Module::pitch:
        case Module::eq:
        case Module::doubler:
        case Module::delay:
        case Module::reverb:
            // The Reverb's space picker opens AmpStack's Sound kit.
            processor.getReverb().onOpenKit = [this] { if (onOpenKit) onOpenKit(); };
            modulePage = processor.getEffectModule (module)->createPage (processor.getState());
            addAndMakeVisible (*modulePage);
            break;

        case Module::amp:
            fileSlot = std::make_unique<FileSlot> (*this, processor, Library::Kind::amp, colour);
            fileSlot->browse.onClick = [this] { if (onBrowse) onBrowse (Library::Kind::amp); };
            addAndMakeVisible (*fileSlot);
            ampInfo = std::make_unique<AmpInfo> (processor, colour);
            addAndMakeVisible (*ampInfo);
            // A pack of captures (gain 1 ... 10): Gain steps through them, Input becomes the fine trim on top.
            // Without a pack the knob stays, greyed, and says why.
            builtPackSize = processor.getAmpPack().isPack() ? processor.getAmpPack().files.size() : 0;
            {
                auto* stepKnob = addKnob (ids::ampStep, "Gain");
                stepKnob->setComponentID (ids::ampStep);
                if (builtPackSize > 0)
                {
                    stepKnob->slider.setRange (1.0, (double) builtPackSize, 1.0);
                    stepKnob->slider.setMouseDragSensitivity (40 * builtPackSize);
                    stepKnob->slider.textFromValueFunction = [this] (double v) {
                        return juce::String (juce::roundToInt (v)) + " / " + juce::String (processor.getAmpPack().files.size());
                    };
                }
                else
                {
                    stepKnob->slider.textFromValueFunction = [] (double) { return juce::String ("-"); };
                    stepKnob->setEnabled (false);
                    stepKnob->setAlpha (0.35f);
                    stepKnob->slider.setTooltip (noGainStepsHelp);
                }
                stepLabel = std::make_unique<StepLabel>();
                stepLabel->setComponentID ("amp_step_name");
                addAndMakeVisible (*stepLabel);
                updateStepLabel();
            }
            addKnob (ids::ampInput, builtPackSize > 0 ? "Input trim" : "Input");
            addKnob (ids::ampOutput, "Output");
            normaliseButton = std::make_unique<OnOffButton> ("Normalise level");
            normaliseButton->setTooltip ("Brings every capture to a similar loudness, so switching models does not jump in volume");
            normaliseAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
                processor.getState(), ids::ampNormalise, *normaliseButton);
            addAndMakeVisible (*normaliseButton);
            break;

        case Module::pedal:
            fileSlot = std::make_unique<FileSlot> (*this, processor, Library::Kind::pedal, colour);
            fileSlot->browse.onClick = [this] { if (onBrowse) onBrowse (Library::Kind::pedal); };
            addAndMakeVisible (*fileSlot);
            pedalBoard = std::make_unique<PedalBoard> (processor, colour);
            addAndMakeVisible (*pedalBoard);
            break;

        case Module::cab:
            fileSlot = std::make_unique<FileSlot> (*this, processor, Library::Kind::cab, colour);
            fileSlot->browse.onClick = [this] { if (onBrowse) onBrowse (Library::Kind::cab); };
            addAndMakeVisible (*fileSlot);
            cabPicture = std::make_unique<CabPicture> (processor, colour);
            addAndMakeVisible (*cabPicture);
            addKnob (ids::cabMic, "Mic");
            addKnob (ids::cabDistance, "Distance");
            addKnob (ids::cabResonance, "Resonance");
            addKnob (ids::cabLevel, "Level");
            break;

    }

    resized();
    repaint();
}

void ModulePanel::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (palette::panel);
    g.fillRoundedRectangle (r, 12.0f);
    g.setColour (palette::outline);
    g.drawRoundedRectangle (r.reduced (0.5f), 12.0f, 1.0f);

    // Header: colour tab, name, description.
    auto header = getLocalBounds().reduced (24, 18).removeFromTop (56);
    g.setColour (colour);
    g.fillRoundedRectangle (header.removeFromLeft (6).toFloat().reduced (0.0f, 4.0f), 3.0f);
    header.removeFromLeft (14);
    header.removeFromRight (50);
    g.setColour (palette::text);
    g.setFont (DieslLookAndFeel::font (24.0f, true));
    g.drawText (infoFor (module).name, header.removeFromTop (30), juce::Justification::centredLeft);
    g.setColour (palette::textDim);
    g.setFont (DieslLookAndFeel::font (14.0f));
    g.drawFittedText (descriptionFor (module), header, juce::Justification::topLeft, 1, 0.85f);
}

void ModulePanel::resized()
{
    auto r = getLocalBounds().reduced (24, 18);
    auto header = r.removeFromTop (56);
    if (power != nullptr)
        power->setBounds (header.removeFromRight (40).withSizeKeepingCentre (36, 36));
    if (presetBar != nullptr)
        presetBar->setBounds (header.withTrimmedRight (10).removeFromTop (30).removeFromRight (BlockPresetBar::preferredWidth));
    r.removeFromTop (16);

    if (modulePage != nullptr)
    {
        modulePage->setBounds (r);
        return;
    }

    if (fileSlot != nullptr)
    {
        fileSlot->setBounds (r.removeFromTop (92));
        r.removeFromTop (20);
    }
    for (juce::Component* picture : { (juce::Component*) ampInfo.get(), (juce::Component*) cabPicture.get() })
        if (picture != nullptr)
        {
            picture->setBounds (r.removeFromTop (picture == ampInfo.get() ? 138 : 180));
            r.removeFromTop (14);
        }
    if (pedalBoard != nullptr)
        pedalBoard->setBounds (r.removeFromTop (std::min (r.getHeight(), 250)));
    if (! switches.isEmpty())
    {
        auto row = r.removeFromTop (36);
        for (auto* b : switches)
        {
            b->setBounds (row.removeFromLeft (180));
            row.removeFromLeft (8);
        }
        if (divisionBox != nullptr)
            divisionBox->setBounds (row.removeFromLeft (150));
        r.removeFromTop (16);
    }
    if (! modeButtons.isEmpty())
    {
        auto row = r.removeFromTop (36);
        for (auto* b : modeButtons)
        {
            b->setBounds (row.removeFromLeft (170));
            row.removeFromLeft (8);
        }
        r.removeFromTop (16);
    }
    if (normaliseButton != nullptr)
        normaliseButton->setBounds (r.removeFromBottom (38).removeFromLeft (230));
    if (stepLabel != nullptr)
        r.removeFromBottom (24);

    // Knobs: one compact row, centred.
    if (! knobs.isEmpty())
    {
        Knob::layoutRow (knobs, r);
        // The step name sits under the Gain knob (the first one), a little wider than it.
        if (stepLabel != nullptr)
            stepLabel->setBounds (knobs[0]->getBounds().withY (knobs[0]->getBottom()).withHeight (18).expanded (14, 0));
    }
}

void ModulePanel::timerCallback()
{
    if (modeParamId.isNotEmpty() && currentMode() != builtMode)
        rebuild();
}

void ModulePanel::changeListenerCallback (juce::ChangeBroadcaster*)
{
    // The Gain step knob comes and goes with the pack.
    if (module == Module::amp)
        if (const auto pack = processor.getAmpPack(); (pack.isPack() ? pack.files.size() : 0) != builtPackSize)
            return rebuild();
    if (fileSlot != nullptr)
        fileSlot->repaint();
    if (pedalBoard != nullptr)
        pedalBoard->refresh();
    for (juce::Component* c : { (juce::Component*) ampInfo.get(), (juce::Component*) cabPicture.get() })
        if (c != nullptr)
            c->repaint();
    updateStepLabel();
}

void ModulePanel::updateStepLabel()
{
    if (stepLabel == nullptr)
        return;
    const auto pack = processor.getAmpPack();
    const auto file = processor.getModelStatus().file;
    stepLabel->setText (pack.isPack() ? Library::packStepName (file.getFileNameWithoutExtension()) : juce::String(), juce::dontSendNotification);
    stepLabel->setTooltip (pack.isPack() ? file.getFileName() : juce::String());
    stepLabel->repaint();
}

} // namespace ampstack
