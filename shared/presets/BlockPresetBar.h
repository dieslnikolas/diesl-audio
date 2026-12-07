#pragma once

#include "BlockPresets.h"
#include "shared/ui/Widgets.h"

namespace diesl
{

// The preset strip in a block page's header: previous / next, the preset name (a menu with factory and user
// presets, save as, delete, open folder) and a save button. The name shows which preset the block matches
// right now, with a "*" once it has been changed.
class BlockPresetBar : public juce::Component, private juce::Timer
{
public:
    BlockPresetBar (juce::AudioProcessorValueTreeState& state, BlockPresetSpec spec, juce::Colour colour,
                    juce::File presetsRoot = BlockPresets::defaultRoot());
    ~BlockPresetBar() override;

    BlockPresets& getPresets() { return presets; }
    // Replaces the name button's hover help (a chain's presets change more than one block).
    void setNameTooltip (const juce::String& text) { nameButton.setTooltip (text); }
    juce::String getShownText() const { return nameButton.getButtonText(); }
    // The preset menu as the name button opens it (re-reads the folders): ids from 1 are factory presets, from
    // 1000 your own.
    juce::PopupMenu createMenu();
    // The factory presets in menu order, as the last createMenu() numbered them (id 1 is the first).
    const juce::StringArray& getMenuFactoryNames() const { return menuFactory; }

    void resized() override;

    static constexpr int preferredWidth = 330, preferredHeight = 30;

private:
    void timerCallback() override;
    void updateName();
    void load (const juce::String& name);
    void showMenu();
    void showSaveAs();

    BlockPresets presets;
    juce::StringArray menuFactory, menuUser; // what the open menu's items load
    juce::String current; // last loaded or saved here, kept while the block still matches it
    IconButton prev { "Previous block preset", icons::chevron (false) }, next { "Next block preset", icons::chevron (true) };
    juce::TextButton nameButton;
    IconButton saveButton { "Save block preset", icons::save() };
    std::unique_ptr<juce::AlertWindow> saveDialog;
};

} // namespace diesl
