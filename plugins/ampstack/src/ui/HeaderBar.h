#pragma once

#include "shared/kit/SoundKitPanel.h"

#include "../PluginProcessor.h"
#include "shared/ui/GainControl.h"
#include "shared/ui/UnsavedPanel.h"
#include "shared/ui/Widgets.h"

namespace ampstack
{

// Top bar: brand, preset browser, CPU, input/output level and gain.
class HeaderBar : public juce::Component, public juce::TooltipClient, private juce::Timer, private juce::ChangeListener
{
public:
    explicit HeaderBar (AmpStackProcessor& p);

    IconButton tunerButton { "Tuner", icons::tuningFork() };
    IconButton lowLatencyButton { "Low latency mode", icons::bolt() };
    // Opens the Sound kit; red with a count while something the presets need is missing (the same in every Diesl plugin).
    diesl::SoundKitButton kitWarning;
    // Called when the "Show the library panel" setting changes.
    std::function<void()> onLibraryToggled;
    std::function<void()> onOpenKit;
    std::function<void()> onOpenTone3000;
    ~HeaderBar() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    bool kitMissing = false;
    void resized() override;
    juce::String getTooltip() override;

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
    juce::TextButton presetButton;
    IconButton saveButton { "Save", icons::save() };
    IconButton moreButton { "Menu: presets, settings, links, what's new", icons::hamburger() };
    GainControl input, output;
    juce::String cpuText, ramText, latText;
    juce::Rectangle<int> cpuArea;
    std::unique_ptr<juce::AlertWindow> saveDialog;
    UnsavedPanel unsavedPanel;
};

} // namespace ampstack
