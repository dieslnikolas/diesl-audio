#include "ModulePanel.h"
#include "../dsp/Spectrum.h"

#include <map>

namespace ampstack
{

// --- EQ curve -----------------------------------------------------------------------------------

// The EQ curve over a live spectrum: grey = what goes into the EQ, colour = what comes out, so a cut or a
// boost shows as the gap between the two.
class ModulePanel::EqCurve : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    EqCurve (AmpStackProcessor& p, juce::Colour c) : processor (p), colour (c)
    {
        // What the spectrum shows: both, only before the EQ (blue) or only after it (block colour).
        const std::pair<juce::TextButton*, View> buttons[] { { &showBoth, View::both }, { &showBefore, View::before }, { &showAfter, View::after } };
        for (auto [b, v] : buttons)
        {
            b->setClickingTogglesState (false);
            b->setColour (juce::TextButton::buttonOnColourId, v == View::before ? beforeColour : (v == View::after ? colour : palette::panelRaised.brighter (0.3f)));
            b->setColour (juce::TextButton::textColourOnId, palette::background);
            b->onClick = [this, v = v] { setView (v); };
            addAndMakeVisible (b);
        }
        showBefore.setTooltip ("Spectrum of the guitar before the EQ (blue)");
        showAfter.setTooltip ("Spectrum after the EQ (green): what you hear");
        showBoth.setTooltip ("Both on top of each other: where green sits under blue, the EQ takes something away");
        setView (View::both);
        inDb.fill (floorDb);
        outDb.fill (floorDb);
        processor.eqTapIn.active = true;
        processor.eqTapOut.active = true;
        setTooltip ("The bright line is your EQ. Behind it: blue = the guitar before the EQ, green = after it.");
        startTimerHz (30);
    }

    ~EqCurve() override
    {
        processor.eqTapIn.active = false;
        processor.eqTapOut.active = false;
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (palette::background);
        g.fillRoundedRectangle (r, 8.0f);

        auto plot = r.reduced (12.0f, 10.0f);
        auto xFor = [&] (double f) { return plot.getX() + plot.getWidth() * (float) (std::log (f / 20.0) / std::log (1000.0)); };
        auto yFor = [&] (float db) { return plot.getCentreY() - db / 15.0f * plot.getHeight() * 0.5f; };
        auto ySpec = [&] (float db) { return juce::jmap (juce::jlimit (floorDb, topDb, db), floorDb, topDb, plot.getBottom(), plot.getY()); };

        g.setFont (AmpLookAndFeel::font (11.5f));
        for (double f : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 })
        {
            g.setColour (palette::outline.withAlpha (0.6f));
            g.drawVerticalLine ((int) xFor (f), plot.getY(), plot.getBottom());
            g.setColour (palette::textDim.withAlpha (0.7f));
            g.drawText (f >= 1000.0 ? juce::String ((int) (f / 1000.0)) + "k" : juce::String ((int) f),
                        juce::Rectangle<float> (xFor (f) + 3.0f, plot.getBottom() - 14.0f, 30.0f, 14.0f), juce::Justification::left);
        }
        for (float db : { -12.0f, -6.0f, 0.0f, 6.0f, 12.0f })
        {
            g.setColour (db == 0.0f ? palette::outline : palette::outline.withAlpha (0.4f));
            g.drawHorizontalLine ((int) yFor (db), plot.getX(), plot.getRight());
        }

        // Spectra: blue = before the EQ, block colour = after it.
        auto spectrumPath = [&] (const std::array<float, points>& v, bool closed) {
            juce::Path path;
            if (closed)
                path.startNewSubPath (plot.getX(), plot.getBottom());
            for (int i = 0; i < points; ++i)
            {
                const juce::Point<float> pt (plot.getX() + plot.getWidth() * (float) i / (float) (points - 1), ySpec (v[(size_t) i]));
                closed || i > 0 ? path.lineTo (pt) : path.startNewSubPath (pt);
            }
            if (closed)
            {
                path.lineTo (plot.getRight(), plot.getBottom());
                path.closeSubPath();
            }
            return path;
        };
        if (view != View::after)
        {
            g.setColour (beforeColour.withAlpha (0.22f));
            g.fillPath (spectrumPath (inDb, true));
            g.setColour (beforeColour.withAlpha (0.8f));
            g.strokePath (spectrumPath (inDb, false), juce::PathStrokeType (1.3f, juce::PathStrokeType::curved));
        }
        if (view != View::before)
        {
            g.setColour (colour.withAlpha (0.22f));
            g.fillPath (spectrumPath (outDb, true));
            g.setColour (colour.withAlpha (0.9f));
            g.strokePath (spectrumPath (outDb, false), juce::PathStrokeType (1.3f, juce::PathStrokeType::curved));
        }

        const auto s = settings();
        juce::Path curve;
        for (int i = 0; i <= 200; ++i)
        {
            const double f = 20.0 * std::pow (1000.0, i / 200.0);
            const float db = juce::jlimit (-15.0f, 15.0f, Equalizer::responseDb (s, 48000.0, f));
            const juce::Point<float> pt (xFor (f), yFor (db));
            i == 0 ? curve.startNewSubPath (pt) : curve.lineTo (pt);
        }
        const bool isOn = processor.getState().getRawParameterValue (ids::eqOn)->load() > 0.5f;
        const bool active = isOn;
        juce::Path fill (curve);
        fill.lineTo (plot.getRight(), yFor (0.0f));
        fill.lineTo (plot.getX(), yFor (0.0f));
        fill.closeSubPath();
        g.setColour (colour.withAlpha (active ? 0.15f : 0.05f));
        g.fillPath (fill);
        juce::Path stroke;
        juce::PathStrokeType (2.2f, juce::PathStrokeType::curved).createStrokedPath (stroke, curve);
        if (active)
            juce::DropShadow (colour.withAlpha (0.5f), 8, {}).drawForPath (g, stroke);
        g.setColour (active ? colour : palette::textDim);
        g.fillPath (stroke);

    }

    void resized() override
    {
        auto row = getLocalBounds().reduced (14, 10).removeFromTop (22).removeFromRight (276);
        for (auto* b : { &showBoth, &showBefore, &showAfter })
            b->setBounds (row.removeFromLeft (92).withTrimmedRight (4));
    }

