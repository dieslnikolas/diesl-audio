#pragma once

#include "../PluginProcessor.h"
#include "shared/ui/Widgets.h"

namespace ampstack
{

// The signal chain as a row of blocks. Click a block to edit it, click its LED to switch it.
class ChainStrip : public juce::Component, public juce::TooltipClient, private juce::Timer
{
public:
    explicit ChainStrip (AmpStackProcessor& p);

    std::function<void (Module)> onSelect;
    void setSelected (Module m);

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    juce::String getTooltip() override;

private:
    void timerCallback() override;
    juce::Rectangle<float> blockBounds (int index) const;
    juce::String subtitleFor (Module m) const;
    int blockAt (juce::Point<float> pos) const;

    AmpStackProcessor& processor;
    juce::OwnedArray<PowerButton> powers;
    Module selected = Module::amp;
    int hovered = -1;
};

} // namespace ampstack
