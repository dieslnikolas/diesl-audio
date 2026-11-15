#include "TunerPanel.h"

namespace ampstack
{

TunerPanel::TunerPanel (AmpStackProcessor& p) : processor (p)
{
    muteButton.setClickingTogglesState (true);
    muteButton.setToggleState (processor.tunerMute.load(), juce::dontSendNotification);
    muteButton.setColour (juce::TextButton::buttonOnColourId, palette::accent);
    muteButton.setTooltip ("Silence the output while the tuner is open");
    muteButton.onClick = [this] { processor.tunerMute = muteButton.getToggleState(); };
    closeButton.onClick = [this] { if (onClose) onClose(); };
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
        note = -1;
        frequency = 0.0;
        startTimerHz (20);
        toFront (false);
    }
    else
        stopTimer();
}

void TunerPanel::timerCallback()
{
    const double rate = processor.getSampleRate() > 0.0 ? processor.getSampleRate() : 48000.0;
    processor.readTunerInput (buffer.data(), (int) buffer.size());
    const double hz = detector.detect (buffer.data(), (int) buffer.size(), rate);

    if (hz > 0.0)
    {
        const auto n = PitchDetector::noteFor (hz);
        // Smooth the needle a little so it does not jitter, but jump when the note changes.
        shownCents = n.midi == note ? shownCents + 0.35 * (n.cents - shownCents) : n.cents;
        note = n.midi;
        frequency = hz;
        silentFrames = 0;
    }
    else if (++silentFrames > 15) // keep the last reading for ~0.75 s after the string stops
    {
        note = -1;
        frequency = 0.0;
    }
    repaint();
}

void TunerPanel::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (palette::background);
    g.fillRoundedRectangle (r, 12.0f);
    g.setColour (palette::outline);
    g.drawRoundedRectangle (r.reduced (0.5f), 12.0f, 1.0f);

    const bool inTune = note >= 0 && std::abs (shownCents) < 3.0;
    const auto good = juce::Colour (0xff3ec9b6);
    const auto colour = note < 0 ? palette::textDim : (inTune ? good : palette::accent);

    auto area = getLocalBounds().reduced (40, 30);
    area.removeFromBottom (60);

    g.setColour (palette::textDim);
    g.setFont (AmpLookAndFeel::font (15.0f, true));
    g.drawText ("TUNER   A4 = 440 Hz", area.removeFromTop (24), juce::Justification::centred);

    // Note name, big.
    auto noteArea = area.removeFromTop (area.getHeight() / 2);
    g.setColour (colour);
    g.setFont (AmpLookAndFeel::font (150.0f, true));
    g.drawText (note < 0 ? juce::String ("-") : juce::String (PitchDetector::noteName (note)), noteArea, juce::Justification::centred);
    if (note >= 0)
    {
        g.setFont (AmpLookAndFeel::font (28.0f));
        g.setColour (palette::textDim);
        g.drawText (juce::String (note / 12 - 1), noteArea.withTrimmedLeft (noteArea.getWidth() / 2 + 90).withTrimmedTop (60),
                    juce::Justification::topLeft);
    }

    // Cents scale: -50 .. +50 with ticks every 10, needle at the reading.
    auto scale = area.removeFromTop (90).reduced (60, 10).toFloat();
    const float midX = scale.getCentreX();
    auto xFor = [&] (double cents) { return midX + (float) (cents / 50.0) * scale.getWidth() * 0.5f; };
    for (int c = -50; c <= 50; c += 10)
    {
        const float h = c == 0 ? 50.0f : (c % 50 == 0 ? 34.0f : 22.0f);
        g.setColour (c == 0 ? good : palette::outline.brighter (0.3f));
        g.fillRect (juce::Rectangle<float> (xFor (c) - 1.0f, scale.getCentreY() - h * 0.5f, 2.0f, h));
        g.setColour (palette::textDim);
        g.setFont (AmpLookAndFeel::font (12.0f));
        if (c % 25 == 0 || c == -50 || c == 50)
            g.drawText ((c > 0 ? "+" : "") + juce::String (c), juce::Rectangle<float> (xFor (c) - 20.0f, scale.getBottom() - 4.0f, 40.0f, 16.0f),
                        juce::Justification::centred);
    }
    g.setColour (good.withAlpha (0.12f));
    g.fillRoundedRectangle (juce::Rectangle<float> (xFor (-3), scale.getY(), xFor (3) - xFor (-3), scale.getHeight() - 12.0f), 4.0f);

    if (note >= 0)
    {
        const float x = xFor (juce::jlimit (-50.0, 50.0, shownCents));
        g.setColour (colour);
        g.fillRoundedRectangle (juce::Rectangle<float> (x - 3.0f, scale.getY() - 4.0f, 6.0f, scale.getHeight() - 8.0f), 3.0f);
    }

    g.setColour (palette::textDim);
    g.setFont (AmpLookAndFeel::font (17.0f));
    const auto reading = note < 0 ? juce::String ("Play a single string")
                                  : juce::String (frequency, 1) + " Hz   " + (shownCents >= 0 ? "+" : "") + juce::String (shownCents, 1) + " cents";
    g.drawText (reading, area.removeFromTop (40), juce::Justification::centred);
}

void TunerPanel::resized()
{
    auto buttons = getLocalBounds().reduced (40, 24).removeFromBottom (40);
    auto row = buttons.withSizeKeepingCentre (330, 40);
    muteButton.setBounds (row.removeFromLeft (160));
    closeButton.setBounds (row.removeFromRight (160));
}

} // namespace ampstack
