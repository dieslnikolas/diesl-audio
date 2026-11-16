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
    // One-line description of a block, shown on its page and as the chain block's hover help.
    static juce::String descriptionFor (Module m);
    Module getModule() const { return module; }

    // Asks the editor to show the library tab for amps or cabs.
    std::function<void (Library::Kind)> onBrowse;
    // Next / previous file for the arrows: follows the library list as it is shown (search, filters).
    std::function<juce::File (Library::Kind, const juce::File&, int)> neighbour;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    class EqCurve;
    class DynamicsGraph;
    class ReverbPicture;
    class DoublerPicture;
    class FileSlot;

    void rebuild();
    void timerCallback() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    Knob* addKnob (const char* id, const char* label);

    AmpStackProcessor& processor;
    Module module = Module::amp;
    juce::Colour colour;
    // Mode selector (pitch mode, bass mode): the page is rebuilt when the mode changes.
    juce::String modeParamId;
    int builtMode = -1;
    void addModeButtons (const char* paramId, const juce::StringArray& labels, const juce::Array<int>& values);
    int currentMode() const;

    std::unique_ptr<PowerButton> power;
    juce::OwnedArray<Knob> knobs;
    std::unique_ptr<FileSlot> fileSlot;
    std::unique_ptr<EqCurve> eqCurve;
    std::unique_ptr<DynamicsGraph> dynamicsGraph;
    std::unique_ptr<ReverbPicture> reverbPicture;
    std::unique_ptr<DoublerPicture> doublerPicture;
    juce::OwnedArray<juce::TextButton> modeButtons;
    std::unique_ptr<OnOffButton> normaliseButton;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> normaliseAttachment;
    // Extra switches above the knobs (delay sync, ping-pong) and the sync division menu.
    juce::OwnedArray<OnOffButton> switches;
    juce::OwnedArray<juce::AudioProcessorValueTreeState::ButtonAttachment> switchAttachments;
    std::unique_ptr<juce::ComboBox> divisionBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> divisionAttachment;
    OnOffButton* addSwitch (const char* id, const char* label, const char* tooltip);
    juce::Rectangle<int> reductionArea;
    float shownReduction = 0.0f;
};

} // namespace ampstack
