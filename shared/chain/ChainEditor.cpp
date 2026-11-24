#include "ChainEditor.h"

namespace diesl
{

// --- Tile ------------------------------------------------------------------------------------------

// One block in the row: its colour, name and on/off; click to open its page.
class ChainEditor::Tile : public juce::Component, public juce::SettableTooltipClient
{
public:
    Tile (ChainEditor& e, int i, const juce::String& n, juce::Colour c, const juce::String& enableId, const juce::String& help)
        : editor (e), index (i), name (n), colour (c)
    {
        setTooltip (help);
        if (enableId.isNotEmpty())
        {
            power = std::make_unique<PowerButton> (e.processor.getState(), enableId, c);
            addAndMakeVisible (*power);
            onParam = e.processor.getState().getRawParameterValue (enableId);
        }
    }

    void paint (juce::Graphics& g) override
    {
        const bool isOn = onParam == nullptr || onParam->load() > 0.5f;
        const bool isSelected = editor.getSelectedBlock() == index;
        auto r = getLocalBounds().toFloat().reduced (2.0f);
        g.setColour (isSelected ? palette::panelRaised.brighter (0.08f) : palette::panelRaised);
        g.fillRoundedRectangle (r, 8.0f);
        if (isSelected)
        {
            g.setColour (colour);
            g.drawRoundedRectangle (r, 8.0f, 2.0f);
        }
        g.setColour (colour.withAlpha (isOn ? 1.0f : 0.3f));
        g.fillRoundedRectangle (r.removeFromLeft (4.0f).reduced (0.0f, 10.0f).translated (8.0f, 0.0f), 2.0f);
        g.setColour (isOn ? palette::text : palette::textDim);
        g.setFont (DieslLookAndFeel::font (12.5f, true));
        // Squeezed a little rather than cut to "VOC...": every block keeps its whole name.
        g.drawFittedText (name, getLocalBounds().withTrimmedLeft (18).withTrimmedRight (power != nullptr ? 34 : 8), juce::Justification::centredLeft, 1, 0.7f);
    }

    void resized() override
    {
        if (power != nullptr)
            power->setBounds (getLocalBounds().removeFromRight (34).withSizeKeepingCentre (26, 26));
    }

    void mouseUp (const juce::MouseEvent&) override { editor.selectBlock (index); }

private:
    ChainEditor& editor;
    int index;
    juce::String name;
    juce::Colour colour;
    std::unique_ptr<PowerButton> power;
    std::atomic<float>* onParam = nullptr;
};

// --- Output page ---------------------------------------------------------------------------------

class ChainEditor::OutputPage : public juce::Component, private juce::Timer
{
public:
    explicit OutputPage (ChainProcessor& p) : processor (p)
    {
        auto& s = p.getState();
        const juce::Colour c (0xffd9d9d9);
        knobs.add (new Knob (s, ChainProcessor::ids::inGain, "Input", c, "How hard the voice hits the chain. Aim for the IN meter peaking around the middle."));
        knobs.add (new Knob (s, ChainProcessor::ids::outGain, "Output", c, "Overall volume after the chain, to match your other tracks."));
        knobs.add (new Knob (s, ChainProcessor::ids::limCeiling, "Ceiling", c, "Highest level the limiter lets through."));
        for (auto* k : knobs)
            addAndMakeVisible (k);
        limiterButton.setTooltip ("Safety limiter at the very end: catches peaks so the track never clips. Leave it on.");
        limiterAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (s, ChainProcessor::ids::limOn, limiterButton);
        addAndMakeVisible (limiterButton);
        startTimerHz (15);
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (palette::textDim);
        g.setFont (DieslLookAndFeel::font (13.0f));
        g.drawText ("LIMITER " + juce::String (shown, 1) + " dB", getLocalBounds().removeFromTop (36).withTrimmedLeft (200),
                    juce::Justification::centredLeft);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        limiterButton.setBounds (r.removeFromTop (36).removeFromLeft (180));
        r.removeFromTop (16);
        const int knobW = 132;
        auto row = r.withSizeKeepingCentre (knobW * knobs.size(), juce::jlimit (110, 168, r.getHeight()));
        for (auto* k : knobs)
            k->setBounds (row.removeFromLeft (knobW));
    }

private:
    void timerCallback() override
    {
        const float now = processor.getLimiterReduction();
        shown = now < shown ? now : std::min (0.0f, shown + 0.5f);
        repaint (0, 0, getWidth(), 36);
    }

