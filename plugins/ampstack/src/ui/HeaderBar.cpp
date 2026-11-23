#include "HeaderBar.h"

#include "../SoundKit.h"

#include <map>

#include "ChangelogData.h"

namespace ampstack
{

GainControl::GainControl (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::String& label)
    : name (label)
{
    knob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    knob.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    knob.setColour (juce::Slider::rotarySliderFillColourId, palette::accent);
    knob.setMouseDragSensitivity (220);
    knob.setTooltip (label == "IN" ? "Input gain before the chain (double-click: 0 dB)" : "Master output (double-click: 0 dB)");
    knob.onValueChange = [this] { repaint(); };
    addAndMakeVisible (knob);
    addAndMakeVisible (meter);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, paramId, knob);
    knob.setDoubleClickReturnValue (true, 0.0);
}

namespace
{
    // Small text pill: green outline when on, red when off, filled while it is working.
    class Pill : public juce::ToggleButton
    {
    public:
        explicit Pill (const juce::String& t) : juce::ToggleButton (t) {}
        bool active = false;
        void paintButton (juce::Graphics& g, bool over, bool) override
        {
            const auto colour = getToggleState() ? palette::on : palette::off;
            auto r = getLocalBounds().toFloat().reduced (1.0f);
            if (getToggleState() && active)
            {
                g.setColour (colour.withAlpha (0.35f));
                g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
            }
            g.setColour (colour.withAlpha (over ? 1.0f : 0.8f));
            g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.2f);
            g.setFont (DieslLookAndFeel::font (10.5f, true));
            g.drawText (getButtonText(), r, juce::Justification::centred);
        }
    };
} // namespace

void GainControl::addSwitch (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::String& label)
{
    pill = std::make_unique<Pill> (label);
    pill->setTooltip (parameterHelp (paramId) + " Lights up while it is catching peaks.");
    pillAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (state, paramId, *pill);
    addAndMakeVisible (*pill);
    resized();
}

void GainControl::setSwitchActive (bool limiting)
{
    if (auto* p = dynamic_cast<Pill*> (pill.get()); p != nullptr && p->active != limiting)
    {
        p->active = limiting;
        p->repaint();
    }
}

void GainControl::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().withTrimmedRight (56).reduced (0, 8);
    auto top = r.removeFromTop (18);
    g.setColour (palette::textDim);
    g.setFont (DieslLookAndFeel::font (12.0f, true));
    g.drawText (name, top, juce::Justification::centredLeft);
    g.setColour (palette::text);
    g.setFont (DieslLookAndFeel::font (12.5f));
    g.drawText (knob.getTextFromValue (knob.getValue()), top, juce::Justification::centredRight);
}

void GainControl::resized()
{
    auto r = getLocalBounds();
    knob.setBounds (r.removeFromRight (50).withSizeKeepingCentre (48, 48));
    r.removeFromRight (6);
    meter.setBounds (r.reduced (0, 8).withTrimmedTop (24).withHeight (8));
    if (pill != nullptr)
        pill->setBounds (r.reduced (0, 8).removeFromTop (18).withSizeKeepingCentre (46, 16).translated (-6, 0));
}

HeaderBar::HeaderBar (AmpStackProcessor& p)
    : processor (p),
      input (p.getState(), ids::inGain, "IN"),
      output (p.getState(), ids::outGain, "OUT")
{
    output.addSwitch (p.getState(), ids::limOn, "LIMIT");
    auto& presets = processor.getPresets();
    prevPreset.onClick = [this] { guardPresetChange ([this] { processor.getPresets().step (-1); }); };
    nextPreset.onClick = [this] { guardPresetChange ([this] { processor.getPresets().step (1); }); };
    presetButton.onClick = [this] { showPresetMenu(); };
    presetButton.setTooltip ("Choose a preset");
    saveButton.setTooltip ("Save your changes (factory presets are saved as a new user preset)");
    saveButton.onClick = [this] {
        auto& pm = processor.getPresets();
        const auto name = pm.getCurrentName();
        if (name.isEmpty() || pm.isFactory (name))
            showSaveAs();
        else
            pm.save (name);
    };
    moreButton.setTooltip ("Presets, settings, version and what's new");
    moreButton.onClick = [this] { showMainMenu(); };

    kitWarning.setColour (juce::TextButton::buttonColourId, palette::off.withAlpha (0.25f));
    kitWarning.setColour (juce::TextButton::textColourOffId, palette::text);
    kitWarning.setTooltip ("Some amps or cabinets the factory presets need are not downloaded yet. Click to see what and where.");
    kitWarning.onClick = [this] { if (onOpenKit) onOpenKit(); };
    addChildComponent (kitWarning);

    tunerButton.setClickingTogglesState (true);
    tunerButton.onColour = juce::Colour (0xff3ec9b6);
    tunerButton.setTooltip ("Tuner (T). Mutes the output while open.");

    // Low latency mode, also in menu > Settings (#31): lit while on.
    lowLatencyButton.onColour = palette::on;
    lowLatencyButton.setTooltip ("Low latency mode: captures run without resampling and Pitch uses its fast shifter "
                                 "(about 3 ms instead of 10.6 on pick attacks, a bit more wobble). Applies to every AmpStack.");
    lowLatencyButton.setToggleState (processor.isLowLatency(), juce::dontSendNotification);
    lowLatencyButton.onClick = [this] {
        processor.setLowLatency (! processor.isLowLatency());
        lowLatencyButton.setToggleState (processor.isLowLatency(), juce::dontSendNotification);
    };

    for (auto* c : std::initializer_list<juce::Component*> { &tunerButton, &lowLatencyButton, &prevPreset, &nextPreset, &presetButton, &saveButton, &moreButton,
                                                            &input, &output })
        addAndMakeVisible (c);


    presets.addChangeListener (this);
    updatePresetLabel();
    startTimerHz (30);
}

