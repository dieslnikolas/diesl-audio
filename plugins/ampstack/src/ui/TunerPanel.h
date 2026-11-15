#pragma once

#include "../PluginProcessor.h"
#include "../dsp/PitchDetector.h"
#include "Widgets.h"

namespace ampstack
{

// Full-size tuner shown over the chain. Opening it starts the input copy in the processor;
// with "Mute output" on (default) nothing reaches the speakers while tuning.
class TunerPanel : public juce::Component, private juce::Timer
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
    void timerCallback() override;

    AmpStackProcessor& processor;
    PitchDetector detector;
    std::vector<float> buffer = std::vector<float> (4096);
    juce::TextButton muteButton { "Mute output" }, closeButton { "Close tuner" };
    double frequency = 0.0, shownCents = 0.0;
    int note = -1, silentFrames = 0;
};

} // namespace ampstack
