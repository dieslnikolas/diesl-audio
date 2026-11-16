#pragma once

#include "../PluginProcessor.h"
#include "Widgets.h"

namespace ampstack
{

// Label, live meter and a small gain knob in one strip.
class GainControl : public juce::Component
{
public:
    GainControl (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::String& label);
    void setLevel (float peak) { meter.setLevel (peak); }
    // Optional on/off pill in the label row (the output's safety limiter).
    void addSwitch (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::String& label);
    void setSwitchActive (bool limiting);
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    juce::String name;
    juce::Slider knob;
    LevelMeter meter;
    std::unique_ptr<juce::ToggleButton> pill;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> pillAttachment;
    bool pillActive = false;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

// Top bar: brand, preset browser, CPU, input/output level and gain.
class HeaderBar : public juce::Component, private juce::Timer, private juce::ChangeListener
{
public:
    explicit HeaderBar (AmpStackProcessor& p);

    juce::TextButton tunerButton { "TUNER" };
    // Called when the "Show the library panel" setting changes.
    std::function<void()> onLibraryToggled;
    std::function<void()> onOpenKit;
    ~HeaderBar() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void showPresetMenu();
    void showMainMenu();
    // after runs once the preset is saved (not when the dialog is cancelled).
    void showSaveAs (std::function<void()> after = {});
    // Runs change right away, or first asks what to do with unsaved edits to the current preset.
    void guardPresetChange (std::function<void()> change);
    void showText (const juce::String& title, const juce::String& text);
    void updatePresetLabel();

    AmpStackProcessor& processor;
    IconButton prevPreset { "Previous preset", icons::chevron (false) }, nextPreset { "Next preset", icons::chevron (true) };
    juce::TextButton presetButton, saveButton { "Save" };
    IconButton moreButton { "Menu: presets, settings, links, what's new", icons::hamburger() };
    GainControl input, output;
    juce::String cpuText;
    juce::Rectangle<int> cpuArea;
    std::unique_ptr<juce::AlertWindow> saveDialog, askDialog;
};

} // namespace ampstack