private:
    enum class View { both, before, after };
    void setView (View v)
    {
        view = v;
        showBoth.setToggleState (v == View::both, juce::dontSendNotification);
        showBefore.setToggleState (v == View::before, juce::dontSendNotification);
        showAfter.setToggleState (v == View::after, juce::dontSendNotification);
        repaint();
    }

    static constexpr int points = 240;
    inline static const juce::Colour beforeColour { 0xff6fa8ff };
    View view = View::both;
    juce::TextButton showBoth { "Both" }, showBefore { "Before EQ" }, showAfter { "After EQ" };
    static constexpr float floorDb = -110.0f, topDb = -15.0f; // spectrum plot range

    Equalizer::Settings settings() const
    {
        auto& st = processor.getState();
        auto v = [&st] (const char* id) { return st.getRawParameterValue (id)->load(); };
        return { v (ids::eqLowCut), v (ids::eqLow), v (ids::eqMid1Freq), v (ids::eqMid1),
                 v (ids::eqMid2Freq), v (ids::eqMid2), v (ids::eqHigh), v (ids::eqHighCut) };
    }

    // Spectrum of a tap; peaks fall slowly so the picture is calm.
    void analyse (const SignalTap& tap, std::array<float, points>& shown)
    {
        tap.read (samples.data(), (int) samples.size());
        std::array<float, points> now {};
        analyser.analyse (samples.data(), processor.getSampleRate() > 0.0 ? processor.getSampleRate() : 48000.0, now);
        for (int i = 0; i < points; ++i)
        {
            auto& v = shown[(size_t) i];
            v = now[(size_t) i] > v ? now[(size_t) i] : v - 1.5f;
        }
    }

    void timerCallback() override
    {
        analyse (processor.eqTapIn, inDb);
        analyse (processor.eqTapOut, outDb);
        repaint();
    }

    AmpStackProcessor& processor;
    juce::Colour colour;
    SpectrumAnalyser<points> analyser;
    std::vector<float> samples = std::vector<float> ((size_t) SpectrumAnalyser<points>::size);
    std::array<float, points> inDb {}, outDb {};
};

// --- Gate / compressor graph ---------------------------------------------------------------------

// Left: the last few seconds scrolling by - input level (grey area), output level (block colour) and the
// gain reduction hanging from the top (red), with the threshold as a dashed line. Right: the transfer
// curve (input vs output level) with a glowing dot where the signal is right now.
class ModulePanel::DynamicsGraph : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    DynamicsGraph (AmpStackProcessor& p, bool isGate, juce::Colour c) : processor (p), gate (isGate), colour (c)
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

    float threshold() const
    {
        return processor.getState().getRawParameterValue (gate ? ids::gateThreshold : ids::compThreshold)->load();
    }

    bool isOn() const
    {
        return processor.getState().getRawParameterValue (gate ? ids::gateOn : ids::compOn)->load() > 0.5f;
    }

    // Static curve of the block (what output level a steady input level gets).
    float transferDb (float in) const
    {
        auto& st = processor.getState();
        const float thr = threshold();
        if (! isOn())
            return in;
        if (gate)
            return in >= thr ? in : (in >= thr - 6.0f ? in - 12.0f * (thr - in) / 6.0f : minDb);
        const float ratio = st.getRawParameterValue (ids::compRatio)->load();
        const float makeup = st.getRawParameterValue (ids::compMakeup)->load();
        const float slope = 1.0f - 1.0f / std::max (ratio, 1.0f), knee = 6.0f, over = in - thr;
        float red = 0.0f;
        if (over > knee * 0.5f)
            red = over * slope;
        else if (over > -knee * 0.5f)
            red = slope * (over + knee * 0.5f) * (over + knee * 0.5f) / (2.0f * knee);
        return in - red + makeup;
    }

    void timerCallback() override
    {
        auto& inAtom = gate ? processor.gateInputPeak : processor.compInputPeak;
        auto& grAtom = gate ? processor.gateMaxReduction : processor.compMaxReduction;
        const float in = juce::jmax (minDb, juce::Decibels::gainToDecibels (inAtom.exchange (0.0f), minDb));
        const float gr = juce::jmax (minDb, grAtom.exchange (0.0f));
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

        g.setFont (AmpLookAndFeel::font (11.0f));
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

        g.setFont (AmpLookAndFeel::font (11.5f, true));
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
        g.setFont (AmpLookAndFeel::font (11.0f));
        g.drawText ("IN", plot.removeFromBottom (12.0f), juce::Justification::centredRight);
        g.drawText ("OUT", plot.removeFromTop (12.0f), juce::Justification::centredLeft);
    }

    AmpStackProcessor& processor;
    bool gate;
    juce::Colour colour;
    std::array<float, historySize> inDb {}, grDb {};
    int pos = 0;
};

// --- Reverb picture -------------------------------------------------------------------------------

