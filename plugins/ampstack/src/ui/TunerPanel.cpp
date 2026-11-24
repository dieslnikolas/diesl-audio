#include "TunerPanel.h"

namespace ampstack
{

TunerPanel::TunerPanel (AmpStackProcessor& p)
    : processor (p),
      display ([&p] (float* d, int n) { p.readTunerInput (d, n); }, [&p] { return p.getSampleRate(); }, [] { return 440.0; })
{
    muteButton.setToggleState (processor.tunerMute.load(), juce::dontSendNotification);
    muteButton.setTooltip ("Silence the output while the tuner is open");
    muteButton.onClick = [this] {
        processor.tunerMute = muteButton.getToggleState();
        processor.getLibrary().setSetting ("tuner_mute", muteButton.getToggleState());
    };
    closeButton.onClick = [this] { if (onClose) onClose(); };
    addAndMakeVisible (display);
    addAndMakeVisible (muteButton);
    addAndMakeVisible (closeButton);
    setVisible (false);
    setOpaque (true);
}

TunerPanel::~TunerPanel() { processor.tunerActive = false; }

void TunerPanel::setOpen (bool open)
{
    processor.tunerActive = open;
    setVisible (open);
    if (open)
    {
        muteButton.setToggleState (processor.tunerMute.load(), juce::dontSendNotification);
        display.start();
        toFront (false);
    }
    else
        display.stop();
}

void TunerPanel::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (palette::background);
    g.fillRoundedRectangle (r, 12.0f);
    g.setColour (palette::outline);
    g.drawRoundedRectangle (r.reduced (0.5f), 12.0f, 1.0f);
}

void TunerPanel::resized()
{
    auto r = getLocalBounds().reduced (0, 20);
    auto buttons = r.removeFromBottom (60).reduced (40, 10);
    display.setBounds (r);
    auto row = buttons.withSizeKeepingCentre (400, 40);
    muteButton.setBounds (row.removeFromLeft (220));
    closeButton.setBounds (row.removeFromRight (160));
}

} // namespace ampstack
