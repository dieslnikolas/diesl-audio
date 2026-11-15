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
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    juce::String name;
    juce::Slider knob;
    LevelMeter meter;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

// Top bar: brand, preset browser, CPU, input/output level and gain.
class HeaderBar : public juce::Component, private juce::Timer, private juce::ChangeListener
{
public:
    explicit HeaderBar (AmpStackProcessor& p);

    juce::TextButton tunerButton { "TUNER" };
    ~HeaderBar() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void showPresetMenu();
    void showSaveAs();
    void updatePresetLabel();

    AmpStackProcessor& processor;
    IconButton prevPreset { "Previous preset", icons::chevron (false) }, nextPreset { "Next preset", icons::chevron (true) };
    juce::TextButton presetButton, saveButton { "Save" }, moreButton { "..." };
    GainControl input, output;
    juce::String cpuText;
    juce::Rectangle<int> cpuArea;
    std::unique_ptr<juce::AlertWindow> saveDialog;
};

} // namespace ampstack
