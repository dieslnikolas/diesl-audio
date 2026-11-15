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
    addAndMakeVisible (libraryToggle);
    libraryToggle.setTooltip ("Show or hide the library (L)");
    libraryToggle.onClick = [this] { setLibraryOpen (! libraryOpen, true); };
    header.onLibraryToggled = [this] { setLibraryOpen (processor.getLibrary().getSetting ("library_open", true), true); };
    libraryOpen = processor.getLibrary().getSetting ("library_open", true);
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

void AmpStackEditor::setLibraryOpen (bool open, bool animate)
{
    libraryOpen = open;
    processor.getLibrary().setSetting ("library_open", open);
    // Picking an amp, pedal or cab needs the library; its block opens it again.
    layoutPanels (animate);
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
    if ((m == Module::amp || m == Module::pedal || m == Module::cab) && ! libraryOpen)
        setLibraryOpen (true, true);
    if (m == Module::amp)
        libraryPanel.showKind (Library::Kind::amp);
    else if (m == Module::pedal)
        libraryPanel.showKind (Library::Kind::pedal);
    else if (m == Module::cab)
        libraryPanel.showKind (Library::Kind::cab);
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
    if (key.getTextCharacter() == 'l' || key.getTextCharacter() == 'L')
    {
        setLibraryOpen (! libraryOpen, true);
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
    for (auto* c : std::initializer_list<juce::Component*> { &header, &chain, &modulePanel, &libraryPanel, &tuner, &libraryToggle })
        c->setTransform (t);
    layoutPanels (false);
}

void AmpStackEditor::layoutPanels (bool animate)
{
    auto r = juce::Rectangle<int> (baseWidth, baseHeight);
    header.setBounds (r.removeFromTop (72));
    tuner.setBounds (r.reduced (16, 8).withTrimmedBottom (8));
    chain.setBounds (r.removeFromTop (110));
    r = r.reduced (16, 0).withTrimmedBottom (16);
    r.removeFromTop (8);

    // The library slides in from the right; a slim handle stays visible to pull it back.
    constexpr int libraryWidth = 380, handleWidth = 22, gap = 10;
    auto handle = r.removeFromRight (handleWidth);
    const auto libraryBounds = libraryOpen ? r.removeFromRight (libraryWidth).translated (handleWidth, 0)
                                           : juce::Rectangle<int> (baseWidth + 20, r.getY(), libraryWidth, r.getHeight());
    if (libraryOpen)
    {
        handle = handle.withX (libraryBounds.getX() - handleWidth - gap / 2);
        r.removeFromRight (gap);
    }
    libraryToggle.setButtonText (libraryOpen ? ">" : "<");
    libraryToggle.setBounds (handle.withSizeKeepingCentre (handleWidth, 90));

    if (animate)
    {
        auto& animator = juce::Desktop::getInstance().getAnimator();
        animator.animateComponent (&libraryPanel, libraryBounds, 1.0f, 220, false, 0.3, 0.3);
        animator.animateComponent (&modulePanel, r, 1.0f, 220, false, 0.3, 0.3);
    }
    else
    {
        libraryPanel.setBounds (libraryBounds);
        modulePanel.setBounds (r);
    }
}

} // namespace ampstack