// What the reverb does to one pluck: the dry hit, the pre-delay gap, early reflections (denser and later
// for a bigger room) and the tail fading over the decay time, coloured by how bright it is. Below, the
// band the reverb keeps between its low and high cut.
class ModulePanel::ReverbPicture : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    ReverbPicture (AmpStackProcessor& p, juce::Colour c) : processor (p), colour (c)
    {
        setTooltip ("One pluck through the reverb: white = your note, then the pre-delay gap, the first reflections "
                    "(more and later in a bigger room) and the tail fading out over the Decay time. "
                    "The bar below is the part of the sound the reverb keeps (between Low cut and High cut).");
        startTimerHz (15);
    }

    void paint (juce::Graphics& g) override
    {
        auto& st = processor.getState();
        auto v = [&st] (const char* id) { return st.getRawParameterValue (id)->load(); };
        const float size = v (ids::revSize), decay = v (ids::revDecay), pre = v (ids::revPredelay) * 0.001f;
        const float tone = v (ids::revTone), lowCut = v (ids::revLowCut), highCut = v (ids::revHighCut), mix = v (ids::revMix);
        const bool isOn = v (ids::revOn) > 0.5f;

        auto r = getLocalBounds().toFloat();
        g.setColour (palette::background);
        g.fillRoundedRectangle (r, 8.0f);
        auto area = r.reduced (12.0f, 10.0f);
        auto bandArea = area.removeFromBottom (22.0f);
        area.removeFromBottom (8.0f);

        const float span = std::max (0.6f, pre + decay * 1.15f);
        auto xFor = [&] (float t) { return area.getX() + area.getWidth() * t / span; };
        auto yFor = [&] (float db) { return juce::jmap (juce::jlimit (-60.0f, 0.0f, db), -60.0f, 0.0f, area.getBottom(), area.getY() + 14.0f); };

        g.setFont (AmpLookAndFeel::font (11.0f));
        for (float t = 0.0f; t <= span; t += span > 3.0f ? 1.0f : (span > 1.2f ? 0.5f : 0.1f))
        {
            g.setColour (palette::outline.withAlpha (0.45f));
            g.drawVerticalLine ((int) xFor (t), area.getY(), area.getBottom());
            g.setColour (palette::textDim.withAlpha (0.7f));
            g.drawText (t < 1.0f ? juce::String (juce::roundToInt (t * 1000)) + " ms" : juce::String (t, 1) + " s",
                        juce::Rectangle<float> (xFor (t) + 3.0f, area.getBottom() - 13.0f, 50.0f, 12.0f), juce::Justification::left);
        }

        const auto tail = colour.interpolatedWith (juce::Colours::white, juce::jlimit (0.0f, 0.6f, (std::min (tone, highCut) - 2000.0f) / 20000.0f));
        const float level = juce::Decibels::gainToDecibels (std::max (mix, 0.01f));

        // Tail: from the end of the early reflections down by 60 dB over the decay time.
        const float tailStart = pre + 0.01f + 0.06f * size;
        juce::Path tailPath;
        tailPath.startNewSubPath (xFor (tailStart), yFor (-60.0f));
        for (int i = 0; i <= 80; ++i)
        {
            const float t = tailStart + (span - tailStart) * (float) i / 80.0f;
            tailPath.lineTo (xFor (t), yFor (level - 6.0f - 60.0f * (t - tailStart) / std::max (0.05f, decay)));
        }
        tailPath.lineTo (xFor (span), yFor (-60.0f));
        tailPath.closeSubPath();
        g.setGradientFill (juce::ColourGradient (tail.withAlpha (isOn ? 0.55f : 0.15f), xFor (tailStart), area.getY(),
                                                 tail.withAlpha (0.0f), xFor (span), area.getBottom(), false));
        g.fillPath (tailPath);

        // Early reflections.
        juce::Random rng (17);
        const int count = 6 + (int) (size * 18.0f);
        for (int k = 0; k < count; ++k)
        {
            const float t = pre + 0.004f + (0.01f + 0.06f * size) * rng.nextFloat();
            const float db = level - 4.0f - 14.0f * rng.nextFloat() - 10.0f * (t - pre) / 0.07f;
            g.setColour (tail.withAlpha (isOn ? 0.9f : 0.3f));
            g.drawLine (xFor (t), yFor (-60.0f), xFor (t), yFor (db), 1.6f);
        }

        // Dry hit and pre-delay.
        g.setColour (palette::text);
        g.drawLine (xFor (0.0f) + 1.0f, yFor (-60.0f), xFor (0.0f) + 1.0f, yFor (0.0f), 2.4f);
        if (pre > 0.002f)
        {
            g.setColour (palette::textDim.withAlpha (0.12f));
            g.fillRect (juce::Rectangle<float> (xFor (0.0f) + 3.0f, area.getY(), xFor (pre) - xFor (0.0f) - 3.0f, area.getHeight()));
        }
        g.setColour (palette::textDim);
        g.setFont (AmpLookAndFeel::font (11.5f, true));
        g.drawText ("PRE-DELAY " + juce::String (juce::roundToInt (pre * 1000.0f)) + " ms   DECAY " + juce::String (decay, 2) + " s",
                    area.withHeight (14.0f), juce::Justification::topRight);

        // Kept band (log 20 Hz - 20 kHz).
        auto fx = [&] (float f) { return bandArea.getX() + bandArea.getWidth() * std::log (f / 20.0f) / std::log (1000.0f); };
        g.setColour (palette::panelRaised);
        g.fillRoundedRectangle (bandArea, 4.0f);
        g.setGradientFill (juce::ColourGradient (tail.withAlpha (0.25f), fx (lowCut), 0.0f, tail.withAlpha (0.7f), fx (highCut), 0.0f, false));
        g.fillRoundedRectangle (juce::Rectangle<float> (fx (lowCut), bandArea.getY(), fx (highCut) - fx (lowCut), bandArea.getHeight()), 4.0f);
        g.setColour (palette::text);
        g.setFont (AmpLookAndFeel::font (11.0f, true));
        g.drawText ("REVERB KEEPS " + juce::String (juce::roundToInt (lowCut)) + " Hz - " + juce::String (highCut / 1000.0f, 1) + " kHz",
                    bandArea, juce::Justification::centred);
    }

