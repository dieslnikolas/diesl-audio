#pragma once

#include "ChainProcessor.h"
#include "shared/presets/BlockPresetBar.h"
#include "shared/ui/LookAndFeel.h"
#include "shared/ui/Widgets.h"

namespace diesl
{

// A chain plugin's window: the chain presets and meters on top, a row of tiles (one per block plus OUTPUT), and
// the selected block's page with its own presets, the same page as in the block's Diesl plugin.
class ChainEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit ChainEditor (ChainProcessor&);
    ~ChainEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    void selectBlock (int index); // modules, then OUTPUT
    int getSelectedBlock() const { return selected; }

    static constexpr int baseWidth = 1120, baseHeight = 700;

private:
    class Tile;
    class OutputPage;
    void timerCallback() override;

    ChainProcessor& processor;
    DieslLookAndFeel lookAndFeel;
    DelayedTooltipWindow tooltips { this };
    BlockPresetBar chainPresets;
    LevelMeter inMeter, outMeter;
    juce::OwnedArray<Tile> tiles;
    int selected = 0, ticks = 0;

    // The page of the selected block.
    std::unique_ptr<PowerButton> power;
    std::unique_ptr<BlockPresetBar> blockPresets;
    std::unique_ptr<juce::Component> page;
    juce::Rectangle<int> panelArea, meterLabels;
};

} // namespace diesl
