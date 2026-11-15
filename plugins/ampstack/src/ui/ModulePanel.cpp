#include "ModulePanel.h"

#include <map>

namespace ampstack
{

// --- EQ curve -----------------------------------------------------------------------------------

class ModulePanel::EqCurve : public juce::Component, private juce::Timer
{
public:
    EqCurve (AmpStackProcessor& p, juce::Colour c) : processor (p), colour (c) { startTimerHz (15); }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (palette::background);
        g.fillRoundedRectangle (r, 8.0f);

        auto plot = r.reduced (12.0f, 10.0f);
        auto xFor = [&] (double f) { return plot.getX() + plot.getWidth() * (float) (std::log (f / 20.0) / std::log (1000.0)); };
        auto yFor = [&] (float db) { return plot.getCentreY() - db / 15.0f * plot.getHeight() * 0.5f; };

        g.setFont (AmpLookAndFeel::font (11.5f));
        for (double f : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 })
        {
            g.setColour (palette::outline.withAlpha (0.6f));
            g.drawVerticalLine ((int) xFor (f), plot.getY(), plot.getBottom());
            g.setColour (palette::textDim.withAlpha (0.7f));
            g.drawText (f >= 1000.0 ? juce::String ((int) (f / 1000.0)) + "k" : juce::String ((int) f),
                        juce::Rectangle<float> (xFor (f) + 3.0f, plot.getBottom() - 14.0f, 30.0f, 14.0f), juce::Justification::left);
        }
        for (float db : { -12.0f, -6.0f, 0.0f, 6.0f, 12.0f })
        {
            g.setColour (db == 0.0f ? palette::outline : palette::outline.withAlpha (0.4f));
            g.drawHorizontalLine ((int) yFor (db), plot.getX(), plot.getRight());
        }

        const auto s = settings();
        juce::Path curve;
        for (int i = 0; i <= 200; ++i)
        {
            const double f = 20.0 * std::pow (1000.0, i / 200.0);
            const float db = juce::jlimit (-15.0f, 15.0f, Equalizer::responseDb (s, 48000.0, f));
            const juce::Point<float> pt (xFor (f), yFor (db));
            i == 0 ? curve.startNewSubPath (pt) : curve.lineTo (pt);
        }
        const bool isOn = processor.getState().getRawParameterValue (ids::eqOn)->load() > 0.5f;
        juce::Path fill (curve);
        fill.lineTo (plot.getRight(), yFor (0.0f));
        fill.lineTo (plot.getX(), yFor (0.0f));
        fill.closeSubPath();
        g.setColour (colour.withAlpha (isOn ? 0.15f : 0.05f));
        g.fillPath (fill);
        g.setColour (isOn ? colour : palette::textDim);
        g.strokePath (curve, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved));
    }

private:
    Equalizer::Settings settings() const
    {
        auto& st = processor.getState();
        auto v = [&st] (const char* id) { return st.getRawParameterValue (id)->load(); };
        return { v (ids::eqLowCut), v (ids::eqLow), v (ids::eqMid1Freq), v (ids::eqMid1),
                 v (ids::eqMid2Freq), v (ids::eqMid2), v (ids::eqHigh), v (ids::eqHighCut) };
    }

    void timerCallback() override
    {
        const auto s = settings();
        if (! (s == last))
        {
            last = s;
            repaint();
        }
    }

    AmpStackProcessor& processor;
    juce::Colour colour;
    Equalizer::Settings last;
};

// --- Current model / IR with prev/next ----------------------------------------------------------