HeaderBar::~HeaderBar() { processor.getPresets().removeChangeListener (this); }

void HeaderBar::updatePresetLabel()
{
    auto& presets = processor.getPresets();
    const auto name = presets.getCurrentName();
    presetButton.setButtonText ((name.isEmpty() ? juce::String ("Unsaved settings") : name) + (presets.isDirty() ? "  *" : ""));
}

void HeaderBar::changeListenerCallback (juce::ChangeBroadcaster*) { updatePresetLabel(); }

void HeaderBar::showPresetMenu()
{
    auto& presets = processor.getPresets();
    const auto current = presets.getCurrentName();
    juce::StringArray all;
    juce::PopupMenu menu;

    // Factory presets grouped by their folder (genres, Special); the genre prefix in the name is dropped
    // inside its own submenu. User presets: top-level ones directly, subfolders as submenus.
    auto addGrouped = [&] (const juce::StringArray& names, bool factory)
    {
        std::map<juce::String, juce::PopupMenu> groups;
        juce::StringArray order;
        for (const auto& name : names)
        {
            all.add (name);
            auto group = presets.groupOf (name);
            if (factory && group.isEmpty())
                group = name.contains (" - ") ? name.upToFirstOccurrenceOf (" - ", false, false) : juce::String ("Special");
            if (group.isEmpty())
            {
                menu.addItem (all.size(), name, true, name == current);
                continue;
            }
            const auto label = name.startsWith (group + " - ") ? name.fromFirstOccurrenceOf (" - ", false, false) : name;
            if (! order.contains (group))
                order.add (group);
            groups[group].addItem (all.size(), label, true, name == current);
        }
        order.sortNatural();
        // Special goes last among the factory folders.
        if (order.removeString ("Special"), groups.count ("Special"))
            order.add ("Special");
        for (const auto& g : order)
            menu.addSubMenu (g, groups[g], true, nullptr, presets.groupOf (current) == g);
    };

    menu.addSectionHeader ("Factory");
    addGrouped (presets.getFactoryNames(), true);

    menu.addSectionHeader ("User");
    const auto user = presets.getUserNames();
    if (user.isEmpty())
        menu.addItem (-1, "Nothing saved yet - edit a preset and press Save", false);
    addGrouped (user, false);

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetButton).withMinimumWidth (presetButton.getWidth()),
                        [this, all] (int r) {
                            if (r > 0)
                                guardPresetChange ([this, name = all[r - 1]] { processor.getPresets().load (name); });
                        });
}

void HeaderBar::guardPresetChange (std::function<void()> change)
{
    auto& presets = processor.getPresets();
    if (! presets.isDirty() || ! processor.getLibrary().getSetting ("ask_unsaved", true))
    {
        change();
        return;
    }

    auto* parent = getParentComponent();
    if (parent == nullptr)
    {
        change();
        return;
    }
    const auto name = presets.getCurrentName();
    unsavedPanel.ask (*parent, name, processor.describeUnsavedChanges(), presets.isFactory (name),
                      [this, change, name] (UnsavedPanel::Choice choice) {
                          auto& pm = processor.getPresets();
                          switch (choice)
                          {
                              case UnsavedPanel::Choice::discard: change(); break;
                              case UnsavedPanel::Choice::save:
                                  if (pm.save (name))
                                      change();
                                  break;
                              case UnsavedPanel::Choice::saveAsNew: showSaveAs (change); break;
                              case UnsavedPanel::Choice::cancel: break;
                          }
                      });
}