private:
    void timerCallback() override { repaint(); }
    AmpStackProcessor& processor;
    juce::Colour colour;
};

// --- Doubler picture ------------------------------------------------------------------------------

// Left: the stage from above - your guitar in the middle, the two doubles left and right as far out as
// Width puts them, as big as Double makes them. Right: their timing against your note, live, with a fading
// trail that shows how much Humanize lets them wander.
class ModulePanel::DoublerPicture : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    DoublerPicture (AmpStackProcessor& p, juce::Colour c) : processor (p), colour (c)
    {
        setTooltip ("Left: where the sound sits - you in the middle, the two doubles left and right. "
                    "Right: how late each double plays after you, live; the trail shows the timing drift (Humanize).");
        for (auto& h : history)
            h.fill (-1.0f);
        startTimerHz (30);
    }

    void paint (juce::Graphics& g) override
    {
        auto& st = processor.getState();
        auto v = [&st] (const char* id) { return st.getRawParameterValue (id)->load(); };
        const float mix = v (ids::dblMix), width = v (ids::dblWidth);
        const bool isOn = v (ids::dblOn) > 0.5f;

        auto r = getLocalBounds().toFloat();
        auto stage = r.removeFromLeft (r.getWidth() * 0.42f);
        r.removeFromLeft (12.0f);
        for (auto box : { stage, r })
        {
            g.setColour (palette::background);
            g.fillRoundedRectangle (box, 8.0f);
        }

        // Stage: listener at the bottom, an arc of positions from hard left to hard right.
        auto s = stage.reduced (16.0f, 14.0f);
        const juce::Point<float> listener (s.getCentreX(), s.getBottom() - 6.0f);
        const float radius = std::min (s.getWidth() * 0.46f, s.getHeight() - 20.0f);
        juce::Path arc;
        arc.addCentredArc (listener.x, listener.y, radius, radius, 0.0f, -1.3f, 1.3f, true);
        g.setColour (palette::outline);
        g.strokePath (arc, juce::PathStrokeType (1.2f));
        g.setColour (palette::textDim);
        g.fillEllipse (juce::Rectangle<float> (8.0f, 8.0f).withCentre (listener));

        auto drawVoice = [&] (float pan, float gain, juce::Colour c, const char* label) {
            const float angle = pan * 1.3f;
            const auto pos = listener.getPointOnCircumference (radius, angle);
            const float dotSize = 10.0f + 16.0f * gain;
            juce::Path dot;
            dot.addEllipse (juce::Rectangle<float> (dotSize, dotSize).withCentre (pos));
            if (isOn)
                juce::DropShadow (c.withAlpha (0.7f), 12, {}).drawForPath (g, dot);
            g.setColour (c.withAlpha (isOn ? 1.0f : 0.35f));
            g.fillPath (dot);
            g.setColour (palette::textDim);
            g.setFont (AmpLookAndFeel::font (11.0f, true));
            g.drawText (label, juce::Rectangle<float> (70.0f, 14.0f).withCentre (pos.translated (0.0f, -dotSize * 0.5f - 10.0f)),
                        juce::Justification::centred);
        };
        drawVoice (0.0f, 1.0f - 0.35f * mix, palette::text, "YOU");
        drawVoice (-(0.25f + 0.75f * width), mix, colour, "DOUBLE L");
        drawVoice (0.25f + 0.75f * width, mix, colour.withRotatedHue (0.08f), "DOUBLE R");

        // Timing lanes: 0..45 ms.
        auto t = r.reduced (14.0f, 12.0f);
        t.removeFromTop (14.0f);
        g.setColour (palette::textDim);
        g.setFont (AmpLookAndFeel::font (11.5f, true));
        g.drawText ("HOW LATE THE DOUBLES PLAY", r.reduced (14.0f, 8.0f).withHeight (14.0f), juce::Justification::topLeft);
        const auto labels = t.removeFromLeft (72.0f);
        auto xFor = [&] (float ms) { return t.getX() + t.getWidth() * juce::jlimit (0.0f, 45.0f, ms) / 45.0f; };
        g.setFont (AmpLookAndFeel::font (11.0f));
        for (float ms : { 0.0f, 10.0f, 20.0f, 30.0f, 40.0f })
        {
            g.setColour (palette::outline.withAlpha (0.5f));
            g.drawVerticalLine ((int) xFor (ms), t.getY(), t.getBottom() - 14.0f);
            g.setColour (palette::textDim.withAlpha (0.7f));
            g.drawText (juce::String ((int) ms) + " ms", juce::Rectangle<float> (xFor (ms) + 3.0f, t.getBottom() - 13.0f, 50.0f, 12.0f),
                        juce::Justification::left);
        }
        const float laneH = (t.getHeight() - 16.0f) / 3.0f;
        const char* names[] { "YOU", "DOUBLE L", "DOUBLE R" };
        for (int lane = 0; lane < 3; ++lane)
        {
            const float y = t.getY() + laneH * ((float) lane + 0.5f);
            g.setColour (palette::textDim);
            g.drawText (names[lane], juce::Rectangle<float> (labels.getX(), y - 7.0f, 70.0f, 14.0f), juce::Justification::left);
            const auto c = lane == 0 ? palette::text : (lane == 1 ? colour : colour.withRotatedHue (0.08f));
            if (lane == 0)
            {
                g.setColour (c);
                g.fillRoundedRectangle (juce::Rectangle<float> (4.0f, laneH * 0.6f).withCentre ({ xFor (0.0f) + 2.0f, y }), 2.0f);
                continue;
            }
            const auto& h = history[(size_t) (lane - 1)];
            for (int i = 0; i < trail; ++i)
            {
                const float ms = h[(size_t) ((pos + i) % trail)];
                if (ms < 0.0f)
                    continue;
                const float age = (float) i / (float) trail; // 0 = oldest
                g.setColour (c.withAlpha ((isOn ? 0.6f : 0.2f) * age * age));
                g.fillEllipse (juce::Rectangle<float> (4.0f, 4.0f).withCentre ({ xFor (ms), y }));
            }
            const float now = h[(size_t) ((pos + trail - 1) % trail)];
            if (now >= 0.0f)
            {
                juce::Path mark;
                mark.addRoundedRectangle (juce::Rectangle<float> (4.0f, laneH * 0.6f).withCentre ({ xFor (now), y }), 2.0f);
                if (isOn)
                    juce::DropShadow (c.withAlpha (0.8f), 10, {}).drawForPath (g, mark);
                g.setColour (c.withAlpha (isOn ? 1.0f : 0.35f));
                g.fillPath (mark);
            }
        }
    }

