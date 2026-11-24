#include "ChainEditor.h"

#include "shared/core/LibraryFolder.h"
#include "shared/ui/GainControl.h"
#include "shared/ui/TunerDisplay.h"

#include <map>

namespace diesl
{

// --- Header --------------------------------------------------------------------------------------

class ChainEditor::Header : public juce::Component, public juce::TooltipClient, private juce::Timer
{
public:
    Header (ChainEditor& e, ChainProcessor& p)
        : editor (e), processor (p),
          input (p.getState(), ChainProcessor::ids::inGain, "IN"),
          output (p.getState(), ChainProcessor::ids::outGain, "OUT")
    {
        if (p.getState().getParameter ("lim_on") != nullptr)
            output.addSwitch (p.getState(), "lim_on", "LIMIT", "Safety limiter at the very end: catches peaks so the track never clips. Leave it on.");
        prevPreset.onClick = [this] { step (-1); };
        nextPreset.onClick = [this] { step (1); };
        presetButton.onClick = [this] { showPresetMenu(); };
        presetButton.setTooltip ("Choose a preset: the whole chain at once. Each block's own presets are on its page.");
        presetButton.setColour (juce::TextButton::buttonColourId, palette::panelRaised);
        saveButton.setTooltip ("Save your changes (factory presets are saved as a new user preset)");
        saveButton.onClick = [this] {
            const auto name = processor.getCurrentPreset();
            if (name.isEmpty() || processor.getPresets().isFactory (name))
                showSaveAs();
            else
                save (name);
        };
        moreButton.onClick = [this] { showMainMenu(); };
        tunerButton.setClickingTogglesState (false);
        tunerButton.onColour = juce::Colour (0xff3ec9b6);
        tunerButton.setTooltip ("Tuner (T): sing or play one note. Mutes the output while open (switchable in the menu).");
        tunerButton.onClick = [this] { editor.setTunerOpen (! editor.isTunerOpen()); };
        lowLatencyButton.onColour = palette::on;
        lowLatencyButton.setTooltip ("Low latency mode: Tune without its wait for the analysis (about 3 ms instead of 18) and Pitch on its "
                                     "fast shifter. A little less precise; for playing and singing live. Applies to every " + p.getSpec().name + ".");
        lowLatencyButton.onClick = [this] { processor.setLowLatency (! processor.isLowLatency()); };
        for (auto* c : std::initializer_list<juce::Component*> { &prevPreset, &presetButton, &nextPreset, &saveButton, &tunerButton,
                                                                &lowLatencyButton, &input, &output, &moreButton })
            addAndMakeVisible (c);
        startTimerHz (30);
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().reduced (20, 0);
        auto logo = r.removeFromLeft (190);
        auto mark = logo.removeFromLeft (26).withSizeKeepingCentre (22, 22).toFloat();
        const juce::Colour bars[] { juce::Colour (processor.getSpec().colour), palette::accent, juce::Colour (0xffff6fae) };
        for (int i = 0; i < 3; ++i)
        {
            g.setColour (bars[i]);
            g.fillRoundedRectangle (mark.removeFromTop (6.0f).withTrimmedRight ((float) (i % 2) * 6.0f), 2.0f);
            mark.removeFromTop (2.0f);
        }
        logo.removeFromLeft (8);
        g.setColour (palette::text);
        g.setFont (DieslLookAndFeel::font (21.0f, true));
        g.drawText (processor.getSpec().name.toUpperCase(), logo.removeFromTop (logo.getHeight() / 2 + 6), juce::Justification::bottomLeft);
        g.setColour (palette::textDim);
        g.setFont (DieslLookAndFeel::font (11.5f));
        g.drawText ("DIESL AUDIO", logo, juce::Justification::topLeft);

        g.setFont (DieslLookAndFeel::font (12.0f, true));
        auto usage = cpuArea.reduced (0, 6);
        const int line = usage.getHeight() / 3;
        g.setColour (palette::textDim);
        g.drawText (cpuText, usage.removeFromTop (line), juce::Justification::centredRight);
        g.drawText (ramText, usage.removeFromTop (line), juce::Justification::centredRight);
        g.setColour (processor.isLowLatency() ? palette::on : palette::textDim);
        g.drawText (latText, usage, juce::Justification::centredRight);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (20, 10);
        r.removeFromLeft (200);
        moreButton.setBounds (r.removeFromRight (40).withSizeKeepingCentre (40, 40));
        r.removeFromRight (14);
        output.setBounds (r.removeFromRight (165));
        r.removeFromRight (14);
        input.setBounds (r.removeFromRight (165));
        r.removeFromRight (10);
        cpuArea = r.removeFromRight (70);
        r.removeFromRight (10);
        tunerButton.setBounds (r.removeFromRight (44).withSizeKeepingCentre (42, 40));
        r.removeFromRight (6);
        lowLatencyButton.setBounds (r.removeFromRight (44).withSizeKeepingCentre (42, 40));
        r.removeFromRight (16);
        auto presets = r.withSizeKeepingCentre (std::min (r.getWidth(), 430), 38);
        prevPreset.setBounds (presets.removeFromLeft (38));
        presets.removeFromLeft (4);
        saveButton.setBounds (presets.removeFromRight (42).withSizeKeepingCentre (40, 38));
        presets.removeFromRight (6);
        nextPreset.setBounds (presets.removeFromRight (38));
        presets.removeFromRight (4);
        presetButton.setBounds (presets);
    }

