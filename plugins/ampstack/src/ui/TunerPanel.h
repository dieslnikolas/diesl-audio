#pragma once

#include "../PluginProcessor.h"
#include "shared/core/PitchDetector.h"
#include "shared/ui/Widgets.h"

namespace ampstack
{

// Full-size tuner shown over the chain. Opening it starts the input copy in the processor;
// with "Mute output" on (default) nothing reaches the speakers while tuning.
//
// Readings are steadied in two steps: a median over the last few detections drops octave slips
// and pick-attack spikes, then the needle glides toward the median, so it does not jump around.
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
    std::vector<double> recent; // last detections in semitones (MIDI note numbers with fraction)
    OnOffButton muteButton { "Mute output" };
    juce::TextButton closeButton { "Close tuner" };
    double shown = -1.0;    // smoothed pitch in semitones, -1 = nothing
    double frequency = 0.0;
    bool inTune = false;
    int silentTicks = 0;
    float presence = 0.0f; // fades the reading in and out
};

} // namespace ampstack