private:
    static constexpr int trail = 90;

    void timerCallback() override
    {
        for (int k = 0; k < 2; ++k)
            history[(size_t) k][(size_t) pos] = processor.getDoubleDelayMs (k);
        pos = (pos + 1) % trail;
        repaint();
    }

    AmpStackProcessor& processor;
    juce::Colour colour;
    std::array<std::array<float, trail>, 2> history {};
    int pos = 0;
};

// --- Current model / IR with prev/next ----------------------------------------------------------

class ModulePanel::FileSlot : public juce::Component
{
public:
    FileSlot (ModulePanel& owner, AmpStackProcessor& p, Library::Kind k, juce::Colour c)
        : panel (owner), processor (p), kind (k), colour (c),
          prev ("Previous (in library order)", icons::chevron (false)),
          next ("Next (in library order)", icons::chevron (true))
    {
        for (auto* b : { &prev, &next })
        {
            addAndMakeVisible (b);
            b->iconColour = palette::text;
        }
        prev.onClick = [this] { step (-1); };
        next.onClick = [this] { step (1); };

        browse.setTooltip ("Opens the library on the right; click a file there to load it");
        browse.setButtonText (kind == Library::Kind::amp ? "Browse amps" : (kind == Library::Kind::pedal ? "Browse pedals" : "Browse IRs"));
        addAndMakeVisible (browse);
        if (kind == Library::Kind::cab)
        {
            clear.setButtonText ("Remove");
            clear.onClick = [this] { processor.clearImpulse(); };
            addAndMakeVisible (clear);
        }
    }

    juce::TextButton browse, clear;

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (palette::background);
        g.fillRoundedRectangle (r, 8.0f);
        g.setColour (colour.withAlpha (0.5f));
        g.fillRoundedRectangle (r.withWidth (4.0f).reduced (0.0f, 12.0f).translated (8.0f, 0.0f), 2.0f);

        const auto st = processor.getStatus (kind);
        auto text = textArea.toFloat();
        const bool empty = st.file == juce::File();

        g.setColour (empty ? palette::textDim : palette::text);
        g.setFont (AmpLookAndFeel::font (20.0f, true));
        g.drawFittedText (empty ? (kind == Library::Kind::amp ? "No amp model loaded" : (kind == Library::Kind::pedal ? "No pedal capture loaded" : "No cabinet IR loaded"))
                                : st.file.getFileNameWithoutExtension(),
                          text.removeFromTop (text.getHeight() * 0.55f).toNearestInt(), juce::Justification::bottomLeft, 1, 0.8f);

        juce::String detail;
        g.setColour (palette::textDim);
        switch (st.state)
        {
            case AmpStackProcessor::LoadState::loading: detail = "Loading..."; break;
            case AmpStackProcessor::LoadState::failed: detail = "Could not load: " + st.message; g.setColour (palette::danger); break;
            case AmpStackProcessor::LoadState::ready: detail = st.file.getParentDirectory().getFileName(); break;
            case AmpStackProcessor::LoadState::empty:
                detail = kind != Library::Kind::cab ? "Pick a .nam capture in the library on the right"
                                                    : "Pick a .wav cabinet IR in the library on the right";
                break;
        }
        g.setFont (AmpLookAndFeel::font (14.0f));
        g.drawFittedText (detail, text.toNearestInt().withTrimmedTop (4), juce::Justification::topLeft, 1, 0.85f);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (12, 10);
        r.removeFromLeft (14);
        auto buttons = r.removeFromRight (kind == Library::Kind::cab ? 300 : 210);
        next.setBounds (buttons.removeFromRight (40).withSizeKeepingCentre (40, 40));
        prev.setBounds (buttons.removeFromRight (40).withSizeKeepingCentre (40, 40));
        buttons.removeFromRight (8);
        browse.setBounds (buttons.removeFromRight (120).withSizeKeepingCentre (120, 34));
        if (kind == Library::Kind::cab)
        {
            buttons.removeFromRight (8);
            clear.setBounds (buttons.removeFromRight (80).withSizeKeepingCentre (80, 34));
        }
        textArea = r.withTrimmedRight (12);
    }