    juce::String getTooltip() override
    {
        if (cpuArea.contains (getMouseXYRelative()))
            return "CPU: how much of each audio buffer " + processor.getSpec().name + " needs (this instance). RAM: roughly what it holds "
                   "(delay lines, the reverb's space). LAT: delay it adds and reports to the host. Made of:\n- "
                   + processor.describeLatency().joinIntoString ("\n- ") + "\nLow latency mode (the bolt) shortens Tune and Pitch.";
        return {};
    }

private:
    void timerCallback() override
    {
        input.setLevel (processor.inputPeak.exchange (0.0f));
        output.setLevel (processor.outputPeak.exchange (0.0f));
        output.setSwitchActive (processor.getLimiterReduction() < -0.1f);
        tunerButton.setToggleState (editor.isTunerOpen(), juce::dontSendNotification);
        lowLatencyButton.setToggleState (processor.isLowLatency(), juce::dontSendNotification);

        const auto name = processor.getCurrentPreset();
        const auto label = (name.isEmpty() ? juce::String ("Unsaved settings") : name) + (processor.isDirty() ? "  *" : "");
        if (label != presetButton.getButtonText())
            presetButton.setButtonText (label);

        const double rate = processor.getSampleRate() > 0.0 ? processor.getSampleRate() : 48000.0;
        const auto cpu = "CPU " + juce::String (juce::roundToInt (processor.getCpuLoad() * 100.0)) + " %";
        const auto ram = "RAM " + juce::String (juce::jmax (1, (int) (processor.getMemoryEstimate() / (1024 * 1024)))) + " MB";
        const auto lat = juce::String (processor.isLowLatency() ? "LOW LAT " : "LAT ") + juce::String (processor.getLatencySamples() * 1000.0 / rate, 1) + " ms";
        if (cpu != cpuText || ram != ramText || lat != latText)
        {
            cpuText = cpu;
            ramText = ram;
            latText = lat;
            repaint (cpuArea);
        }
    }

    void step (int delta)
    {
        auto& presets = processor.getPresets();
        const auto next = presets.neighbour (processor.getCurrentPreset(), delta);
        if (next.isNotEmpty())
            editor.guardPresetChange ([this, next] { processor.loadPreset (next); });
    }

    void showPresetMenu()
    {
        auto& presets = processor.getPresets();
        presets.refresh();
        const auto current = processor.getCurrentPreset();
        juce::StringArray all;
        juce::PopupMenu menu;
        // Factory presets by what they are for (Lead, Backing, Effect, Dry ...), each with its hint; then your own.
        for (const auto& source : presets.getSources())
        {
            menu.addSectionHeader (source);
            for (const auto& name : presets.getFactoryNames (source))
            {
                all.add (name);
                juce::PopupMenu::Item item (name + "   " + presets.hintOf (name));
                item.itemID = all.size();
                item.isTicked = name == current;
                menu.addItem (item);
            }
        }
        menu.addSectionHeader ("Your presets");
        const auto user = presets.getUserNames();
        if (user.isEmpty())
            menu.addItem (-1, "Nothing saved yet - change a preset and press Save", false);
        for (const auto& name : user)
        {
            all.add (name);
            menu.addItem (all.size(), name, true, name == current);
        }
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetButton).withMinimumWidth (presetButton.getWidth()),
                            [this, all] (int r) {
                                if (r > 0)
                                    editor.guardPresetChange ([this, name = all[r - 1]] { processor.loadPreset (name); });
                            });
    }

