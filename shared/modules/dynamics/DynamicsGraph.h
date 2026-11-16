#pragma once

#include "DynamicsModule.h"
#include "shared/ui/LookAndFeel.h"

namespace diesl
{

// Left: the last few seconds scrolling by - input level (grey area), output level (block colour) and the
// gain reduction hanging from the top (red), with the threshold as a dashed line. Right: the transfer
// curve (input vs output level) with a glowing dot where the signal is right now.
class DynamicsGraph : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    DynamicsGraph (DynamicsModule& m, juce::Colour c) : module (m), gate (m.isGate()), colour (c)
    {
        inDb.fill (minDb);
        grDb.fill (0.0f);
        setTooltip (gate ? "Grey: what comes in. Colour: what goes out. Red from the top: how much the gate turns down. "
                           "Right: below the dashed threshold the sound is muted."
                         : "Grey: what comes in. Colour: what goes out. Red from the top: how much the compressor squeezes. "
                           "Right: the curve bends at the threshold, the steeper the ratio the flatter above it.");
        startTimerHz (30);
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        auto transfer = r.removeFromRight (r.getHeight());
        r.removeFromRight (12.0f);
        drawHistory (g, r);
        drawTransfer (g, transfer);
    }

private:
    static constexpr float minDb = -72.0f;
    static constexpr int historySize = 200; // ~6.7 s at 30 Hz

    float threshold() const { return module.thresholdDb(); }
    bool isOn() const { return module.isOn(); }
    float transferDb (float in) const { return isOn() ? module.transferDb (in) : in; }

    void timerCallback() override
    {
        const float in = juce::jmax (minDb, juce::Decibels::gainToDecibels (module.inputPeak.exchange (0.0f), minDb));
        const float gr = juce::jmax (minDb, module.maxReduction.exchange (0.0f));
        // Peaks fall slowly so the picture is readable.
        const float last = inDb[(size_t) ((pos + historySize - 1) % historySize)];
        inDb[(size_t) pos] = juce::jmax (in, last - 2.5f);
        grDb[(size_t) pos] = isOn() ? gr : 0.0f;
        pos = (pos + 1) % historySize;
        repaint();
    }

    float yFor (const juce::Rectangle<float>& r, float db) const
    {
        return juce::jmap (juce::jlimit (minDb, 6.0f, db), minDb, 6.0f, r.getBottom(), r.getY());
    }

    void drawHistory (juce::Graphics& g, juce::Rectangle<float> r)
    {
        g.setColour (palette::background);
        g.fillRoundedRectangle (r, 8.0f);
        auto plot = r.reduced (10.0f, 8.0f);

        g.setFont (DieslLookAndFeel::font (11.0f));
        for (float db : { 0.0f, -12.0f, -24.0f, -36.0f, -48.0f, -60.0f })
        {
            const float y = yFor (plot, db);
            g.setColour (palette::outline.withAlpha (db == 0.0f ? 0.9f : 0.45f));
            g.drawHorizontalLine ((int) y, plot.getX(), plot.getRight());
            g.setColour (palette::textDim.withAlpha (0.6f));
            g.drawText (juce::String ((int) db), juce::Rectangle<float> (plot.getX() + 2.0f, y - 13.0f, 30.0f, 12.0f), juce::Justification::left);
        }

        const float step = plot.getWidth() / (float) (historySize - 1);
        juce::Path inArea, outLine, grArea;
        inArea.startNewSubPath (plot.getX(), plot.getBottom());
        grArea.startNewSubPath (plot.getX(), yFor (plot, 0.0f));
        for (int i = 0; i < historySize; ++i)
        {
            const size_t k = (size_t) ((pos + i) % historySize);
            const float x = plot.getX() + step * (float) i;
            const float in = inDb[k], gr = grDb[k];
            inArea.lineTo (x, yFor (plot, in));
            const juce::Point<float> o (x, yFor (plot, gate ? (in + gr) : (in + gr)));
            i == 0 ? outLine.startNewSubPath (o) : outLine.lineTo (o);
            grArea.lineTo (x, yFor (plot, gr));
        }
        inArea.lineTo (plot.getRight(), plot.getBottom());
        inArea.closeSubPath();
        grArea.lineTo (plot.getRight(), yFor (plot, 0.0f));
        grArea.closeSubPath();

        g.setColour (palette::textDim.withAlpha (0.28f));
        g.fillPath (inArea);
        g.setColour (palette::danger.withAlpha (0.35f));
        g.fillPath (grArea);
        juce::Path outStroke;
        juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createStrokedPath (outStroke, outLine);
        if (isOn())
            juce::DropShadow (colour.withAlpha (0.6f), 6, {}).drawForPath (g, outStroke);
        g.setColour (isOn() ? colour : palette::textDim);
        g.fillPath (outStroke);

        // Threshold.
        const float ty = yFor (plot, threshold());
        juce::Path dash;
        dash.startNewSubPath (plot.getX(), ty);
        dash.lineTo (plot.getRight(), ty);
        juce::Path dashed;
        const float pattern[] { 6.0f, 4.0f };
        juce::PathStrokeType (1.2f).createDashedStroke (dashed, dash, pattern, 2);
        g.setColour (palette::text.withAlpha (0.55f));
        g.fillPath (dashed);

        g.setFont (DieslLookAndFeel::font (11.5f, true));
        auto legend = plot.removeFromTop (14.0f).removeFromRight (190.0f);
        const std::pair<const char*, juce::Colour> keys[] { { "IN", palette::textDim }, { "OUT", colour }, { "REDUCTION", palette::danger } };
        for (auto& [label, c] : keys)
        {
            auto item = legend.removeFromLeft (label[0] == 'R' ? 90.0f : 50.0f);
            g.setColour (c);
            g.fillRoundedRectangle (item.removeFromLeft (10.0f).withSizeKeepingCentre (10.0f, 4.0f), 2.0f);
            g.setColour (palette::textDim);
            g.drawText (label, item.withTrimmedLeft (4.0f), juce::Justification::centredLeft);
        }
    }

