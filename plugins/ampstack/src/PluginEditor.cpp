#include "PluginEditor.h"

namespace ampstack
{

AmpStackEditor::AmpStackEditor (AmpStackProcessor& p)
    : juce::AudioProcessorEditor (p), processor (p), header (p), chain (p), modulePanel (p), libraryPanel (p), tuner (p)
{
    setLookAndFeel (&lookAndFeel);
    juce::LookAndFeel::setDefaultLookAndFeel (&lookAndFeel);

    addAndMakeVisible (header);
    addAndMakeVisible (chain);
    addAndMakeVisible (modulePanel);
    addAndMakeVisible (libraryPanel);
    addChildComponent (tuner);
    header.tunerButton.onClick = [this] { setTunerOpen (header.tunerButton.getToggleState()); };
    tuner.onClose = [this] { setTunerOpen (false); };

    chain.onSelect = [this] (Module m) { selectModule (m); };
    modulePanel.onBrowse = [this] (Library::Kind k) {
        libraryPanel.showKind (k);
        libraryPanel.focusList();
    };

    // Fixed layout, scalable as a whole: drag the corner and everything grows in proportion.
    setResizable (true, true);
    setResizeLimits (baseWidth * 3 / 4, baseHeight * 3 / 4, baseWidth * 2, baseHeight * 2);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio ((double) baseWidth / baseHeight);
    setSize (baseWidth, baseHeight);
    setWantsKeyboardFocus (true);

    selectModule ((Module) processor.selectedModule);
}

AmpStackEditor::~AmpStackEditor()
{
    juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void AmpStackEditor::selectModule (Module m)
{
    processor.selectedModule = (int) m;
    chain.setSelected (m);
    modulePanel.setModule (m);
    if (m == Module::amp || m == Module::cab)
        libraryPanel.showKind (m == Module::amp ? Library::Kind::amp : Library::Kind::cab);
}

void AmpStackEditor::setTunerOpen (bool open)
{
    header.tunerButton.setToggleState (open, juce::dontSendNotification);
    tuner.setOpen (open);
}

bool AmpStackEditor::keyPressed (const juce::KeyPress& key)
{
    if (key.getTextCharacter() == 't' || key.getTextCharacter() == 'T' || (tuner.isOpen() && key == juce::KeyPress::escapeKey))
    {
        setTunerOpen (! tuner.isOpen() && key != juce::KeyPress::escapeKey);
        return true;
    }
    // Tab cycles through the chain blocks.
    if (key.getKeyCode() == juce::KeyPress::tabKey)
    {
        const int delta = key.getModifiers().isShiftDown() ? numModules - 1 : 1;
        selectModule ((Module) ((processor.selectedModule + delta) % numModules));
        return true;
    }
    return false;
}

void AmpStackEditor::paint (juce::Graphics& g)
{
    g.fillAll (palette::background);
}

void AmpStackEditor::resized()
{
    // Lay out at the base size and scale, so the design stays pixel-identical at any window size.
    const float scale = (float) getWidth() / baseWidth;
    const auto t = juce::AffineTransform::scale (scale);
    auto r = juce::Rectangle<int> (baseWidth, baseHeight);

    for (auto* c : std::initializer_list<juce::Component*> { &header, &chain, &modulePanel, &libraryPanel, &tuner })
        c->setTransform (t);

    header.setBounds (r.removeFromTop (72));
    tuner.setBounds (r.reduced (16, 8).withTrimmedBottom (8));
    chain.setBounds (r.removeFromTop (96));
    r = r.reduced (16, 0).withTrimmedBottom (16);
    r.removeFromTop (8);
    libraryPanel.setBounds (r.removeFromRight (380));
    r.removeFromRight (16);
    modulePanel.setBounds (r);
}

} // namespace ampstack