public:
    void save (const juce::String& name)
    {
        if (processor.getPresets().save (name))
            processor.setCurrentPreset (name);
    }

    void showSaveAs (std::function<void()> after = {})
    {
        auto& presets = processor.getPresets();
        const auto current = processor.getCurrentPreset();
        const auto suggestion = current.isEmpty() || presets.isFactory (current) ? presets.suggestUserName (current) : current;
        saveDialog = std::make_unique<juce::AlertWindow> ("Save preset", "Saved to your presets. Factory presets stay unchanged.",
                                                          juce::MessageBoxIconType::NoIcon, this);
        saveDialog->addTextEditor ("name", suggestion);
        saveDialog->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
        saveDialog->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        saveDialog->enterModalState (true, juce::ModalCallbackFunction::create ([this, after] (int result) {
            if (result == 1 && saveDialog != nullptr)
            {
                auto& p = processor.getPresets();
                auto name = saveDialog->getTextEditorContents ("name").trim();
                if (p.getFactoryNames().contains (name))
                    name = p.suggestUserName (name); // never over a factory preset
                save (name);
                if (processor.getCurrentPreset() == name && after)
                    after();
            }
            saveDialog.reset();
        }), false);
    }

private:
    void showText (const juce::String& title, const juce::String& text)
    {
        auto* w = new juce::AlertWindow (title, {}, juce::MessageBoxIconType::NoIcon, this);
        auto* box = new juce::TextEditor();
        box->setMultiLine (true);
        box->setReadOnly (true);
        box->setScrollbarsShown (true);
        box->setFont (DieslLookAndFeel::font (14.0f));
        box->setText (text);
        box->setSize (620, 420);
        w->addCustomComponent (box);
        w->addButton ("Close", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        w->enterModalState (true, juce::ModalCallbackFunction::create ([box] (int) { delete box; }), true);
    }

    void showMainMenu()
    {
        auto& presets = processor.getPresets();
        auto& settings = processor.settings();
        const auto current = processor.getCurrentPreset();
        const bool userPreset = current.isNotEmpty() && ! presets.isFactory (current);
        const auto& spec = processor.getSpec();

        juce::PopupMenu presetsMenu;
        presetsMenu.addItem (1, "Save as new preset...");
        presetsMenu.addItem (2, "Delete \"" + current + "\"", userPreset);
        presetsMenu.addItem (3, "Open your preset folder");
        juce::PopupMenu settingsMenu;
        settingsMenu.addItem (10, "Ask before leaving a preset with unsaved changes", true, settings.getBoolValue ("ask_unsaved", true));
        settingsMenu.addItem (11, "Tuner mutes the output", true, processor.tunerMute.load());
        settingsMenu.addItem (12, "Low latency mode (Tune and Pitch faster)", true, processor.isLowLatency());
        juce::PopupMenu links;
        links.addItem (30, "Open the Spaces folder (the Reverb's real spaces)");
        links.addItem (31, "Diesl Audio on GitHub");
        juce::PopupMenu menu;
        menu.addSubMenu ("Presets", presetsMenu);
        menu.addSubMenu ("Settings", settingsMenu);
        menu.addSubMenu ("Links", links);
        menu.addSeparator();
        menu.addItem (20, "What's new", spec.changelog != nullptr);
        menu.addItem (21, "About " + spec.name + " " + spec.version);

        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&moreButton), [this, current] (int r) {
            auto& s = processor.settings();
            switch (r)
            {
                case 1: showSaveAs(); break;
                case 2:
                    if (processor.getPresets().remove (current))
                        processor.setCurrentPreset ({});
                    break;
                case 3:
                    processor.getPresets().getUserDirectory().createDirectory();
                    processor.getPresets().getUserDirectory().startAsProcess();
                    break;
                case 10: s.setValue ("ask_unsaved", ! s.getBoolValue ("ask_unsaved", true)); break;
                case 11:
                    processor.tunerMute = ! processor.tunerMute.load();
                    s.setValue ("tuner_mute", processor.tunerMute.load());
                    break;
                case 12: processor.setLowLatency (! processor.isLowLatency()); break;
                case 30:
                {
                    const auto dir = libraryFolder().getChildFile ("Spaces");
                    dir.createDirectory();
                    dir.startAsProcess();
                    break;
                }
                case 31: juce::URL ("https://github.com/dieslnikolas/diesl-audio").launchInDefaultBrowser(); break;
                case 20: showText ("What's new", processor.getSpec().changelog()); break;
                case 21:
                {
                    juce::StringArray blocks;
                    for (int i = 0; i < processor.getNumModules(); ++i)
                        blocks.add (processor.getModule (i).getInfo().name);
                    showText ("About", processor.getSpec().name + " " + processor.getSpec().version + " by Diesl Audio\n\n"
                              + processor.getSpec().description + "\n\nChain: " + blocks.joinIntoString (", ") + ".\n\n"
                              "Built on JUCE. The same blocks are plugins of their own (Diesl Gate, Comp, EQ, ...).\n"
                              "Presets: " + processor.getPresets().getUserDirectory().getParentDirectory().getFullPathName() + "\n"
                              "Settings: " + processor.settings().getFile().getFullPathName());
                    break;
                }
                default: break;
            }
        });
    }

    ChainEditor& editor;
    ChainProcessor& processor;
    IconButton prevPreset { "Previous preset", icons::chevron (false) }, nextPreset { "Next preset", icons::chevron (true) };
    juce::TextButton presetButton;
    IconButton saveButton { "Save", icons::save() };
    IconButton tunerButton { "Tuner", icons::tuningFork() };
    IconButton lowLatencyButton { "Low latency mode", icons::bolt() };
    IconButton moreButton { "Menu: presets, settings, links, what's new", icons::hamburger() };
    GainControl input, output;
    juce::String cpuText, ramText, latText;
    juce::Rectangle<int> cpuArea;
    std::unique_ptr<juce::AlertWindow> saveDialog;

    friend class ChainEditor;
};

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