    void drawTransfer (juce::Graphics& g, juce::Rectangle<float> r)
    {
        g.setColour (palette::background);
        g.fillRoundedRectangle (r, 8.0f);
        auto plot = r.reduced (10.0f);
        auto xFor = [&] (float db) { return juce::jmap (juce::jlimit (minDb, 6.0f, db), minDb, 6.0f, plot.getX(), plot.getRight()); };

        g.setColour (palette::outline.withAlpha (0.5f));
        for (float db : { -60.0f, -48.0f, -36.0f, -24.0f, -12.0f, 0.0f })
        {
            g.drawVerticalLine ((int) xFor (db), plot.getY(), plot.getBottom());
            g.drawHorizontalLine ((int) yFor (plot, db), plot.getX(), plot.getRight());
        }
        g.setColour (palette::outline);
        g.drawLine ({ xFor (minDb), yFor (plot, minDb), xFor (6.0f), yFor (plot, 6.0f) }, 1.0f);

        juce::Path curve;
        for (int i = 0; i <= 120; ++i)
        {
            const float in = juce::jmap ((float) i, 0.0f, 120.0f, minDb, 6.0f);
            const juce::Point<float> pt (xFor (in), yFor (plot, transferDb (in)));
            i == 0 ? curve.startNewSubPath (pt) : curve.lineTo (pt);
        }
        juce::Path stroke;
        juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createStrokedPath (stroke, curve);
        if (isOn())
            juce::DropShadow (colour.withAlpha (0.55f), 8, {}).drawForPath (g, stroke);
        g.setColour (isOn() ? colour : palette::textDim);
        g.fillPath (stroke);

        // Where the signal is right now.
        const float in = inDb[(size_t) ((pos + historySize - 1) % historySize)];
        if (in > minDb + 1.0f)
        {
            const juce::Point<float> dot (xFor (in), yFor (plot, transferDb (in)));
            juce::Path d;
            d.addEllipse (juce::Rectangle<float> (9.0f, 9.0f).withCentre (dot));
            juce::DropShadow (palette::text.withAlpha (0.9f), 10, {}).drawForPath (g, d);
            g.setColour (palette::text);
            g.fillPath (d);
        }

        g.setColour (palette::textDim.withAlpha (0.7f));
        g.setFont (DieslLookAndFeel::font (11.0f));
        g.drawText ("IN", plot.removeFromBottom (12.0f), juce::Justification::centredRight);
        g.drawText ("OUT", plot.removeFromTop (12.0f), juce::Justification::centredLeft);
    }

    DynamicsModule& module;
    bool gate;
    juce::Colour colour;
    std::array<float, historySize> inDb {}, grDb {};
    int pos = 0;
};

} // namespace diesl