void HeaderBar::showSaveAs (std::function<void()> after)
{
    auto& pm = processor.getPresets();
    const auto current = pm.getCurrentName();
    const auto suggestion = current.isEmpty() || pm.isFactory (current) ? pm.suggestUserName (current) : current;

    saveDialog = std::make_unique<juce::AlertWindow> ("Save preset", "Saved to your user presets. Factory presets stay unchanged.",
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
            if (p.save (name) && after)
                after();
        }
        saveDialog.reset();
    }), false);
}

void HeaderBar::showText (const juce::String& title, const juce::String& text)
{
    auto* w = new juce::AlertWindow (title, {}, juce::MessageBoxIconType::NoIcon, this);
    auto* editor = new juce::TextEditor();
    editor->setMultiLine (true);
    editor->setReadOnly (true);
    editor->setScrollbarsShown (true);
    editor->setFont (DieslLookAndFeel::font (14.0f));
    editor->setText (text);
    editor->setSize (620, 420);
    w->addCustomComponent (editor);
    w->addButton ("Close", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create ([editor] (int) { delete editor; }), true);
}

void HeaderBar::showMainMenu()
{
    auto& pm = processor.getPresets();
    auto& lib = processor.getLibrary();
    const auto current = pm.getCurrentName();
    const bool userPreset = current.isNotEmpty() && ! pm.isFactory (current);

    juce::PopupMenu presetsMenu;
    presetsMenu.addItem (1, "Save as new user preset...");
    presetsMenu.addItem (2, "Delete \"" + current + "\"", userPreset);
    presetsMenu.addItem (3, "Open user preset folder");

    juce::PopupMenu settings;
    settings.addItem (10, "Ask before leaving a preset with unsaved changes", true, lib.getSetting ("ask_unsaved", true));
    settings.addItem (11, "Tuner mutes the output", true, lib.getSetting ("tuner_mute", true));
    settings.addItem (12, "Show the library panel", true, lib.getSetting ("library_open", true));
    settings.addItem (13, "Low latency mode (captures without resampling, fast Pitch)", true, processor.isLowLatency());

    juce::PopupMenu menu;
    menu.addSubMenu ("Presets", presetsMenu);
    menu.addSubMenu ("Settings", settings);
    menu.addSeparator();
    menu.addItem (40, "Sound kit: get the amps and cabinets for the presets...");
    menu.addSeparator();
    juce::PopupMenu links;
    links.addItem (30, "Get more amp and pedal captures (TONE3000)");
    links.addItem (31, "Open the AmpStack library folder");
    links.addItem (32, "AmpStack on GitHub");
    menu.addSubMenu ("Get sounds and links", links);
    menu.addSeparator();
    menu.addItem (20, "What's new");
    menu.addItem (21, juce::String ("About AmpStack ") + AMPSTACK_VERSION);
    menu.addItem (22, "Check for updates (coming soon)", false);

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&moreButton), [this, current] (int r) {
        auto& library = processor.getLibrary();
        switch (r)
        {
            case 1: showSaveAs(); break;
            case 2: processor.getPresets().remove (current); break;
            case 3: processor.getPresets().getUserDirectory().revealToUser(); break;
            case 10: library.setSetting ("ask_unsaved", ! library.getSetting ("ask_unsaved", true)); break;
            case 11:
                library.setSetting ("tuner_mute", ! library.getSetting ("tuner_mute", true));
                processor.tunerMute = library.getSetting ("tuner_mute", true);
                break;
            case 12:
                library.setSetting ("library_open", ! library.getSetting ("library_open", true));
                if (onLibraryToggled)
                    onLibraryToggled();
                break;
            case 13: processor.setLowLatency (! processor.isLowLatency()); break;
            case 40: if (onOpenKit) onOpenKit(); break;
            case 30: juce::URL ("https://www.tone3000.com").launchInDefaultBrowser(); break;
            case 31: Library::dataDirectory().startAsProcess(); break;
            case 32: juce::URL ("https://github.com/dieslnikolas/diesl-audio").launchInDefaultBrowser(); break;
            case 20: showText ("What's new", ampstackChangelog()); break;
            case 21:
                showText ("About", juce::String ("AmpStack ") + AMPSTACK_VERSION + " by Diesl Audio\n\n"
                          "A native Linux guitar rig: NAM captures, pedal, cab IR, dynamics, EQ, doubler, delay,\n"
                          "reverb, bass sim and a tuner.\n\n"
                          "Built on JUCE and Neural Amp Modeler core (Steven Atkinson, MIT).\n"
                          "Presets: " + PresetManager::defaultDirectory().getFullPathName() + "\n"
                          "Settings: " + Library::defaultSettingsFile().getFullPathName());
                break;
            default: break;
        }
    });
}