private:
    void step (int delta)
    {
        auto& lib = processor.getLibrary();
        const auto current = processor.getStatus (kind).file;
        const auto file = panel.neighbour ? panel.neighbour (kind, current, delta) : lib.step (kind, current, delta);
        if (file == juce::File())
            return;
        lib.markUsed (kind, file);
        processor.loadFile (kind, file);
    }

    ModulePanel& panel;
    AmpStackProcessor& processor;
    Library::Kind kind;
    juce::Colour colour;
    IconButton prev, next;
    juce::Rectangle<int> textArea;
};

// --- Panel --------------------------------------------------------------------------------------

ModulePanel::ModulePanel (AmpStackProcessor& p) : processor (p)
{
    processor.fileStatusChanged.addChangeListener (this);
    setModule (Module::amp);
    startTimerHz (20);
}

ModulePanel::~ModulePanel()
{
    processor.eqDelta = false;
    processor.eqCompare = false;
    processor.fileStatusChanged.removeChangeListener (this);
}

void ModulePanel::setModule (Module m)
{
    module = m;
    rebuild();
}

OnOffButton* ModulePanel::addSwitch (const char* id, const char* label, const char* tooltip)
{
    auto* b = switches.add (new OnOffButton (label));
    b->setTooltip (tooltip);
    switchAttachments.add (new juce::AudioProcessorValueTreeState::ButtonAttachment (processor.getState(), id, *b));
    addAndMakeVisible (b);
    return b;
}

int ModulePanel::currentMode() const
{
    auto* param = processor.getState().getParameter (modeParamId);
    return param == nullptr ? -1 : juce::roundToInt (param->convertFrom0to1 (param->getValue()));
}

// One button per mode, in the given order; values are the parameter's choice indices. The page is
// rebuilt (from timerCallback) whenever the mode changes, so the knobs always match it.
void ModulePanel::addModeButtons (const char* paramId, const juce::StringArray& labels, const juce::Array<int>& values)
{
    modeParamId = paramId;
    builtMode = currentMode();
    auto* param = processor.getState().getParameter (paramId);

    for (int i = 0; i < labels.size(); ++i)
    {
        auto* b = modeButtons.add (new juce::TextButton (labels[i]));
        b->setClickingTogglesState (false);
        b->setColour (juce::TextButton::buttonOnColourId, colour);
        b->setToggleState (values[i] == builtMode, juce::dontSendNotification);
        const int value = values[i];
        b->onClick = [param, value] { param->setValueNotifyingHost (param->convertTo0to1 ((float) value)); };
        static const std::map<juce::String, juce::String> modeHelp {
            { "Sub (clean)", "A clean, round octave below what you play. Best for single notes and riffs." },
            { "Octaver", "Adds octaves below and above, also on chords. A gritty, synth-like effect." },
            { "Shift", "Moves your whole guitar up or down, e.g. -2 for drop D without retuning." },
            { "Clean (single notes)", "A clean bass line from single notes and riffs." },
            { "Chords (lo-fi)", "Follows chords too, with a rougher, lo-fi sound." },
        };
        if (auto it = modeHelp.find (labels[i]); it != modeHelp.end())
            b->setTooltip (it->second);
        addAndMakeVisible (b);
    }
}

Knob* ModulePanel::addKnob (const char* id, const char* label)
{
    auto* k = knobs.add (new Knob (processor.getState(), id, label, colour));
    addAndMakeVisible (k);
    return k;
}

juce::String ModulePanel::descriptionFor (Module m)
{
    switch (m)
    {
        case Module::gate: return "Silences hum and pick noise between phrases. Set the threshold just above the noise you hear.";
        case Module::comp: return "Evens out picking dynamics before the amp. Great for clean and funk parts.";
        case Module::pitch: return "Sub: a clean octave down for single notes and riffs. Octaver and Shift are lo-fi, polyphonic effects (for a clean drop tuning pitch the DI item in Reaper).";
        case Module::amp: return "The amp itself (a NAM capture of the head, no speaker). The speaker comes from the CAB block next to it.";
        case Module::cab: return "The speaker cabinet (an impulse response). Leave it off only for amp captures that already include a cabinet.";
        case Module::pedal: return "A captured drive, fuzz or boost pedal in front of the amp (any .nam pedal capture).";
        case Module::delay: return "Stereo echo with darker repeats and a little tape wobble. Sync follows the project tempo.";
        case Module::reverb: return "Room to hall. Size sets how big the space is, Decay how long it rings, Tone darkens the tail.";
        case Module::eq: return "Final tone shaping after amp and cab.";
        case Module::doubler: return "Turns one take into a wide double-tracked pair. Works best on rhythm parts.";
        case Module::bass: return "A bass an octave below what you play. Clean follows single notes; Chords is a lo-fi poly octave.";
    }
    return {};
}

