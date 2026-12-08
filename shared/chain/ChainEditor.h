#pragma once

#include "ChainProcessor.h"
#include "shared/kit/SoundKitPanel.h"
#include "shared/presets/BlockPresetBar.h"
#include "shared/ui/BlockStrip.h"
#include "shared/ui/Chrome.h"
#include "shared/ui/LookAndFeel.h"
#include "shared/ui/UnsavedPanel.h"
#include "shared/ui/Widgets.h"

namespace diesl
{

// A chain plugin's window, laid out like AmpStack: a header with the chain presets (menu by source, save, the
// unsaved-changes question), tuner and Low latency buttons, CPU / RAM / LAT, IN and OUT with meters and the
// limiter's pill, and the main menu; the block strip (the same as AmpStack's); and the selected block's page with its own
// presets (the same page as in the block's Diesl plugin). T opens the tuner, Tab moves to the next block.
class ChainEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit ChainEditor (ChainProcessor&);
    ~ChainEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

    void selectBlock (int index);
    int getSelectedBlock() const { return selected; }
    // What the selected block's preset bar shows (a preset name, "name  *", or "- Gate presets -").
    juce::String getBlockPresetText() const { return blockPresets != nullptr ? blockPresets->getShownText() : juce::String(); }
    void setTunerOpen (bool open);
    bool isTunerOpen() const;
    // Runs change at once, or first asks what to do with unsaved edits to the current preset.
    void guardPresetChange (std::function<void()> change);

    static constexpr int baseWidth = 1180, baseHeight = 760;

    // The Sound kit: every block's downloads (VoxStack's Reverb spaces, BassStack's amps and cab); nullptr without any.
    SoundKitPanel* getKitPanel() { return kitPanel.get(); }
    void setKitOpen (bool open);

private:
    class Header;
    class TunerOverlay;
    void timerCallback() override;

    ChainProcessor& processor;
    DieslLookAndFeel lookAndFeel;
    DelayedTooltipWindow tooltips { this };
    std::unique_ptr<Header> header;
    std::unique_ptr<BlockStrip> strip;
    int selected = 0;

    std::unique_ptr<PowerButton> power;
    std::unique_ptr<BlockPresetBar> blockPresets;
    std::unique_ptr<juce::Component> page;
    std::unique_ptr<TunerOverlay> tuner;
    std::unique_ptr<SoundKitButton> kitButton; // not shown: its status labels the menu item and the red dot
    std::unique_ptr<SoundKitPanel> kitPanel;
    UnsavedPanel unsavedPanel;
    std::unique_ptr<FooterBar> footer;
    juce::Rectangle<int> panelArea;
};

} // namespace diesl
