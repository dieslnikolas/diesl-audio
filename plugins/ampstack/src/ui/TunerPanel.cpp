#include "TunerPanel.h"

namespace ampstack
{

namespace
{
    constexpr int medianSize = 5;
    constexpr double glide = 0.2;          // per tick at 30 Hz: about 150 ms to settle
    constexpr double inTuneEnter = 2.5;    // cents; hysteresis so the colour does not flicker
    constexpr double inTuneLeave = 4.0;

    double semitonesFor (double hz) { return 69.0 + 12.0 * std::log2 (hz / 440.0); }
} // namespace

TunerPanel::TunerPanel (AmpStackProcessor& p) : processor (p)
{
    muteButton.setToggleState (processor.tunerMute.load(), juce::dontSendNotification);
    muteButton.setTooltip ("Silence the output while the tuner is open");
    muteButton.onClick = [this] {
        processor.tunerMute = muteButton.getToggleState();
        processor.getLibrary().setSetting ("tuner_mute", muteButton.getToggleState());
    };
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
        muteButton.setToggleState (processor.tunerMute.load(), juce::dontSendNotification);
        recent.clear();
        shown = -1.0;
        presence = 0.0f;
        startTimerHz (30);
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
        silentTicks = 0;
        recent.push_back (semitonesFor (hz));
        if ((int) recent.size() > medianSize)
            recent.erase (recent.begin());

        auto sorted = recent;
        std::sort (sorted.begin(), sorted.end());
        const double median = sorted[sorted.size() / 2];

        // A new note (more than ~60 cents away) jumps; small changes glide.
        if (shown < 0.0 || std::abs (median - shown) > 0.6)
            shown = median;
        else
            shown += glide * (median - shown);
        frequency = 440.0 * std::pow (2.0, (shown - 69.0) / 12.0);
    }
    else if (++silentTicks > 30) // hold the last reading for a second after the string stops
    {
        recent.clear();
        shown = -1.0;
    }

    if (shown >= 0.0)
    {
        const double cents = (shown - std::round (shown)) * 100.0;
        inTune = inTune ? std::abs (cents) < inTuneLeave : std::abs (cents) < inTuneEnter;
    }
    presence += ((shown >= 0.0 ? 1.0f : 0.0f) - presence) * 0.25f;
    repaint();
}

void TunerPanel::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (palette::background);
    g.fillRoundedRectangle (r, 12.0f);
    g.setColour (palette::outline);
    g.drawRoundedRectangle (r.reduced (0.5f), 12.0f, 1.0f);

    const bool hasNote = shown >= 0.0;
    const int midi = hasNote ? (int) std::lround (shown) : -1;
    const double cents = hasNote ? (shown - midi) * 100.0 : 0.0;
    const auto colour = ! hasNote ? palette::textDim : (inTune ? palette::on : palette::off);

    auto area = getLocalBounds().reduced (40, 30);
    area.removeFromBottom (60);

    g.setColour (palette::textDim);
    g.setFont (DieslLookAndFeel::font (15.0f, true));
    g.drawText ("TUNER   A4 = 440 Hz", area.removeFromTop (24), juce::Justification::centred);

    // Note name with a glow in the state colour.
    auto noteArea = area.removeFromTop (area.getHeight() / 2);
    {
        juce::GlyphArrangement glyphs;
        glyphs.addFittedText (DieslLookAndFeel::font (150.0f, true), hasNote ? PitchDetector::noteName (midi) : "-",
                              (float) noteArea.getX(), (float) noteArea.getY(), (float) noteArea.getWidth(),
                              (float) noteArea.getHeight(), juce::Justification::centred, 1);
        juce::Path text;
        glyphs.createPath (text);
        if (hasNote)
        {
            juce::DropShadow (colour.withAlpha (0.55f * presence), inTune ? 46 : 26, {}).drawForPath (g, text);
            juce::DropShadow (colour.withAlpha (0.35f * presence), 12, {}).drawForPath (g, text);
        }
        g.setColour (colour.withMultipliedAlpha (hasNote ? 0.4f + 0.6f * presence : 1.0f));
        g.fillPath (text);

        if (hasNote)
        {
            g.setFont (DieslLookAndFeel::font (28.0f));
            g.setColour (palette::textDim.withMultipliedAlpha (presence));
            g.drawText (juce::String (midi / 12 - 1), noteArea.withTrimmedLeft (noteArea.getWidth() / 2 + 90).withTrimmedTop (60),
                        juce::Justification::topLeft);
        }
    }

    // Cents scale -50..+50 with the in-tune window in the middle.
    auto scale = area.removeFromTop (90).reduced (60, 10).toFloat();
    const float midX = scale.getCentreX();
    auto xFor = [&] (double c) { return midX + (float) (c / 50.0) * scale.getWidth() * 0.5f; };

    const auto window = juce::Rectangle<float> (xFor (-inTuneEnter), scale.getY(), xFor (inTuneEnter) - xFor (-inTuneEnter),
                                                scale.getHeight() - 12.0f);
    if (hasNote && inTune)
    {
        juce::Path w;
        w.addRoundedRectangle (window, 4.0f);
        juce::DropShadow (palette::on.withAlpha (0.6f * presence), 30, {}).drawForPath (g, w);
    }
    g.setColour (palette::on.withAlpha (hasNote && inTune ? 0.35f : 0.1f));
    g.fillRoundedRectangle (window, 4.0f);

    for (int c = -50; c <= 50; c += 10)
    {
        const float h = c == 0 ? 50.0f : (c % 50 == 0 ? 34.0f : 22.0f);
        g.setColour (c == 0 ? palette::on.withAlpha (0.8f) : palette::outline.brighter (0.3f));
        g.fillRect (juce::Rectangle<float> (xFor (c) - 1.0f, scale.getCentreY() - h * 0.5f, 2.0f, h));
        g.setColour (palette::textDim);
        g.setFont (DieslLookAndFeel::font (12.0f));
        if (c % 25 == 0 || std::abs (c) == 50)
            g.drawText ((c > 0 ? "+" : "") + juce::String (c),
                        juce::Rectangle<float> (xFor (c) - 20.0f, scale.getBottom() - 4.0f, 40.0f, 16.0f), juce::Justification::centred);
    }

    if (hasNote)
    {
        const float x = xFor (juce::jlimit (-50.0, 50.0, cents));
        juce::Path needle;
        needle.addRoundedRectangle (juce::Rectangle<float> (x - 3.5f, scale.getY() - 6.0f, 7.0f, scale.getHeight() - 4.0f), 3.5f);
        juce::DropShadow (colour.withAlpha (0.8f * presence), 18, {}).drawForPath (g, needle);
        g.setColour (colour.withMultipliedAlpha (presence));
        g.fillPath (needle);
    }

    g.setColour (palette::textDim);
    g.setFont (DieslLookAndFeel::font (17.0f));
    const auto reading = ! hasNote ? juce::String ("Play a single string")
                                   : juce::String (frequency, 1) + " Hz   " + (cents >= 0 ? "+" : "") + juce::String (cents, 1) + " cents";
    g.drawText (reading, area.removeFromTop (40), juce::Justification::centred);
}

void TunerPanel::resized()
{
    auto buttons = getLocalBounds().reduced (40, 24).removeFromBottom (40);
    auto row = buttons.withSizeKeepingCentre (400, 40);
    muteButton.setBounds (row.removeFromLeft (220));
    closeButton.setBounds (row.removeFromRight (160));
}

} // namespace ampstack