void ModulePanel::rebuild()
{
    const auto& info = infoFor (module);
    colour = juce::Colour (info.colour);

    knobs.clear();
    processor.eqDelta = false;
    processor.eqCompare = false;
    switchAttachments.clear();
    switches.clear();
    divisionAttachment.reset();
    divisionBox.reset();
    fileSlot.reset();
    eqCurve.reset();
    dynamicsGraph.reset();
    reverbPicture.reset();
    doublerPicture.reset();
    normaliseAttachment.reset();
    normaliseButton.reset();
    modeButtons.clear();
    modeParamId = {};
    reductionArea = {};

    power = std::make_unique<PowerButton> (processor.getState(), info.enableId, colour);
    addAndMakeVisible (*power);

    switch (module)
    {
        case Module::gate:
            dynamicsGraph = std::make_unique<DynamicsGraph> (processor, true, colour);
            addAndMakeVisible (*dynamicsGraph);
            addKnob (ids::gateThreshold, "Threshold");
            addKnob (ids::gateAttack, "Attack");
            addKnob (ids::gateRelease, "Release");
            break;

        case Module::comp:
            dynamicsGraph = std::make_unique<DynamicsGraph> (processor, false, colour);
            addAndMakeVisible (*dynamicsGraph);
            addKnob (ids::compThreshold, "Threshold");
            addKnob (ids::compRatio, "Ratio");
            addKnob (ids::compAttack, "Attack");
            addKnob (ids::compRelease, "Release");
            addKnob (ids::compMakeup, "Makeup");
            break;

        case Module::pitch:
        {
            // Sub first: it is the clean one. Octaver and Shift are the lo-fi effects.
            addModeButtons (ids::pitchMode, { "Sub (clean)", "Octaver", "Shift" }, { 2, 0, 1 });
            if (builtMode == 1)
            {
                addKnob (ids::shiftSemitones, "Interval");
                addKnob (ids::shiftMix, "Mix");
            }
            else
            {
                addKnob (ids::octDown, builtMode == 2 ? "Sub" : "Octave down");
                if (builtMode == 0)
                    addKnob (ids::octUp, "Octave up");
                addKnob (ids::octDry, "Dry");
            }
            break;
        }

        case Module::amp:
            fileSlot = std::make_unique<FileSlot> (*this, processor, Library::Kind::amp, colour);
            fileSlot->browse.onClick = [this] { if (onBrowse) onBrowse (Library::Kind::amp); };
            addAndMakeVisible (*fileSlot);
            addKnob (ids::ampInput, "Input / Gain");
            addKnob (ids::ampOutput, "Output");
            normaliseButton = std::make_unique<OnOffButton> ("Normalise level");
            normaliseButton->setTooltip ("Brings every capture to a similar loudness, so switching models does not jump in volume");
            normaliseAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
                processor.getState(), ids::ampNormalise, *normaliseButton);
            addAndMakeVisible (*normaliseButton);
            break;

        case Module::pedal:
            fileSlot = std::make_unique<FileSlot> (*this, processor, Library::Kind::pedal, colour);
            fileSlot->browse.onClick = [this] { if (onBrowse) onBrowse (Library::Kind::pedal); };
            addAndMakeVisible (*fileSlot);
            addKnob (ids::pedalInput, "Drive / Input");
            addKnob (ids::pedalOutput, "Level");
            break;

        case Module::delay:
            addSwitch (ids::dlySync, "Tempo sync", "Echo spacing follows the project tempo");
            addSwitch (ids::dlyPingPong, "Ping-pong", "Repeats bounce between left and right");
            divisionBox = std::make_unique<juce::ComboBox>();
            divisionBox->addItemList (delayDivisionNames, 1);
            divisionBox->setColour (juce::ComboBox::backgroundColourId, palette::panelRaised);
            divisionBox->setColour (juce::ComboBox::outlineColourId, palette::outline);
            divisionBox->setColour (juce::ComboBox::textColourId, palette::text);
            divisionBox->setColour (juce::ComboBox::arrowColourId, palette::textDim);
            divisionAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
                processor.getState(), ids::dlyDivision, *divisionBox);
            addAndMakeVisible (*divisionBox);
            addKnob (ids::dlyTime, "Time");
            addKnob (ids::dlyFeedback, "Feedback");
            addKnob (ids::dlyMix, "Mix");
            addKnob (ids::dlyTone, "Tone");
            break;

        case Module::reverb:
            reverbPicture = std::make_unique<ReverbPicture> (processor, colour);
            addAndMakeVisible (*reverbPicture);
            addKnob (ids::revSize, "Size");
            addKnob (ids::revDecay, "Decay");
            addKnob (ids::revPredelay, "Pre-delay");
            addKnob (ids::revTone, "Tone");
            addKnob (ids::revLowCut, "Low cut");
            addKnob (ids::revHighCut, "High cut");
            addKnob (ids::revMix, "Mix");
            break;

        case Module::cab:
            fileSlot = std::make_unique<FileSlot> (*this, processor, Library::Kind::cab, colour);
            fileSlot->browse.onClick = [this] { if (onBrowse) onBrowse (Library::Kind::cab); };
            addAndMakeVisible (*fileSlot);
            addKnob (ids::cabLevel, "Level");
            break;

        case Module::eq:
            eqCurve = std::make_unique<EqCurve> (processor, colour);
            addAndMakeVisible (*eqCurve);
            {
                // Listening aids, not saved with the preset.
                auto* delta = switches.add (new OnOffButton ("Delta"));
                delta->setToggleState (false, juce::dontSendNotification);
                delta->setTooltip ("Plays only what the EQ adds or removes. Turn a knob and you hear exactly that part of the sound.");
                delta->onClick = [this, delta] {
                    processor.eqDelta = delta->getToggleState();
                };
                addAndMakeVisible (delta);
            }
            addKnob (ids::eqLowCut, "Low cut");
            addKnob (ids::eqLow, "Low");
            addKnob (ids::eqMid1, "Low mid");
            addKnob (ids::eqMid1Freq, "Freq");
            addKnob (ids::eqMid2, "High mid");
            addKnob (ids::eqMid2Freq, "Freq");
            addKnob (ids::eqHigh, "High");
            addKnob (ids::eqHighCut, "High cut");
            break;

        case Module::doubler:
            doublerPicture = std::make_unique<DoublerPicture> (processor, colour);
            addAndMakeVisible (*doublerPicture);
            addKnob (ids::dblMix, "Double");
            addKnob (ids::dblWidth, "Width");
            addKnob (ids::dblSpread, "Spread");
            addKnob (ids::dblHumanize, "Humanize");
            break;

        case Module::bass:
            addModeButtons (ids::bassMode, { "Clean (single notes)", "Chords (lo-fi)" }, { 0, 1 });
            addKnob (ids::bassLevel, "Bass level");
            addKnob (ids::bassTone, "Tone");
            addKnob (ids::bassDrive, "Drive");
            addKnob (ids::guitarLevel, "Guitar level");
            break;
    }

    resized();
    repaint();
}

