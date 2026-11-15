#pragma once

#include "../PluginProcessor.h"
#include "Widgets.h"

namespace ampstack
{

// Big controls for the block selected in the chain strip.
class ModulePanel : public juce::Component, private juce::Timer, private juce::ChangeListener
{
public:
    explicit ModulePanel (AmpStackProcessor& p);
    ~ModulePanel() override;

    void setModule (Module m);
    Module getModule() const { return module; }

    // Asks the editor to show the library tab for amps or cabs.
    std::function<void (Library::Kind)> onBrowse;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    class EqCurve;
    class FileSlot;

    void rebuild();
    void timerCallback() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    Knob* addKnob (const char* id, const char* label);
    juce::String descriptionFor (Module m) const;

    AmpStackProcessor& processor;
    Module module = Module::amp;
    juce::Colour colour;
    int builtPitchMode = -1;

    std::unique_ptr<PowerButton> power;
    juce::OwnedArray<Knob> knobs;
    std::unique_ptr<FileSlot> fileSlot;
    std::unique_ptr<EqCurve> eqCurve;
    std::unique_ptr<juce::TextButton> normaliseButton, modeOctaver, modeShift;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> normaliseAttachment;
    juce::Rectangle<int> reductionArea;
    float shownReduction = 0.0f;
};

} // namespace ampstack
