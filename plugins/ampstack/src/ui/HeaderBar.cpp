#include "HeaderBar.h"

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

void GainControl::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().withTrimmedRight (56).reduced (0, 8);
    auto top = r.removeFromTop (18);
    g.setColour (palette::textDim);
    g.setFont (AmpLookAndFeel::font (12.0f, true));
    g.drawText (name, top, juce::Justification::centredLeft);
    g.setColour (palette::text);
    g.setFont (AmpLookAndFeel::font (12.5f));
    g.drawText (knob.getTextFromValue (knob.getValue()), top, juce::Justification::centredRight);
}

void GainControl::resized()
{
    auto r = getLocalBounds();
    knob.setBounds (r.removeFromRight (50).withSizeKeepingCentre (48, 48));
    r.removeFromRight (6);
    meter.setBounds (r.reduced (0, 8).withTrimmedTop (24).withHeight (8));
}

HeaderBar::HeaderBar (AmpStackProcessor& p)
    : processor (p),
      input (p.getState(), ids::inGain, "IN"),
      output (p.getState(), ids::outGain, "OUT")
{
    auto& presets = processor.getPresets();
    prevPreset.onClick = [&presets] { presets.step (-1); };
    nextPreset.onClick = [&presets] { presets.step (1); };
    presetButton.onClick = [this] { showPresetMenu(); };
    presetButton.setTooltip ("Choose a preset");
    saveButton.setTooltip ("Save over the current preset");
    saveButton.onClick = [this] {
        const auto name = processor.getPresets().getCurrentName();
        name.isEmpty() ? showSaveAs() : (void) processor.getPresets().save (name);
    };
    moreButton.onClick = [this] {
        juce::PopupMenu menu;
        const auto current = processor.getPresets().getCurrentName();
        menu.addItem (1, "Save as new preset...");
        menu.addItem (2, "Delete \"" + current + "\"", current.isNotEmpty());
        menu.addItem (3, "Open preset folder");
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&moreButton), [this, current] (int r) {
            if (r == 1)
                showSaveAs();
            else if (r == 2)
                processor.getPresets().remove (current);
            else if (r == 3)
                PresetManager::defaultDirectory().revealToUser();
        });
    };

    tunerButton.setClickingTogglesState (true);
    tunerButton.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff3ec9b6));
    tunerButton.setTooltip ("Tuner (T). Mutes the output while open.");

    for (auto* c : std::initializer_list<juce::Component*> { &tunerButton, &prevPreset, &nextPreset, &presetButton, &saveButton, &moreButton,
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
    const auto names = presets.getPresetNames();
    juce::PopupMenu menu;
    for (int i = 0; i < names.size(); ++i)
        menu.addItem (i + 1, names[i], true, names[i] == presets.getCurrentName());
    if (names.isEmpty())
        menu.addItem (-1, "No presets yet", false);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetButton).withMinimumWidth (presetButton.getWidth()),
                        [this, names] (int r) {
                            if (r > 0)
                                processor.getPresets().load (names[r - 1]);
                        });
}

void HeaderBar::showSaveAs()
{
    saveDialog = std::make_unique<juce::AlertWindow> ("Save preset", "Name for the new preset:", juce::MessageBoxIconType::NoIcon, this);
    saveDialog->addTextEditor ("name", processor.getPresets().getCurrentName());
    saveDialog->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    saveDialog->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    saveDialog->enterModalState (true, juce::ModalCallbackFunction::create ([this] (int result) {
        if (result == 1 && saveDialog != nullptr)
            processor.getPresets().save (saveDialog->getTextEditorContents ("name"));
        saveDialog.reset();
    }), false);
}

void HeaderBar::timerCallback()
{
    input.setLevel (processor.inputPeak.exchange (0.0f));
    output.setLevel (processor.outputPeak.exchange (0.0f));

    const auto text = "CPU " + juce::String (juce::roundToInt (processor.getCpuLoad() * 100.0)) + "%";
    if (text != cpuText)
    {
        cpuText = text;
        repaint (cpuArea);
    }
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
    g.setFont (AmpLookAndFeel::font (21.0f, true));
    g.drawText ("AMPSTACK", logo.removeFromTop (logo.getHeight() / 2 + 6), juce::Justification::bottomLeft);
    g.setColour (palette::textDim);
    g.setFont (AmpLookAndFeel::font (11.5f));
    g.drawText ("DIESL AUDIO", logo, juce::Justification::topLeft);

    g.setColour (palette::textDim);
    g.setFont (AmpLookAndFeel::font (13.0f, true));
    g.drawText (cpuText, cpuArea, juce::Justification::centredRight);

}

void HeaderBar::resized()
{
    auto r = getLocalBounds().reduced (20, 10);
    r.removeFromLeft (200);

    output.setBounds (r.removeFromRight (175));
    r.removeFromRight (18);
    input.setBounds (r.removeFromRight (175));
    r.removeFromRight (10);
    cpuArea = r.removeFromRight (70);
    r.removeFromRight (10);
    tunerButton.setBounds (r.removeFromRight (84).withSizeKeepingCentre (84, 38));
    r.removeFromRight (16);

    auto presets = r.withSizeKeepingCentre (std::min (r.getWidth(), 470), 38);
    prevPreset.setBounds (presets.removeFromLeft (38));
    presets.removeFromLeft (4);
    moreButton.setBounds (presets.removeFromRight (40));
    presets.removeFromRight (6);
    saveButton.setBounds (presets.removeFromRight (64));
    presets.removeFromRight (6);
    nextPreset.setBounds (presets.removeFromRight (38));
    presets.removeFromRight (4);
    presetButton.setBounds (presets);
}

} // namespace ampstack