void ModulePanel::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (palette::panel);
    g.fillRoundedRectangle (r, 12.0f);
    g.setColour (palette::outline);
    g.drawRoundedRectangle (r.reduced (0.5f), 12.0f, 1.0f);

    // Header: colour tab, name, description.
    auto header = getLocalBounds().reduced (24, 18).removeFromTop (56);
    g.setColour (colour);
    g.fillRoundedRectangle (header.removeFromLeft (6).toFloat().reduced (0.0f, 4.0f), 3.0f);
    header.removeFromLeft (14);
    header.removeFromRight (50);
    g.setColour (palette::text);
    g.setFont (AmpLookAndFeel::font (24.0f, true));
    g.drawText (infoFor (module).name, header.removeFromTop (30), juce::Justification::centredLeft);
    g.setColour (palette::textDim);
    g.setFont (AmpLookAndFeel::font (14.0f));
    g.drawFittedText (descriptionFor (module), header, juce::Justification::topLeft, 1, 0.85f);

    if (! reductionArea.isEmpty())
    {
        auto bar = reductionArea.toFloat();
        g.setColour (palette::textDim);
        g.setFont (AmpLookAndFeel::font (12.5f, true));
        g.drawText ("GAIN REDUCTION", bar.removeFromTop (18.0f), juce::Justification::centredLeft);
        g.setColour (palette::background);
        g.fillRoundedRectangle (bar, 4.0f);
        const float norm = juce::jlimit (0.0f, 1.0f, -shownReduction / (module == Module::gate ? 60.0f : 24.0f));
        g.setColour (colour);
        g.fillRoundedRectangle (bar.withLeft (bar.getRight() - bar.getWidth() * norm), 4.0f);
        g.setColour (palette::text);
        g.setFont (AmpLookAndFeel::font (12.5f));
        g.drawText (juce::String (shownReduction, 1) + " dB", bar.reduced (8.0f, 0.0f), juce::Justification::centredLeft);
    }
}

void ModulePanel::resized()
{
    auto r = getLocalBounds().reduced (24, 18);
    auto header = r.removeFromTop (56);
    if (power != nullptr)
        power->setBounds (header.removeFromRight (40).withSizeKeepingCentre (36, 36));
    r.removeFromTop (16);

    if (fileSlot != nullptr)
    {
        fileSlot->setBounds (r.removeFromTop (92));
        r.removeFromTop (20);
    }
    for (juce::Component* picture : { (juce::Component*) reverbPicture.get(), (juce::Component*) doublerPicture.get() })
        if (picture != nullptr)
        {
            picture->setBounds (r.removeFromTop (190));
            r.removeFromTop (14);
        }
    if (dynamicsGraph != nullptr)
    {
        dynamicsGraph->setBounds (r.removeFromTop (190));
        r.removeFromTop (14);
    }
    if (eqCurve != nullptr)
    {
        eqCurve->setBounds (r.removeFromTop (170));
        r.removeFromTop (14);
    }
    if (! switches.isEmpty())
    {
        auto row = r.removeFromTop (36);
        for (auto* b : switches)
        {
            b->setBounds (row.removeFromLeft (180));
            row.removeFromLeft (8);
        }
        if (divisionBox != nullptr)
            divisionBox->setBounds (row.removeFromLeft (150));
        r.removeFromTop (16);
    }
    if (! modeButtons.isEmpty())
    {
        auto row = r.removeFromTop (36);
        for (auto* b : modeButtons)
        {
            b->setBounds (row.removeFromLeft (170));
            row.removeFromLeft (8);
        }
        r.removeFromTop (16);
    }
    if (module == Module::gate || module == Module::comp)
        reductionArea = {};

    if (normaliseButton != nullptr)
        normaliseButton->setBounds (r.removeFromBottom (38).removeFromLeft (230));

    // Knobs: one row, centred, as large as the space allows.
    if (! knobs.isEmpty())
    {
        const int count = knobs.size();
        const int knobW = juce::jlimit (78, 132, r.getWidth() / count);
        const int knobH = juce::jlimit (110, 168, r.getHeight());
        auto row = r.withSizeKeepingCentre (knobW * count, knobH);
        for (auto* k : knobs)
            k->setBounds (row.removeFromLeft (knobW));
    }
}

void ModulePanel::timerCallback()
{
    if (module == Module::gate || module == Module::comp)
    {
        const float target = module == Module::gate ? processor.getGateReduction() : processor.getCompReduction();
        // Fast attack, slow release, so the meter is readable.
        shownReduction = target < shownReduction ? target : shownReduction + 0.15f * (target - shownReduction);
        repaint (reductionArea.expanded (2));
    }

    if (module == Module::delay && ! knobs.isEmpty())
    {
        // With tempo sync the time knob is replaced by the division menu.
        const bool sync = processor.getState().getRawParameterValue (ids::dlySync)->load() > 0.5f;
        knobs[0]->setEnabled (! sync);
        knobs[0]->setAlpha (sync ? 0.35f : 1.0f);
        if (divisionBox != nullptr)
            divisionBox->setEnabled (sync);
    }

    if (modeParamId.isNotEmpty() && currentMode() != builtMode)
        rebuild();
}

void ModulePanel::changeListenerCallback (juce::ChangeBroadcaster*)
{
    if (fileSlot != nullptr)
        fileSlot->repaint();
}

} // namespace ampstack