// --- Tuner ---------------------------------------------------------------------------------------

class ChainEditor::TunerOverlay : public juce::Component
{
public:
    explicit TunerOverlay (ChainEditor& e)
        : editor (e),
          display ([&e] (float* d, int n) { e.processor.tunerInput.read (d, n); }, [&e] { return e.processor.getSampleRate(); }, [] { return 440.0; })
    {
        muteButton.setToggleState (e.processor.tunerMute.load(), juce::dontSendNotification);
        muteButton.setTooltip ("Silence the output while the tuner is open");
        muteButton.onClick = [this] {
            editor.processor.tunerMute = muteButton.getToggleState();
            editor.processor.settings().setValue ("tuner_mute", muteButton.getToggleState());
        };
        closeButton.onClick = [this] { editor.setTunerOpen (false); };
        addAndMakeVisible (display);
        addAndMakeVisible (muteButton);
        addAndMakeVisible (closeButton);
        setOpaque (true);
        display.start();
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (palette::background);
        g.fillRoundedRectangle (r, 12.0f);
        g.setColour (palette::outline);
        g.drawRoundedRectangle (r.reduced (0.5f), 12.0f, 1.0f);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (0, 20);
        auto buttons = r.removeFromBottom (60).reduced (40, 10);
        display.setBounds (r);
        auto row = buttons.withSizeKeepingCentre (400, 40);
        muteButton.setBounds (row.removeFromLeft (220));
        closeButton.setBounds (row.removeFromRight (160));
    }

private:
    ChainEditor& editor;
    TunerDisplay display;
    OnOffButton muteButton { "Mute output" };
    juce::TextButton closeButton { "Close tuner" };
};

// --- Editor --------------------------------------------------------------------------------------

ChainEditor::ChainEditor (ChainProcessor& p) : juce::AudioProcessorEditor (p), processor (p)
{
    setLookAndFeel (&lookAndFeel);
    header = std::make_unique<Header> (*this, p);
    addAndMakeVisible (*header);
    for (int i = 0; i < p.getNumModules(); ++i)
    {
        const auto& info = p.getModule (i).getInfo();
        tiles.add (new Tile (*this, i, info.shortName, juce::Colour (info.colour), info.enableId, info.description));
        addAndMakeVisible (tiles.getLast());
    }
    setWantsKeyboardFocus (true);
    setResizable (true, true);
    setResizeLimits (960, 600, baseWidth * 2, baseHeight * 2);
    setSize (baseWidth, baseHeight);
    selectBlock (juce::jlimit (0, p.getNumModules() - 1, p.selectedBlock));
    startTimerHz (4);
}

ChainEditor::~ChainEditor()
{
    processor.tunerActive = false;
    tuner.reset();
    page.reset();
    blockPresets.reset();
    setLookAndFeel (nullptr);
}

void ChainEditor::selectBlock (int index)
{
    selected = juce::jlimit (0, processor.getNumModules() - 1, index);
    processor.selectedBlock = selected;
    page.reset();
    blockPresets.reset();
    power.reset();
    auto& m = processor.getModule (selected);
    const juce::Colour colour (m.getInfo().colour);
    power = std::make_unique<PowerButton> (processor.getState(), m.getInfo().enableId, colour);
    addAndMakeVisible (*power);
    blockPresets = std::make_unique<BlockPresetBar> (processor.getState(), BlockPresetSpec::forModule (m), colour);
    addAndMakeVisible (*blockPresets);
    page = m.createPage (processor.getState());
    addAndMakeVisible (*page);
    if (tuner != nullptr)
        tuner->toFront (false);
    for (auto* t : tiles)
        t->repaint();
    resized();
    repaint();
}

