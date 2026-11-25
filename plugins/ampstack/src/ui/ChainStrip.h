#pragma once

#include "../PluginProcessor.h"
#include "shared/ui/BlockStrip.h"

namespace ampstack
{

// The signal chain as a row of blocks (the shared BlockStrip, VoxStack draws the same): click a block to edit it,
// click its round button to switch it.
class ChainStrip : public juce::Component
{
public:
    explicit ChainStrip (AmpStackProcessor& p);

    std::function<void (Module)> onSelect;
    void setSelected (Module m);

    void resized() override { strip.setBounds (getLocalBounds()); }

private:
    juce::String subtitleFor (Module m) const;

    AmpStackProcessor& processor;
    BlockStrip strip;
};

} // namespace ampstack