    ChainProcessor& processor;
    juce::OwnedArray<Knob> knobs;
    OnOffButton limiterButton { "Limiter" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> limiterAttachment;
    float shown = 0.0f;
};

// --- Editor --------------------------------------------------------------------------------------

ChainEditor::ChainEditor (ChainProcessor& p)
    : juce::AudioProcessorEditor (p), processor (p), chainPresets (p.getState(), p.chainPresetSpec(), juce::Colour (p.getSpec().colour))
{
    setLookAndFeel (&lookAndFeel);
    chainPresets.setNameTooltip (p.getSpec().name + " presets: the whole chain at once, styles to start from. "
                                 "Each block's own presets are on its page.");
    addAndMakeVisible (chainPresets);
    addAndMakeVisible (inMeter);
    addAndMakeVisible (outMeter);
    for (int i = 0; i < p.getNumModules(); ++i)
    {
        const auto& info = p.getModule (i).getInfo();
        tiles.add (new Tile (*this, i, info.shortName, juce::Colour (info.colour), info.enableId, info.description));
    }
    tiles.add (new Tile (*this, p.getNumModules(), "OUTPUT", juce::Colour (0xffd9d9d9), {}, "Input and output level, and the safety limiter"));
    for (auto* t : tiles)
        addAndMakeVisible (t);

    setResizable (true, true);
    setResizeLimits (900, 560, baseWidth * 2, baseHeight * 2);
    setSize (baseWidth, baseHeight);
    selectBlock (juce::jlimit (0, p.getNumModules(), p.selectedBlock));
    startTimerHz (30);
}

ChainEditor::~ChainEditor()
{
    page.reset();
    blockPresets.reset();
    setLookAndFeel (nullptr);
}

void ChainEditor::selectBlock (int index)
{
    selected = juce::jlimit (0, processor.getNumModules(), index);
    processor.selectedBlock = selected;
    page.reset();
    blockPresets.reset();
    power.reset();
    if (selected < processor.getNumModules())
    {
        auto& m = processor.getModule (selected);
        const juce::Colour colour (m.getInfo().colour);
        power = std::make_unique<PowerButton> (processor.getState(), m.getInfo().enableId, colour);
        addAndMakeVisible (*power);
        blockPresets = std::make_unique<BlockPresetBar> (processor.getState(), BlockPresetSpec::forModule (m), colour);
        addAndMakeVisible (*blockPresets);
        page = m.createPage (processor.getState());
    }
    else
        page = std::make_unique<OutputPage> (processor);
    addAndMakeVisible (*page);
    for (auto* t : tiles)
        t->repaint();
    resized();
    repaint();
}

void ChainEditor::paint (juce::Graphics& g)
{
    g.fillAll (palette::background);
    auto bar = getLocalBounds().removeFromTop (56).reduced (20, 0);
    g.setFont (DieslLookAndFeel::font (13.0f, true));
    g.setColour (palette::accent);
    g.drawText ("DIESL", bar.removeFromLeft (52), juce::Justification::centredLeft);
    g.setColour (palette::text);
    g.setFont (DieslLookAndFeel::font (21.0f, true));
    g.drawText (processor.getSpec().name.toUpperCase(), bar.removeFromLeft (200), juce::Justification::centredLeft);
    g.setColour (palette::textDim);
    g.setFont (DieslLookAndFeel::font (11.5f, true));
    g.drawText ("IN", meterLabels.withWidth (24), juce::Justification::centredLeft);
    g.drawText ("OUT", meterLabels.withTrimmedLeft (meterLabels.getWidth() / 2).withWidth (30), juce::Justification::centredLeft);

    auto r = panelArea.toFloat();
    g.setColour (palette::panel);
    g.fillRoundedRectangle (r, 12.0f);
    g.setColour (palette::outline);
    g.drawRoundedRectangle (r.reduced (0.5f), 12.0f, 1.0f);

    const bool isModule = selected < processor.getNumModules();
    const auto colour = isModule ? juce::Colour (processor.getModule (selected).getInfo().colour) : juce::Colour (0xffd9d9d9);
    const juce::String name = isModule ? processor.getModule (selected).getInfo().name : "Output";
    const juce::String description = isModule ? processor.getModule (selected).getInfo().description
                                              : "Level into and out of the chain, and a limiter that keeps the track from clipping.";
    auto header = panelArea.reduced (24, 18).removeFromTop (56);
    g.setColour (colour);
    g.fillRoundedRectangle (header.removeFromLeft (6).toFloat().reduced (0.0f, 4.0f), 3.0f);
    header.removeFromLeft (14);
    header.removeFromRight (50 + BlockPresetBar::preferredWidth);
    g.setColour (palette::text);
    g.setFont (DieslLookAndFeel::font (24.0f, true));
    g.drawText (name, header.removeFromTop (30), juce::Justification::centredLeft);
    g.setColour (palette::textDim);
    g.setFont (DieslLookAndFeel::font (14.0f));
    g.drawFittedText (description, header, juce::Justification::topLeft, 1, 0.8f);
}

void ChainEditor::resized()
{
    auto r = getLocalBounds();
    auto bar = r.removeFromTop (56).reduced (20, 0);
    auto meters = bar.removeFromRight (2 * 140 + 20).withSizeKeepingCentre (2 * 140 + 20, 10);
    meterLabels = meters.withY (meters.getY() - 16).withHeight (14);
    inMeter.setBounds (meters.removeFromLeft (140));
    meters.removeFromLeft (20);
    outMeter.setBounds (meters.removeFromLeft (140));
    bar.removeFromLeft (270);
    bar.removeFromRight (20);
    chainPresets.setBounds (bar.withSizeKeepingCentre (std::min (bar.getWidth(), 420), BlockPresetBar::preferredHeight));

    auto strip = r.removeFromTop (58).reduced (16, 6);
    const int w = strip.getWidth() / tiles.size();
    for (auto* t : tiles)
        t->setBounds (strip.removeFromLeft (w));

    panelArea = r.reduced (16, 0).withTrimmedBottom (16);
    auto inner = panelArea.reduced (24, 18);
    auto header = inner.removeFromTop (56);
    if (power != nullptr)
        power->setBounds (header.removeFromRight (40).withSizeKeepingCentre (36, 36));
    header.removeFromRight (10);
    if (blockPresets != nullptr)
        blockPresets->setBounds (header.removeFromTop (30).removeFromRight (BlockPresetBar::preferredWidth));
    inner.removeFromTop (16);
    if (page != nullptr)
        page->setBounds (inner);
}

void ChainEditor::timerCallback()
{
    inMeter.setLevel (processor.inputPeak.exchange (0.0f));
    outMeter.setLevel (processor.outputPeak.exchange (0.0f));
    // The tiles follow on / off from presets and automation a few times a second.
    if (++ticks % 8 == 0)
        for (auto* t : tiles)
            t->repaint();
}

} // namespace diesl