void ChainEditor::setTunerOpen (bool open)
{
    if (open == isTunerOpen())
        return;
    processor.tunerActive = open;
    if (open)
    {
        tuner = std::make_unique<TunerOverlay> (*this);
        addAndMakeVisible (*tuner);
        resized();
    }
    else
        tuner.reset();
}

bool ChainEditor::isTunerOpen() const { return tuner != nullptr; }

void ChainEditor::guardPresetChange (std::function<void()> change)
{
    if (! processor.isDirty() || ! processor.settings().getBoolValue ("ask_unsaved", true))
    {
        change();
        return;
    }
    const auto name = processor.getCurrentPreset();
    unsavedPanel.ask (*this, name, processor.describeUnsavedChanges(), processor.getPresets().isFactory (name),
                      [this, change, name] (UnsavedPanel::Choice choice) {
                          switch (choice)
                          {
                              case UnsavedPanel::Choice::discard: change(); break;
                              case UnsavedPanel::Choice::save:
                                  header->save (name);
                                  change();
                                  break;
                              case UnsavedPanel::Choice::saveAsNew: header->showSaveAs (change); break;
                              case UnsavedPanel::Choice::cancel: break;
                          }
                      });
}

bool ChainEditor::keyPressed (const juce::KeyPress& key)
{
    if (key.getTextCharacter() == 't' || key.getTextCharacter() == 'T' || (isTunerOpen() && key == juce::KeyPress::escapeKey))
    {
        setTunerOpen (! isTunerOpen() && key != juce::KeyPress::escapeKey);
        return true;
    }
    if (key.getKeyCode() == juce::KeyPress::tabKey)
    {
        const int n = processor.getNumModules();
        selectBlock ((selected + (key.getModifiers().isShiftDown() ? n - 1 : 1)) % n);
        return true;
    }
    return false;
}

void ChainEditor::paint (juce::Graphics& g)
{
    g.fillAll (palette::background);
    auto r = panelArea.toFloat();
    g.setColour (palette::panel);
    g.fillRoundedRectangle (r, 12.0f);
    g.setColour (palette::outline);
    g.drawRoundedRectangle (r.reduced (0.5f), 12.0f, 1.0f);

    const auto& info = processor.getModule (selected).getInfo();
    auto head = panelArea.reduced (24, 18).removeFromTop (56);
    g.setColour (juce::Colour (info.colour));
    g.fillRoundedRectangle (head.removeFromLeft (6).toFloat().reduced (0.0f, 4.0f), 3.0f);
    head.removeFromLeft (14);
    head.removeFromRight (50 + BlockPresetBar::preferredWidth);
    g.setColour (palette::text);
    g.setFont (DieslLookAndFeel::font (24.0f, true));
    g.drawText (info.name, head.removeFromTop (30), juce::Justification::centredLeft);
    g.setColour (palette::textDim);
    g.setFont (DieslLookAndFeel::font (14.0f));
    g.drawFittedText (info.description, head, juce::Justification::topLeft, 1, 0.8f);
}

void ChainEditor::resized()
{
    auto r = getLocalBounds();
    header->setBounds (r.removeFromTop (68));
    auto strip = r.removeFromTop (58).reduced (16, 6);
    const int w = strip.getWidth() / std::max (1, tiles.size());
    for (auto* t : tiles)
        t->setBounds (strip.removeFromLeft (w));

    panelArea = r.reduced (16, 0).withTrimmedBottom (16);
    if (tuner != nullptr)
        tuner->setBounds (panelArea);
    auto inner = panelArea.reduced (24, 18);
    auto head = inner.removeFromTop (56);
    if (power != nullptr)
        power->setBounds (head.removeFromRight (40).withSizeKeepingCentre (36, 36));
    head.removeFromRight (10);
    if (blockPresets != nullptr)
        blockPresets->setBounds (head.removeFromTop (30).removeFromRight (BlockPresetBar::preferredWidth));
    inner.removeFromTop (16);
    if (page != nullptr)
        page->setBounds (inner);
}

void ChainEditor::timerCallback()
{
    // The tiles follow on / off from presets and automation.
    for (auto* t : tiles)
        t->repaint();
}

} // namespace diesl
