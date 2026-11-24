#pragma once

#include "../PluginProcessor.h"
#include "shared/ui/TunerDisplay.h"
#include "shared/ui/Widgets.h"

namespace ampstack
{

// Full-size tuner shown over the chain (the face is shared with the Diesl Tuner plugin). Opening it starts the
// input copy in the processor; with "Mute output" on (default) nothing reaches the speakers while tuning.
class TunerPanel : public juce::Component
{
public:
    explicit TunerPanel (AmpStackProcessor& p);
    ~TunerPanel() override;

    void setOpen (bool open);
    bool isOpen() const { return isVisible(); }
    std::function<void()> onClose;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    AmpStackProcessor& processor;
    TunerDisplay display;
    OnOffButton muteButton { "Mute output" };
    juce::TextButton closeButton { "Close tuner" };
};

} // namespace ampstack
