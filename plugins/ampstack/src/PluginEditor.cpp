#include "PluginEditor.h"

#include "dsp/NamAmp.h"

namespace ampstack
{

KitItems kitItemsWithChecks()
{
    auto items = soundKit();
    for (auto& item : items)
    {
        if (item.folder.startsWith ("Spaces/"))
            continue;
        item.extraCheck = [folder = item.folder] {
            juce::StringArray problems;
            const auto presetsDir = Library::dataDirectory().getChildFile ("Presets").getChildFile ("Factory");
            for (const auto& pf : presetsDir.findChildFiles (juce::File::findFiles, true, "*.ampstack"))
                if (auto xml = juce::XmlDocument::parse (pf))
                {
                    juce::StringArray attrs { "model", "impulse" };
                    for (int i = 0; i < numPedals; ++i)
                        attrs.add (AmpStackProcessor::pedalAttribute (i));
                    for (const auto& attr : attrs)
                    {
                        const auto ref = xml->getStringAttribute (attr);
                        if (Library::isReference (ref) && ref.substring (1).upToFirstOccurrenceOf ("|", false, false) == folder
                            && Library::resolve (ref, true) == juce::File())
                            problems.addIfNotAlreadyThere ("no file matches \"" + ref.fromFirstOccurrenceOf ("|", false, false)
                                                           + "\" (preset " + pf.getFileNameWithoutExtension() + ")");
                    }
                }
            return problems;
        };
    }
    return items;
}

diesl::SoundKitPanel::Options kitOptions (AmpStackProcessor& p)
{
    diesl::SoundKitPanel::Options o;
    o.intro = "The factory presets use these free amps and cabinets";
    o.allSet = "All set. Every factory preset has its amp and cabinet - pick one and play.\n"
               "Optional: more amps and full rigs, and the spaces at the bottom: real rooms for the Reverb's Real space mode (OpenAIR, CC BY 4.0).";
    o.loadCapture = [] (const juce::File& f) {
        std::string error;
        return NamAmp::load (f.getFullPathName().toStdString(), 48000.0, 512, error) == nullptr ? juce::String (error) : juce::String();
    };
    o.getShowAtStart = [&p] { return p.getLibrary().getSetting ("kit_at_start", true); };
    o.setShowAtStart = [&p] (bool on) { p.getLibrary().setSetting ("kit_at_start", on); };
    return o;
}

AmpStackEditor::AmpStackEditor (AmpStackProcessor& p)
    : juce::AudioProcessorEditor (p), processor (p), header (p), chain (p), modulePanel (p), libraryPanel (p), tuner (p), kit (kitItemsWithChecks(), kitOptions (p)), tone3000 (p)
{
    setLookAndFeel (&lookAndFeel);
    juce::LookAndFeel::setDefaultLookAndFeel (&lookAndFeel);

    addAndMakeVisible (header);
    addAndMakeVisible (chain);
    addAndMakeVisible (modulePanel);
    addAndMakeVisible (libraryPanel);
    addAndMakeVisible (libraryToggle);
    libraryToggle.solid = true;
    libraryToggle.onClick = [this] { setLibraryOpen (true, true); };
    libraryPanel.onHide = [this] { setLibraryOpen (false, true); };
    header.onLibraryToggled = [this] { setLibraryOpen (processor.getLibrary().getSetting ("library_open", true), true); };
    libraryOpen = processor.getLibrary().getSetting ("library_open", true);
    addChildComponent (tuner);
    addChildComponent (kit);
    kit.onClose = [this] { kit.setOpen (false); };
    header.onOpenKit = [this] { kit.setOpen (true); };
    modulePanel.onOpenKit = [this] { kit.setOpen (true); };
    addChildComponent (tone3000);
    tone3000.onClose = [this] { tone3000.setOpen (false); };
    kit.onChanged = [this] {
        // New files: the library lists them, a Reverb space a preset asked for loads, and once everything the presets
        // need is there the loaded preset is loaded again to pick its files up.
        auto& lib = processor.getLibrary();
        for (auto kind : { Library::Kind::amp, Library::Kind::pedal, Library::Kind::cab })
            lib.rescan (kind);
        processor.getReverb().kitChanged();
        header.kitWarning.update();
        const bool complete = kit.isComplete();
        if (complete && ! kitWasComplete)
            if (const auto name = processor.getPresets().getCurrentName(); name.isNotEmpty())
                processor.getPresets().load (name);
        kitWasComplete = complete;
    };
    kitWasComplete = kit.isComplete();
    kit.onSignInNeeded = [this] {
        tone3000.setOpen (true);
        tone3000.showGuide (true);
    };
    header.onOpenTone3000 = [this] { tone3000.setOpen (true); };
    libraryPanel.onGetMore = [this] { tone3000.setOpen (true); };
    header.tunerButton.onClick = [this] { setTunerOpen (header.tunerButton.getToggleState()); };
    tuner.onClose = [this] { setTunerOpen (false); };

    chain.onSelect = [this] (Module m) { selectModule (m); };
    modulePanel.neighbour = [this] (Library::Kind k, const juce::File& current, int delta) {
        return libraryOpen ? libraryPanel.neighbour (k, current, delta) : processor.getLibrary().step (k, current, delta);
    };
    modulePanel.onBrowse = [this] (Library::Kind k) {
        if (! libraryOpen)
            setLibraryOpen (true, true);
        libraryPanel.showKind (k);
        libraryPanel.focusList();
    };

    // Fixed layout, scalable as a whole: drag the corner and everything grows in proportion.
    footer.setSampleRate (processor.getSampleRate());
    addAndMakeVisible (footer);
    setResizable (true, true);
    setResizeLimits (baseWidth * 3 / 4, baseHeight * 3 / 4, baseWidth * 2, baseHeight * 2);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio ((double) baseWidth / baseHeight);
    setSize (baseWidth, baseHeight);
    setWantsKeyboardFocus (true);

    selectModule ((Module) processor.selectedModule);

    // First run (or anything still missing): show where to get the amps and cabinets.
    if (! kit.isComplete() && processor.getLibrary().getSetting ("kit_at_start", true))
        kit.setOpen (true);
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
    // A hidden library stays hidden; only Browse (or its tab) brings it back.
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
    for (auto* c : std::initializer_list<juce::Component*> { &header, &chain, &modulePanel, &libraryPanel, &tuner, &kit, &tone3000, &libraryToggle, &footer })
        c->setTransform (t);
    layoutPanels (false);
}

void AmpStackEditor::layoutPanels (bool animate)
{
    auto r = juce::Rectangle<int> (baseWidth, baseHeight);
    footer.setBounds (r.removeFromBottom (diesl::FooterBar::height));
    header.setBounds (r.removeFromTop (72));
    tuner.setBounds (r.reduced (16, 8).withTrimmedBottom (8));
    kit.setBounds (r.reduced (16, 8).withTrimmedBottom (8));
    tone3000.setBounds (r.reduced (16, 8).withTrimmedBottom (8));
    chain.setBounds (r.removeFromTop (110));
    r = r.reduced (16, 0).withTrimmedBottom (16);
    r.removeFromTop (8);

    // The library slides in from the right. Hidden, it leaves no gutter: a small tab on the corner of
    // the block panel brings it back; open, its own chevron hides it.
    constexpr int libraryWidth = 380, gap = 16;
    const auto libraryBounds = libraryOpen ? r.removeFromRight (libraryWidth)
                                           : juce::Rectangle<int> (baseWidth + 20, r.getY(), libraryWidth, r.getHeight());
    if (libraryOpen)
        r.removeFromRight (gap);
    libraryToggle.setVisible (! libraryOpen);
    libraryToggle.setBounds (juce::Rectangle<int> (34, 34).withCentre ({ r.getRight() - 30, r.getCentreY() }));
    libraryToggle.toFront (false);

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