class ModulePanel::FileSlot : public juce::Component
{
public:
    FileSlot (AmpStackProcessor& p, Library::Kind k, juce::Colour c)
        : processor (p), kind (k), colour (c),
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
        if (kind == Library::Kind::cab)
        {
            clear.setButtonText ("Remove");
            clear.onClick = [this] { processor.clearImpulse(); };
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
        const bool empty = st.file == juce::File();

        g.setColour (empty ? palette::textDim : palette::text);
        g.setFont (AmpLookAndFeel::font (20.0f, true));
        g.drawFittedText (empty ? (kind == Library::Kind::amp ? "No amp model loaded" : (kind == Library::Kind::pedal ? "No pedal capture loaded" : "No cabinet IR loaded"))
                                : st.file.getFileNameWithoutExtension(),
                          text.removeFromTop (text.getHeight() * 0.55f).toNearestInt(), juce::Justification::bottomLeft, 1, 0.8f);

        juce::String detail;
        g.setColour (palette::textDim);
        switch (st.state)
        {
            case AmpStackProcessor::LoadState::loading: detail = "Loading..."; break;
            case AmpStackProcessor::LoadState::failed: detail = "Could not load: " + st.message; g.setColour (palette::danger); break;
            case AmpStackProcessor::LoadState::ready: detail = st.file.getParentDirectory().getFileName(); break;
            case AmpStackProcessor::LoadState::empty:
                detail = kind != Library::Kind::cab ? "Pick a .nam capture in the library on the right"
                                                    : "Pick a .wav cabinet IR in the library on the right";
                break;
        }
        g.setFont (AmpLookAndFeel::font (14.0f));
        g.drawFittedText (detail, text.toNearestInt().withTrimmedTop (4), juce::Justification::topLeft, 1, 0.85f);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (12, 10);
        r.removeFromLeft (14);
        auto buttons = r.removeFromRight (kind == Library::Kind::cab ? 300 : 210);
        next.setBounds (buttons.removeFromRight (40).withSizeKeepingCentre (40, 40));
        prev.setBounds (buttons.removeFromRight (40).withSizeKeepingCentre (40, 40));
        buttons.removeFromRight (8);
        browse.setBounds (buttons.removeFromRight (120).withSizeKeepingCentre (120, 34));
        if (kind == Library::Kind::cab)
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
        const auto file = lib.step (kind, current, delta);
        if (file == juce::File())
            return;
        lib.markUsed (kind, file);
        processor.loadFile (kind, file);
    }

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

ModulePanel::~ModulePanel() { processor.fileStatusChanged.removeChangeListener (this); }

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
            { "Sub (clean)", "A clean, round octave below what you play. Best for single notes and riffs." },
            { "Octaver", "Adds octaves below and above, also on chords. A gritty, synth-like effect." },
            { "Shift", "Moves your whole guitar up or down, e.g. -2 for drop D without retuning." },
            { "Clean (single notes)", "A clean bass line from single notes and riffs." },
            { "Chords (lo-fi)", "Follows chords too, with a rougher, lo-fi sound." },
        };
        if (auto it = modeHelp.find (labels[i]); it != modeHelp.end())
            b->setTooltip (it->second);
        addAndMakeVisible (b);
    }
}

Knob* ModulePanel::addKnob (const char* id, const char* label)
{
    auto* k = knobs.add (new Knob (processor.getState(), id, label, colour));
    addAndMakeVisible (k);
    return k;
}

juce::String ModulePanel::descriptionFor (Module m)
{
    switch (m)
    {
        case Module::gate: return "Silences hum and pick noise between phrases. Set the threshold just above the noise you hear.";
        case Module::comp: return "Evens out picking dynamics before the amp. Great for clean and funk parts.";
        case Module::pitch: return "Sub: a clean octave down for single notes and riffs. Octaver and Shift are lo-fi, polyphonic effects (for a clean drop tuning pitch the DI item in Reaper).";
        case Module::amp: return "Neural Amp Modeler capture (A1 or A2). Most captures already include the cabinet.";
        case Module::cab: return "Cabinet impulse response. Leave it off when the amp capture already contains a cab.";
        case Module::pedal: return "A captured drive, fuzz or boost pedal in front of the amp (any .nam pedal capture).";
        case Module::delay: return "Stereo echo with darker repeats and a little tape wobble. Sync follows the project tempo.";
        case Module::reverb: return "Room to hall. Size sets the decay, Tone darkens the tail.";
        case Module::eq: return "Final tone shaping after amp and cab.";
        case Module::doubler: return "Turns one take into a wide double-tracked pair. Works best on rhythm parts.";
        case Module::bass: return "A bass an octave below what you play. Clean follows single notes; Chords is a lo-fi poly octave.";
    }
    return {};
}

