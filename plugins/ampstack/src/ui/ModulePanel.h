#pragma once

#include "../PluginProcessor.h"
#include "shared/presets/BlockPresetBar.h"
#include "shared/ui/Widgets.h"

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
    BlockPresetBar* getPresetBar() { return presetBar.get(); }

    // Asks the editor to show the library tab for amps or cabs.
    std::function<void (Library::Kind)> onBrowse;
    // Next / previous file for the arrows: follows the library list as it is shown (search, filters).
    std::function<juce::File (Library::Kind, const juce::File&, int)> neighbour;
    // Opens the Sound kit (the Reverb's space picker links there while no space is downloaded).
    std::function<void()> onOpenKit;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    class ReverbPicture;
    class DoublerPicture;
    class FileSlot;
    class SpacePicker;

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
    std::unique_ptr<BlockPresetBar> presetBar; // blocks with their own presets (blockPresetSpec)
    juce::OwnedArray<Knob> knobs;
    std::unique_ptr<FileSlot> fileSlot;
    // Captures in the amp's pack when the page was built (0: not a pack, no Gain step knob).
    int builtPackSize = 0;
    // The page of a block that is a shared module (gate, comp, EQ): graphs and knobs come from the module.
    std::unique_ptr<juce::Component> modulePage;
    std::unique_ptr<ReverbPicture> reverbPicture;
    std::unique_ptr<SpacePicker> spacePicker;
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
};

} // namespace ampstack