void HeaderBar::timerCallback()
{
    input.setLevel (processor.inputPeak.exchange (0.0f));
    output.setLevel (processor.outputPeak.exchange (0.0f));
    output.setSwitchActive (processor.getLimiterReduction() < -0.1f);

    if (--kitCheckCountdown <= 0)
    {
        kitCheckCountdown = 60; // every ~2 s
        // The optional items (the Reverb's spaces) do not count: the warning is about what the presets need.
        int ready = 0, required = 0;
        for (const auto& item : soundKit())
            if (! item.optional)
            {
                ++required;
                ready += kitFiles (item).isEmpty() ? 0 : 1;
            }
        const bool show = ready < required;
        kitWarning.setButtonText ("SOUND KIT " + juce::String (ready) + "/" + juce::String (required));
        if (show != kitWarning.isVisible())
        {
            kitWarning.setVisible (show);
            resized();
        }
    }

    if (lowLatencyButton.getToggleState() != processor.isLowLatency())
        lowLatencyButton.setToggleState (processor.isLowLatency(), juce::dontSendNotification);

    const auto text = "CPU " + juce::String (juce::roundToInt (processor.getCpuLoad() * 100.0)) + " %";
    const auto ram = "RAM " + juce::String (juce::jmax (1, (int) (processor.getMemoryEstimate() / (1024 * 1024)))) + " MB";
    const double rate = processor.getSampleRate() > 0.0 ? processor.getSampleRate() : 48000.0;
    const auto lat = juce::String (processor.isLowLatency() ? "LOW LAT " : "LAT ")
                     + juce::String (processor.getLatencySamples() * 1000.0 / rate, 1) + " ms";
    if (text != cpuText || ram != ramText || lat != latText)
    {
        cpuText = text;
        ramText = ram;
        latText = lat;
        repaint (cpuArea);
    }
}

juce::String HeaderBar::getTooltip()
{
    if (cpuArea.contains (getMouseXYRelative()))
        return "CPU: how much of each audio buffer AmpStack itself needs (this instance only, not the whole computer). "
               "RAM: roughly what this instance holds - captures, cabinet IRs, delay and reverb memory.\n"
               "LAT: delay AmpStack adds and reports to the host. Made of:\n- "
               + processor.describeLatency().joinIntoString ("\n- ")
               + "\nLow latency mode (the bolt next to the tuner) runs captures without resampling and Pitch fast.";
    return {};
}

void HeaderBar::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().reduced (20, 0);

    // Brand mark: three stacked bars (a tiny "stack") and the name.
    auto logo = r.removeFromLeft (190);
    auto mark = logo.removeFromLeft (26).withSizeKeepingCentre (22, 22).toFloat();
    const juce::Colour bars[] { juce::Colour (0xff3ec9b6), palette::accent, juce::Colour (0xffff6fae) };
    for (int i = 0; i < 3; ++i)
    {
        g.setColour (bars[i]);
        g.fillRoundedRectangle (mark.removeFromTop (6.0f).withTrimmedRight ((float) (i % 2) * 6.0f), 2.0f);
        mark.removeFromTop (2.0f);
    }
    logo.removeFromLeft (8);
    g.setColour (palette::text);
    g.setFont (DieslLookAndFeel::font (21.0f, true));
    g.drawText ("AMPSTACK", logo.removeFromTop (logo.getHeight() / 2 + 6), juce::Justification::bottomLeft);
    g.setColour (palette::textDim);
    g.setFont (DieslLookAndFeel::font (11.5f));
    g.drawText ("DIESL AUDIO", logo, juce::Justification::topLeft);

    g.setColour (palette::textDim);
    g.setFont (DieslLookAndFeel::font (13.0f, true));
    g.setFont (DieslLookAndFeel::font (12.0f, true));
    auto usage = cpuArea.reduced (0, 6);
    const int line = usage.getHeight() / 3;
    g.drawText (cpuText, usage.removeFromTop (line), juce::Justification::centredRight);
    g.drawText (ramText, usage.removeFromTop (line), juce::Justification::centredRight);
    g.setColour (processor.isLowLatency() ? palette::on : palette::textDim);
    g.drawText (latText, usage, juce::Justification::centredRight);

}

void HeaderBar::resized()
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
    r.removeFromRight (10);
    if (kitWarning.isVisible())
    {
        kitWarning.setBounds (r.removeFromRight (120).withSizeKeepingCentre (120, 38));
        r.removeFromRight (10);
    }
    r.removeFromRight (6);

    auto presets = r.withSizeKeepingCentre (std::min (r.getWidth(), 470), 38);
    prevPreset.setBounds (presets.removeFromLeft (38));
    presets.removeFromLeft (4);
    saveButton.setBounds (presets.removeFromRight (42).withSizeKeepingCentre (40, 38));
    presets.removeFromRight (6);
    nextPreset.setBounds (presets.removeFromRight (38));
    presets.removeFromRight (4);
    presetButton.setBounds (presets);
}

} // namespace ampstack