void ModulePanel::rebuild()
{
    const auto& info = infoFor (module);
    colour = juce::Colour (info.colour);

    knobs.clear();
    switchAttachments.clear();
    switches.clear();
    divisionAttachment.reset();
    divisionBox.reset();
    fileSlot.reset();
    eqCurve.reset();
    normaliseAttachment.reset();
    normaliseButton.reset();
    modeButtons.clear();
    modeParamId = {};
    reductionArea = {};

    power = std::make_unique<PowerButton> (processor.getState(), info.enableId, colour);
    addAndMakeVisible (*power);

    switch (module)
    {
        case Module::gate:
            addKnob (ids::gateThreshold, "Threshold");
            addKnob (ids::gateRelease, "Release");
            break;

        case Module::comp:
            addKnob (ids::compThreshold, "Threshold");
            addKnob (ids::compRatio, "Ratio");
            addKnob (ids::compAttack, "Attack");
            addKnob (ids::compRelease, "Release");
            addKnob (ids::compMakeup, "Makeup");
            break;

        case Module::pitch:
        {
            // Sub first: it is the clean one. Octaver and Shift are the lo-fi effects.
            addModeButtons (ids::pitchMode, { "Sub (clean)", "Octaver", "Shift" }, { 2, 0, 1 });
            if (builtMode == 1)
            {
                addKnob (ids::shiftSemitones, "Interval");
                addKnob (ids::shiftMix, "Mix");
            }
            else
            {
                addKnob (ids::octDown, builtMode == 2 ? "Sub" : "Octave down");
                if (builtMode == 0)
                    addKnob (ids::octUp, "Octave up");
                addKnob (ids::octDry, "Dry");
            }
            break;
        }

        case Module::amp:
            fileSlot = std::make_unique<FileSlot> (processor, Library::Kind::amp, colour);
            fileSlot->browse.onClick = [this] { if (onBrowse) onBrowse (Library::Kind::amp); };
            addAndMakeVisible (*fileSlot);
            addKnob (ids::ampInput, "Input / Gain");
            addKnob (ids::ampOutput, "Output");
            normaliseButton = std::make_unique<OnOffButton> ("Normalise level");
            normaliseButton->setTooltip ("Brings every capture to a similar loudness, so switching models does not jump in volume");
            normaliseAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
                processor.getState(), ids::ampNormalise, *normaliseButton);
            addAndMakeVisible (*normaliseButton);
            break;

        case Module::pedal:
            fileSlot = std::make_unique<FileSlot> (processor, Library::Kind::pedal, colour);
            fileSlot->browse.onClick = [this] { if (onBrowse) onBrowse (Library::Kind::pedal); };
            addAndMakeVisible (*fileSlot);
            addKnob (ids::pedalInput, "Drive / Input");
            addKnob (ids::pedalOutput, "Level");
            break;

        case Module::delay:
            addSwitch (ids::dlySync, "Tempo sync", "Echo spacing follows the project tempo");
            addSwitch (ids::dlyPingPong, "Ping-pong", "Repeats bounce between left and right");
            divisionBox = std::make_unique<juce::ComboBox>();
            divisionBox->addItemList (delayDivisionNames, 1);
            divisionBox->setColour (juce::ComboBox::backgroundColourId, palette::panelRaised);
            divisionBox->setColour (juce::ComboBox::outlineColourId, palette::outline);
            divisionBox->setColour (juce::ComboBox::textColourId, palette::text);
            divisionBox->setColour (juce::ComboBox::arrowColourId, palette::textDim);
            divisionAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
                processor.getState(), ids::dlyDivision, *divisionBox);
            addAndMakeVisible (*divisionBox);
            addKnob (ids::dlyTime, "Time");
            addKnob (ids::dlyFeedback, "Feedback");
            addKnob (ids::dlyMix, "Mix");
            addKnob (ids::dlyTone, "Tone");
            break;

        case Module::reverb:
            addKnob (ids::revSize, "Size");
            addKnob (ids::revPredelay, "Pre-delay");
            addKnob (ids::revTone, "Tone");
            addKnob (ids::revMix, "Mix");
            break;

        case Module::cab:
            fileSlot = std::make_unique<FileSlot> (processor, Library::Kind::cab, colour);
            fileSlot->browse.onClick = [this] { if (onBrowse) onBrowse (Library::Kind::cab); };
            addAndMakeVisible (*fileSlot);
            addKnob (ids::cabLevel, "Level");
            break;

        case Module::eq:
            eqCurve = std::make_unique<EqCurve> (processor, colour);
            addAndMakeVisible (*eqCurve);
            addKnob (ids::eqLowCut, "Low cut");
            addKnob (ids::eqLow, "Low");
            addKnob (ids::eqMid1, "Low mid");
            addKnob (ids::eqMid1Freq, "Freq");
            addKnob (ids::eqMid2, "High mid");
            addKnob (ids::eqMid2Freq, "Freq");
            addKnob (ids::eqHigh, "High");
            addKnob (ids::eqHighCut, "High cut");
            break;

        case Module::doubler:
            addKnob (ids::dblMix, "Double");
            addKnob (ids::dblWidth, "Width");
            addKnob (ids::dblSpread, "Spread");
            addKnob (ids::dblHumanize, "Humanize");
            break;

        case Module::bass:
            addModeButtons (ids::bassMode, { "Clean (single notes)", "Chords (lo-fi)" }, { 0, 1 });
            addKnob (ids::bassLevel, "Bass level");
            addKnob (ids::bassTone, "Tone");
            addKnob (ids::bassDrive, "Drive");
            addKnob (ids::guitarLevel, "Guitar level");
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
    g.setFont (AmpLookAndFeel::font (24.0f, true));
    g.drawText (infoFor (module).name, header.removeFromTop (30), juce::Justification::centredLeft);
    g.setColour (palette::textDim);
    g.setFont (AmpLookAndFeel::font (14.0f));
    g.drawFittedText (descriptionFor (module), header, juce::Justification::topLeft, 1, 0.85f);

    if (! reductionArea.isEmpty())
    {
        auto bar = reductionArea.toFloat();
        g.setColour (palette::textDim);
        g.setFont (AmpLookAndFeel::font (12.5f, true));
        g.drawText ("GAIN REDUCTION", bar.removeFromTop (18.0f), juce::Justification::centredLeft);
        g.setColour (palette::background);
        g.fillRoundedRectangle (bar, 4.0f);
        const float norm = juce::jlimit (0.0f, 1.0f, -shownReduction / (module == Module::gate ? 60.0f : 24.0f));
        g.setColour (colour);
        g.fillRoundedRectangle (bar.withLeft (bar.getRight() - bar.getWidth() * norm), 4.0f);
        g.setColour (palette::text);
        g.setFont (AmpLookAndFeel::font (12.5f));
        g.drawText (juce::String (shownReduction, 1) + " dB", bar.reduced (8.0f, 0.0f), juce::Justification::centredLeft);
    }
}

void ModulePanel::resized()
{
    auto r = getLocalBounds().reduced (24, 18);
    auto header = r.removeFromTop (56);
    if (power != nullptr)
        power->setBounds (header.removeFromRight (40).withSizeKeepingCentre (36, 36));
    r.removeFromTop (16);

    if (fileSlot != nullptr)
    {
        fileSlot->setBounds (r.removeFromTop (92));
        r.removeFromTop (20);
    }
    if (eqCurve != nullptr)
    {
        eqCurve->setBounds (r.removeFromTop (170));
        r.removeFromTop (14);
    }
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
    if (module == Module::gate || module == Module::comp)
        reductionArea = r.removeFromBottom (42).withTrimmedBottom (6);

    if (normaliseButton != nullptr)
        normaliseButton->setBounds (r.removeFromBottom (38).removeFromLeft (230));

    // Knobs: one row, centred, as large as the space allows.
    if (! knobs.isEmpty())
    {
        const int count = knobs.size();
        const int knobW = juce::jlimit (78, 132, r.getWidth() / count);
        const int knobH = juce::jlimit (110, 168, r.getHeight());
        auto row = r.withSizeKeepingCentre (knobW * count, knobH);
        for (auto* k : knobs)
            k->setBounds (row.removeFromLeft (knobW));
    }
}

void ModulePanel::timerCallback()
{
    if (module == Module::gate || module == Module::comp)
    {
        const float target = module == Module::gate ? processor.getGateReduction() : processor.getCompReduction();
        // Fast attack, slow release, so the meter is readable.
        shownReduction = target < shownReduction ? target : shownReduction + 0.15f * (target - shownReduction);
        repaint (reductionArea.expanded (2));
    }

    if (module == Module::delay && ! knobs.isEmpty())
    {
        // With tempo sync the time knob is replaced by the division menu.
        const bool sync = processor.getState().getRawParameterValue (ids::dlySync)->load() > 0.5f;
        knobs[0]->setEnabled (! sync);
        knobs[0]->setAlpha (sync ? 0.35f : 1.0f);
        if (divisionBox != nullptr)
            divisionBox->setEnabled (sync);
    }

    if (modeParamId.isNotEmpty() && currentMode() != builtMode)
        rebuild();
}

void ModulePanel::changeListenerCallback (juce::ChangeBroadcaster*)
{
    if (fileSlot != nullptr)
        fileSlot->repaint();
}

} // namespace ampstack
