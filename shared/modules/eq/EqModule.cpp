#include "EqModule.h"

#include "shared/core/DspMath.h"
#include "shared/core/Spectrum.h"
#include "shared/ui/ModulePage.h"

#include <algorithm>
#include <map>

namespace diesl
{

namespace
{
    // The EQ curve over a live spectrum: blue = what goes into the EQ, colour = what comes out. The gap between
    // the two is filled red where the EQ takes something away and in the block colour where it adds, so what
    // Delta plays is what you see. With Delta on, the after spectrum is exactly that difference.
    class EqCurve : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
    {
    public:
        EqCurve (EqModule& m, juce::AudioProcessorValueTreeState& st, juce::Colour c) : module (m), state (st), colour (c)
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
            module.tapIn.active = true;
            module.tapOut.active = true;
            setTooltip ("Drag the points: Low cut and High cut sideways, Low and High up and down, the two mids anywhere. "
                        "Double-click resets a point, right-click makes a band Dynamic (it then pulses while it acts; the wheel "
                        "sets its threshold). Behind the curve: blue = before the EQ, green = after it, red = what it takes away.");
            startTimerHz (30);
        }

        ~EqCurve() override
        {
            module.tapIn.active = false;
            module.tapOut.active = false;
        }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            g.setColour (palette::background);
            g.fillRoundedRectangle (r, 8.0f);

            const auto plot = plotArea();
            auto xFor = [&] (double f) { return xForFreq (f); };
            auto yFor = [&] (float db) { return yForDb (db); };
            const float specFloor = specTop - specRange;
            auto ySpec = [&] (float db) { return juce::jmap (juce::jlimit (specFloor, specTop, db), specFloor, specTop, plot.getBottom(), plot.getY()); };
            const bool isDelta = module.delta.load();

            g.setFont (DieslLookAndFeel::font (11.5f));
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
                if (db == 0.0f || db == -12.0f) // the EQ curve's scale, so a cut reads as a cut (+12 sits under the view buttons)
                {
                    g.setColour (palette::textDim.withAlpha (0.7f));
                    g.drawText (db == 0.0f ? "0 dB" : juce::String (db > 0.0f ? "+" : "") + juce::String ((int) db),
                                juce::Rectangle<float> (plot.getRight() - 40.0f, yFor (db) - 14.0f, 38.0f, 13.0f), juce::Justification::right);
                }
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
            // The gap: red where the EQ removes, block colour where it adds (not with Delta, the after tap then
            // carries only the difference).
            if (view == View::both && ! isDelta)
            {
                for (int i = 0; i + 1 < points; ++i)
                {
                    const float diff = 0.5f * ((outDb[(size_t) i] - inDb[(size_t) i]) + (outDb[(size_t) i + 1] - inDb[(size_t) i + 1]));
                    if (std::abs (diff) < 1.0f || std::max (inDb[(size_t) i], outDb[(size_t) i]) < specFloor)
                        continue;
                    const float x0 = plot.getX() + plot.getWidth() * (float) i / (float) (points - 1);
                    const float x1 = plot.getX() + plot.getWidth() * (float) (i + 1) / (float) (points - 1);
                    juce::Path quad;
                    quad.startNewSubPath (x0, ySpec (inDb[(size_t) i]));
                    quad.lineTo (x1, ySpec (inDb[(size_t) i + 1]));
                    quad.lineTo (x1, ySpec (outDb[(size_t) i + 1]));
                    quad.lineTo (x0, ySpec (outDb[(size_t) i]));
                    quad.closeSubPath();
                    g.setColour ((diff < 0.0f ? palette::off : colour).withAlpha (juce::jmap (std::min (std::abs (diff), 12.0f), 0.0f, 12.0f, 0.15f, 0.55f)));
                    g.fillPath (quad);
                }
            }

            if (view != View::after)
            {
                g.setColour (beforeColour.withAlpha (0.22f));
                g.fillPath (spectrumPath (inDb, true));
                g.setColour (beforeColour.withAlpha (0.8f));
                g.strokePath (spectrumPath (inDb, false), juce::PathStrokeType (1.3f, juce::PathStrokeType::curved));
            }
            if (view != View::before)
            {
                const auto outColour = isDelta ? deltaColour : colour;
                g.setColour (outColour.withAlpha (isDelta ? 0.35f : (view == View::both ? 0.08f : 0.22f)));
                g.fillPath (spectrumPath (outDb, true));
                g.setColour (outColour.withAlpha (0.9f));
                g.strokePath (spectrumPath (outDb, false), juce::PathStrokeType (1.3f, juce::PathStrokeType::curved));
            }

            // With dynamic bands the bright curve moves with them; the thin line is the most they can do.
            const bool dynamic = module.anyDynamic();
            if (dynamic)
            {
                const auto full = settings();
                juce::Path most;
                for (int i = 0; i <= 200; ++i)
                {
                    const double f = 20.0 * std::pow (1000.0, i / 200.0);
                    const juce::Point<float> pt (xFor (f), yFor (juce::jlimit (-15.0f, 15.0f, Equalizer::responseDb (full, module.getSampleRate(), f))));
                    i == 0 ? most.startNewSubPath (pt) : most.lineTo (pt);
                }
                g.setColour (colour.withAlpha (0.45f));
                g.strokePath (most, juce::PathStrokeType (1.0f), juce::AffineTransform());
            }
            const auto s = dynamic ? module.getLiveSettings() : settings();
            juce::Path curve;
            for (int i = 0; i <= 200; ++i)
            {
                const double f = 20.0 * std::pow (1000.0, i / 200.0);
                const float db = juce::jlimit (-15.0f, 15.0f, Equalizer::responseDb (s, module.getSampleRate(), f));
                const juce::Point<float> pt (xFor (f), yFor (db));
                i == 0 ? curve.startNewSubPath (pt) : curve.lineTo (pt);
            }
            const bool active = module.isOn();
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

            paintNodes (g, active);

            // Legend, top left: which colour is what.
            auto legend = juce::Rectangle<float> (plot.getX() + 4.0f, plot.getY() + 2.0f, 360.0f, 16.0f);
            auto item = [&] (juce::Colour c, const juce::String& text) {
                g.setColour (c);
                g.fillRoundedRectangle (legend.removeFromLeft (10.0f).withSizeKeepingCentre (10.0f, 10.0f), 2.0f);
                legend.removeFromLeft (5.0f);
                g.setColour (palette::textDim);
                const auto w = (float) juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), text) + 14.0f;
                g.drawText (text, legend.removeFromLeft (w), juce::Justification::centredLeft);
            };
            g.setFont (DieslLookAndFeel::font (11.5f));
            if (isDelta)
                item (deltaColour, "Delta: only what the EQ changes");
            else
            {
                if (view != View::after)
                    item (beforeColour, "before");
                if (view != View::before)
                    item (colour, "after");
                if (view == View::both)
                {
                    item (palette::off, "removed");
                    item (colour.withAlpha (0.55f), "added");
                }
            }
        }

        void resized() override
        {
            auto row = getLocalBounds().reduced (14, 10).removeFromTop (22).removeFromRight (276);
            for (auto* b : { &showBoth, &showBefore, &showAfter })
                b->setBounds (row.removeFromLeft (92).withTrimmedRight (4));
        }

    private:
        // --- The points on the curve (FabFilter-like) -------------------------------------------------
        // 0 Low cut, 1 Low (shelf at 100 Hz), 2 Low mid, 3 High mid, 4 High (shelf at 5 kHz), 5 High cut.
        struct Node
        {
            const char* name;
            const char* freqId; // nullptr: fixed frequency
            const char* gainId; // nullptr: sits on 0 dB (the cuts)
            double fixedFreq;
            int band;           // dynamic band index, -1 for the cuts
            juce::uint32 colour;
        };
        static const std::array<Node, 6>& nodes()
        {
            static const std::array<Node, 6> n { {
                { "LOW CUT", EqModule::ids::lowCut, nullptr, 0.0, -1, 0xff8fa3bf },
                { "LOW", nullptr, EqModule::ids::low, 100.0, EqModule::lowBand, 0xffff9f43 },
                { "LOW MID", EqModule::ids::mid1Freq, EqModule::ids::mid1, 0.0, EqModule::mid1Band, 0xfffeca57 },
                { "HIGH MID", EqModule::ids::mid2Freq, EqModule::ids::mid2, 0.0, EqModule::mid2Band, 0xff48dbfb },
                { "HIGH", nullptr, EqModule::ids::high, 5000.0, EqModule::highBand, 0xffff6fae },
                { "HIGH CUT", EqModule::ids::highCut, nullptr, 0.0, -1, 0xff8fa3bf },
            } };
            return n;
        }

        juce::Rectangle<float> plotArea() const { return getLocalBounds().toFloat().reduced (12.0f, 10.0f).withTrimmedTop (22.0f); }
        float xForFreq (double f) const
        {
            const auto plot = plotArea();
            return plot.getX() + plot.getWidth() * (float) (std::log (f / 20.0) / std::log (1000.0));
        }
        float yForDb (float db) const
        {
            const auto plot = plotArea();
            return plot.getCentreY() - db / 15.0f * plot.getHeight() * 0.5f;
        }
        double freqForX (float x) const
        {
            const auto plot = plotArea();
            return 20.0 * std::pow (1000.0, juce::jlimit (0.0f, 1.0f, (x - plot.getX()) / plot.getWidth()));
        }
        float dbForY (float y) const
        {
            const auto plot = plotArea();
            return (plot.getCentreY() - y) / (plot.getHeight() * 0.5f) * 15.0f;
        }
        float value (const char* id) const { return state.getRawParameterValue (id)->load(); }
        bool isDynamic (const Node& n) const { return n.band >= 0 && value (EqModule::ids::dyn[n.band]) > 0.5f; }

        juce::Point<float> nodePos (int i) const
        {
            const auto& n = nodes()[(size_t) i];
            const double f = n.freqId != nullptr ? value (n.freqId) : n.fixedFreq;
            return { xForFreq (f), yForDb (n.gainId != nullptr ? juce::jlimit (-15.0f, 15.0f, value (n.gainId)) : 0.0f) };
        }

        int nodeAt (juce::Point<float> p) const
        {
            int best = -1;
            float bestDist = 16.0f;
            for (int i = 0; i < (int) nodes().size(); ++i)
                if (const float d = nodePos (i).getDistanceFrom (p); d < bestDist)
                {
                    best = i;
                    bestDist = d;
                }
            return best;
        }

        void setParam (const char* id, float v)
        {
            if (auto* p = state.getParameter (id))
                p->setValueNotifyingHost (p->convertTo0to1 (v));
        }

        void paintNodes (juce::Graphics& g, bool active)
        {
            const double t = juce::Time::getMillisecondCounterHiRes() * 0.001;
            for (int i = 0; i < (int) nodes().size(); ++i)
            {
                const auto& n = nodes()[(size_t) i];
                const auto c = juce::Colour (n.colour).withMultipliedAlpha (active ? 1.0f : 0.4f);
                const auto pos = nodePos (i);
                const bool flat = n.gainId != nullptr && std::abs (value (n.gainId)) < 0.05f && ! isDynamic (n);
                // Dynamic: rings that pulse with how hard the band works, a slow breath while it waits, and a dot
                // where the gain is right now.
                if (isDynamic (n))
                {
                    const float amount = module.dynamicAmount[(size_t) n.band].load();
                    const float breath = 0.5f + 0.5f * (float) std::sin (t * 3.0 + i);
                    for (int ring = 0; ring < 2; ++ring)
                    {
                        const float radius = 10.0f + 6.0f * (float) ring + 14.0f * amount + 2.0f * breath;
                        g.setColour (c.withAlpha ((0.25f + 0.55f * amount) * (ring == 0 ? 1.0f : 0.5f)));
                        g.drawEllipse (juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (pos), 1.6f);
                    }
                    const float live = value (n.gainId) * amount;
                    const juce::Point<float> livePos (pos.x, yForDb (live));
                    g.setColour (c.withAlpha (0.5f));
                    g.drawLine (pos.x, pos.y, livePos.x, livePos.y, 1.0f);
                    g.setColour (c);
                    g.fillEllipse (juce::Rectangle<float> (6.0f, 6.0f).withCentre (livePos));
                    g.setColour (palette::textDim);
                    g.setFont (DieslLookAndFeel::font (10.5f, true));
                    g.drawText ("DYN " + juce::String (juce::roundToInt (value (EqModule::ids::threshold[n.band]))) + " dB",
                                juce::Rectangle<float> (80.0f, 12.0f).withPosition (pos.translated (14.0f, value (n.gainId) >= 0 ? 6.0f : -18.0f)),
                                juce::Justification::centredLeft);
                }
                const float size = i == dragging || i == hovered ? 16.0f : 13.0f;
                g.setColour (palette::background);
                g.fillEllipse (juce::Rectangle<float> (size + 4.0f, size + 4.0f).withCentre (pos));
                g.setColour (flat ? c.withAlpha (0.45f) : c);
                g.fillEllipse (juce::Rectangle<float> (size, size).withCentre (pos));
                g.setColour (palette::background);
                g.setFont (DieslLookAndFeel::font (9.5f, true));
                g.drawText (juce::String (i + 1), juce::Rectangle<float> (size, size).withCentre (pos), juce::Justification::centred);
            }

            // What the hovered or dragged point is set to.
            const int shown = dragging >= 0 ? dragging : hovered;
            if (shown >= 0)
            {
                const auto& n = nodes()[(size_t) shown];
                juce::String text = n.name;
                const double f = n.freqId != nullptr ? value (n.freqId) : n.fixedFreq;
                text << "  " << (f >= 1000.0 ? juce::String (f / 1000.0, 2) + " kHz" : juce::String (juce::roundToInt (f)) + " Hz");
                if (n.gainId != nullptr)
                    text << "  " << (value (n.gainId) > 0 ? "+" : "") << juce::String (value (n.gainId), 1) << " dB";
                if (isDynamic (n))
                    text << "  dynamic over " << juce::roundToInt (value (EqModule::ids::threshold[n.band])) << " dB";
                const auto pos = nodePos (shown);
                g.setFont (DieslLookAndFeel::font (12.0f, true));
                const float w = (float) juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), text) + 16.0f;
                auto box = juce::Rectangle<float> (w, 22.0f).withCentre (pos.translated (0.0f, pos.y > plotArea().getCentreY() ? -30.0f : 30.0f));
                box = box.constrainedWithin (getLocalBounds().toFloat().reduced (4.0f));
                g.setColour (palette::panelRaised.withAlpha (0.95f));
                g.fillRoundedRectangle (box, 5.0f);
                g.setColour (juce::Colour (n.colour));
                g.drawRoundedRectangle (box, 5.0f, 1.0f);
                g.setColour (palette::text);
                g.drawText (text, box, juce::Justification::centred);
            }
        }

        void mouseMove (const juce::MouseEvent& e) override
        {
            const int i = nodeAt (e.position);
            if (i != hovered)
            {
                hovered = i;
                setMouseCursor (i >= 0 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
                repaint();
            }
        }

        void mouseExit (const juce::MouseEvent&) override
        {
            hovered = -1;
            repaint();
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            dragging = nodeAt (e.position);
            lastDrag = e.position;
            if (dragging < 0)
                return;
            const auto& n = nodes()[(size_t) dragging];
            if (e.mods.isPopupMenu())
            {
                const int i = dragging;
                dragging = -1;
                showMenu (i);
                return;
            }
            for (auto* id : { n.freqId, n.gainId })
                if (id != nullptr)
                    if (auto* p = state.getParameter (id))
                        p->beginChangeGesture();
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (dragging < 0)
                return;
            const auto& n = nodes()[(size_t) dragging];
            // Shift: fine, a quarter of the movement.
            const auto target = e.mods.isShiftDown() ? nodePos (dragging) + (e.position - lastDrag) * 0.25f : e.position;
            lastDrag = e.position;
            if (n.freqId != nullptr)
                setParam (n.freqId, (float) freqForX (target.x));
            if (n.gainId != nullptr)
                setParam (n.gainId, juce::jlimit (-12.0f, 12.0f, dbForY (target.y)));
            repaint();
        }

        void mouseUp (const juce::MouseEvent&) override
        {
            if (dragging < 0)
                return;
            const auto& n = nodes()[(size_t) dragging];
            for (auto* id : { n.freqId, n.gainId })
                if (id != nullptr)
                    if (auto* p = state.getParameter (id))
                        p->endChangeGesture();
            dragging = -1;
        }

        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            const int i = nodeAt (e.position);
            if (i < 0)
                return;
            const auto& n = nodes()[(size_t) i];
            if (n.gainId != nullptr)
                setParam (n.gainId, 0.0f);
            else if (n.freqId != nullptr)
                setParam (n.freqId, i == 0 ? 20.0f : 20000.0f); // a cut double-clicked goes out of the way
        }

        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
        {
            const int i = nodeAt (e.position);
            if (i < 0)
                return;
            const auto& n = nodes()[(size_t) i];
            if (isDynamic (n))
                setParam (EqModule::ids::threshold[n.band], juce::jlimit (-60.0f, 0.0f, value (EqModule::ids::threshold[n.band]) + (w.deltaY > 0 ? 1.0f : -1.0f)));
            else if (n.gainId != nullptr)
                setParam (n.gainId, juce::jlimit (-12.0f, 12.0f, value (n.gainId) + (w.deltaY > 0 ? 0.5f : -0.5f)));
        }

        void showMenu (int i)
        {
            const auto& n = nodes()[(size_t) i];
            juce::PopupMenu menu;
            menu.addSectionHeader (n.name);
            if (n.band >= 0)
            {
                const bool dyn = isDynamic (n);
                menu.addItem (1, "Static: always", true, ! dyn);
                menu.addItem (2, "Dynamic: only while it is too much", true, dyn);
                juce::PopupMenu thr;
                for (int db = -12; db >= -48; db -= 6)
                    thr.addItem (100 - db, juce::String (db) + " dB", true, dyn && juce::roundToInt (value (EqModule::ids::threshold[n.band])) == db);
                menu.addSubMenu ("Threshold (or the wheel)", thr, dyn);
            }
            menu.addItem (3, n.gainId != nullptr ? "Reset to 0 dB" : "Out of the way");
            menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(),
                                [this, i] (int r) {
                                    const auto& node = nodes()[(size_t) i];
                                    if (r == 1 || r == 2)
                                        setParam (EqModule::ids::dyn[node.band], r == 2 ? 1.0f : 0.0f);
                                    else if (r == 3)
                                        node.gainId != nullptr ? setParam (node.gainId, 0.0f) : setParam (node.freqId, i == 0 ? 20.0f : 20000.0f);
                                    else if (r > 100)
                                        setParam (EqModule::ids::threshold[node.band], (float) (100 - r));
                                });
        }

        int dragging = -1, hovered = -1;
        juce::Point<float> lastDrag;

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
        inline static const juce::Colour beforeColour { 0xff6fa8ff }, deltaColour { 0xffffb347 };
        View view = View::both;
        juce::TextButton showBoth { "Both" }, showBefore { "Before EQ" }, showAfter { "After EQ" };
        // Spectrum plot range: 60 dB below a top that follows the loudest part of the input, so a 12 dB cut
        // is a fifth of the height whatever the level.
        static constexpr float floorDb = -120.0f, specRange = 60.0f, silenceDb = -80.0f;
        float specTop = -20.0f;

        Equalizer::Settings settings() const { return module.getSettings(); }

        // Spectrum of a tap; peaks fall slowly so the picture is calm.
        void analyse (const SignalTap& tap, std::array<float, points>& shown)
        {
            tap.read (samples.data(), (int) samples.size());
            std::array<float, points> now {};
            analyser.analyse (samples.data(), module.getSampleRate(), now);
            for (int i = 0; i < points; ++i)
            {
                auto& v = shown[(size_t) i];
                v = now[(size_t) i] > v ? now[(size_t) i] : v - 1.5f;
            }
        }

        void timerCallback() override
        {
            analyse (module.tapIn, inDb);
            analyse (module.tapOut, outDb);
            // The view follows the input's level, but never zooms into near silence: under about -80 dB (a closed
            // gate's tail, hiss) nothing is drawn as if it were a signal.
            const float loudest = *std::max_element (inDb.begin(), inDb.end());
            if (loudest > silenceDb)
                specTop += 0.08f * (juce::jlimit (-40.0f, 0.0f, loudest + 6.0f) - specTop);
            repaint();
        }

        EqModule& module;
        juce::AudioProcessorValueTreeState& state;
        juce::Colour colour;
        SpectrumAnalyser<points> analyser;
        std::vector<float> samples = std::vector<float> ((size_t) SpectrumAnalyser<points>::size);
        std::array<float, points> inDb {}, outDb {};
    };
} // namespace

const ModuleInfo EqModule::info {
    "Equalizer", "EQ", "Diesl EQ",
    "Final tone shaping after amp and cab.",
    ids::on, 0xff7bd88f
};

void EqModule::addParameters (juce::AudioProcessorValueTreeState::ParameterLayout& layout) const
{
    addCoreParameters (layout);
    // Appended; states saved before it load with it off (getLegacyValues), so they sound as they did.
    addSteepParameter (layout);
    addDynamicParameters (layout);
}

void EqModule::addDynamicParameters (juce::AudioProcessorValueTreeState::ParameterLayout& layout)
{
    using namespace params;
    static const char* names[4] { "Low", "Low Mid", "High Mid", "High" };
    for (int b = 0; b < 4; ++b)
    {
        addBool (layout, ids::dyn[b], (juce::String ("EQ ") + names[b] + " Dynamic").toRawUTF8(), false);
        addFloat (layout, ids::threshold[b], (juce::String ("EQ ") + names[b] + " Threshold").toRawUTF8(), Range (-60.0f, 0.0f, 0.1f), -30.0f, formatDb);
    }
}

void EqModule::addSteepParameter (juce::AudioProcessorValueTreeState::ParameterLayout& layout)
{
    params::addBool (layout, ids::steep, "EQ Steep Cuts", true);
}

void EqModule::addCoreParameters (juce::AudioProcessorValueTreeState::ParameterLayout& layout)
{
    using namespace params;
    addBool (layout, ids::on, "EQ On", true);
    addFloat (layout, ids::lowCut, "Low Cut", skewed (20.0f, 400.0f, 80.0f), 70.0f, formatHz);
    addFloat (layout, ids::low, "Low", Range (-12.0f, 12.0f, 0.1f), 0.0f, formatDb);
    addFloat (layout, ids::mid1, "Low Mid", Range (-12.0f, 12.0f, 0.1f), 0.0f, formatDb);
    addFloat (layout, ids::mid1Freq, "Low Mid Freq", skewed (150.0f, 1500.0f, 450.0f), 450.0f, formatHz);
    addFloat (layout, ids::mid2, "High Mid", Range (-12.0f, 12.0f, 0.1f), 0.0f, formatDb);
    addFloat (layout, ids::mid2Freq, "High Mid Freq", skewed (800.0f, 6000.0f, 2000.0f), 2000.0f, formatHz);
    addFloat (layout, ids::high, "High", Range (-12.0f, 12.0f, 0.1f), 0.0f, formatDb);
    addFloat (layout, ids::highCut, "High Cut", skewed (2000.0f, 20000.0f, 8000.0f), 12000.0f, formatHz);
}

juce::String EqModule::help (const juce::String& id)
{
    static const std::map<juce::String, juce::String> texts {
        { ids::lowCut, "Removes rumble below this frequency. 80-120 Hz keeps guitars out of the bass's way." },
        { ids::low, "Bass: more for a fuller sound, less if it is boomy." },
        { ids::mid1, "Low mids: cut for a tighter, less muddy sound, boost for warmth." },
        { ids::mid1Freq, "Which low-mid frequency the Low mid knob works on." },
        { ids::mid2, "High mids: boost to cut through the mix, cut if it sounds honky or harsh." },
        { ids::mid2Freq, "Which high-mid frequency the High mid knob works on." },
        { ids::high, "Treble: more for sparkle, less if it is fizzy." },
        { ids::highCut, "Removes fizz above this frequency. 8-10 kHz is typical for distorted guitars." },
        { ids::steep, "Low cut and High cut at 24 dB per octave instead of 12." },
        { ids::dyn[0], "Dynamic: the Low gain only acts while the lows are over the threshold - tames boom on palm mutes or a close mic, leaves the rest full." },
        { ids::dyn[1], "Dynamic: the Low mid gain only acts while that band is over the threshold - takes mud or boxiness out only when it builds up." },
        { ids::dyn[2], "Dynamic: the High mid gain only acts while that band is over the threshold - tames harsh notes and shouts, the rest keeps its bite." },
        { ids::dyn[3], "Dynamic: the High gain only acts while the top is over the threshold - takes fizz or sibilance down only when it is too much." },
        { ids::threshold[0], "Level where the dynamic Low band starts to act; its full gain is 12 dB above." },
        { ids::threshold[1], "Level where the dynamic Low mid band starts to act; its full gain is 12 dB above." },
        { ids::threshold[2], "Level where the dynamic High mid band starts to act; its full gain is 12 dB above." },
        { ids::threshold[3], "Level where the dynamic High band starts to act; its full gain is 12 dB above." },
    };
    const auto it = texts.find (id);
    return it != texts.end() ? it->second : juce::String();
}

void EqModule::attach (juce::AudioProcessorValueTreeState& s)
{
    enable = param (s, ids::on);
    lowCut = param (s, ids::lowCut);
    low = param (s, ids::low);
    mid1 = param (s, ids::mid1);
    mid1Freq = param (s, ids::mid1Freq);
    mid2 = param (s, ids::mid2);
    mid2Freq = param (s, ids::mid2Freq);
    high = param (s, ids::high);
    highCut = param (s, ids::highCut);
    steep = param (s, ids::steep);
    for (int b = 0; b < 4; ++b)
    {
        dynParams[(size_t) b] = param (s, ids::dyn[b]);
        thrParams[(size_t) b] = param (s, ids::threshold[b]);
    }
}

bool EqModule::anyDynamic() const
{
    for (auto* p : dynParams)
        if (p != nullptr && p->load() > 0.5f)
            return true;
    return false;
}

Equalizer::Settings EqModule::getLiveSettings() const
{
    auto s = getSettings();
    float* gains[4] { &s.low, &s.mid1, &s.mid2, &s.high };
    for (int b = 0; b < 4; ++b)
        if (dynParams[(size_t) b] != nullptr && dynParams[(size_t) b]->load() > 0.5f)
            *gains[b] *= dynamicAmount[(size_t) b].load (std::memory_order_relaxed);
    return s;
}

Equalizer::Settings EqModule::getSettings() const
{
    return { val (lowCut), val (low), val (mid1Freq), val (mid1), val (mid2Freq), val (mid2), val (high), val (highCut), val (steep) > 0.5f };
}

void EqModule::prepare (double sr, int maxBlock, int numChannels)
{
    sampleRate = sr;
    blockSize = maxBlock;
    for (auto& eq : eqs)
        eq.prepare (sr);
    dry.assign ((size_t) (maxBlock * juce::jlimit (1, maxChannels, numChannels)), 0.0f);
    envAttack = timeCoeff (3.0f, sr);
    envRelease = timeCoeff (80.0f, sr);
    for (auto& f : detectFreq)
        f = -1.0f;
    mono.assign ((size_t) maxBlock, 0.0f);
}

void EqModule::reset()
{
    for (auto& eq : eqs)
        eq.reset();
    for (auto& d : detect)
        d.reset();
    env.fill (-120.0f);
}

void EqModule::pushTap (SignalTap& tap, const float* const* channels, int numChannels, int n)
{
    if (numChannels == 1)
    {
        tap.push (channels[0], n);
        return;
    }
    for (int i = 0; i < n; ++i)
        mono[(size_t) i] = 0.5f * (channels[0][i] + channels[1][i]);
    tap.push (mono.data(), n);
}

void EqModule::process (float* const* channels, int numChannels, int n)
{
    numChannels = std::min (numChannels, maxChannels);
    jassert (n <= blockSize);
    const auto settings = getSettings();
    const bool isDelta = delta.load(), isCompare = compare.load();
    if (tapIn.active.load())
        pushTap (tapIn, channels, numChannels, n);

    if (isDelta || isCompare)
        for (int c = 0; c < numChannels; ++c)
            std::copy (channels[c], channels[c] + n, dry.data() + (size_t) (c * blockSize));

    if (! anyDynamic())
    {
        for (int c = 0; c < numChannels; ++c)
        {
            eqs[(size_t) c].setSettings (settings);
            eqs[(size_t) c].process (channels[c], n); // keeps running while comparing, so switching back is seamless
        }
    }
    else
    {
        // Dynamic bands: detectors on the mono input, the gains updated every 32 samples.
        const float freqs[4] { 150.0f, settings.mid1Freq, settings.mid2Freq, 5000.0f };
        for (int b = 0; b < 4; ++b)
            if (freqs[b] != detectFreq[b])
            {
                detectFreq[b] = freqs[b];
                const auto type = b == lowBand ? Biquad::Type::lowPass : (b == highBand ? Biquad::Type::highPass : Biquad::Type::bandPass);
                detect[b].set (type, sampleRate, freqs[b], b == lowBand || b == highBand ? 0.707 : 1.2);
            }
        bool dynamic[4];
        float thr[4];
        for (int b = 0; b < 4; ++b)
        {
            dynamic[b] = dynParams[(size_t) b]->load() > 0.5f;
            thr[b] = thrParams[(size_t) b]->load();
        }
        constexpr int sub = 32;
        for (int start = 0; start < n; start += sub)
        {
            const int len = std::min (sub, n - start);
            for (int b = 0; b < 4; ++b)
            {
                float e = env[(size_t) b];
                for (int i = start; i < start + len; ++i)
                {
                    float m = 0.0f;
                    for (int c = 0; c < numChannels; ++c)
                        m += channels[c][i];
                    const float level = gainToDb (std::abs (detect[b].processSample (m / (float) numChannels)));
                    e = level + (level > e ? envAttack : envRelease) * (e - level);
                }
                env[(size_t) b] = e;
            }
            auto live = settings;
            float* gains[4] { &live.low, &live.mid1, &live.mid2, &live.high };
            for (int b = 0; b < 4; ++b)
                if (dynamic[b])
                {
                    const float amount = juce::jlimit (0.0f, 1.0f, (env[(size_t) b] - thr[b]) / dynamicRangeDb);
                    *gains[b] *= amount;
                    dynamicAmount[(size_t) b].store (amount, std::memory_order_relaxed);
                }
            for (int c = 0; c < numChannels; ++c)
            {
                eqs[(size_t) c].setSettings (live);
                eqs[(size_t) c].process (channels[c] + start, len);
            }
        }
    }

    for (int c = 0; c < numChannels; ++c)
    {
        float* x = channels[c];
        const float* d = dry.data() + (size_t) (c * blockSize);
        if (isCompare)
            std::copy (d, d + n, x);
        else if (isDelta)
            for (int i = 0; i < n; ++i)
                x[i] -= d[i];
    }

    if (tapOut.active.load())
        pushTap (tapOut, channels, numChannels, n);
}

namespace
{
    // The page owns the listening aids: leaving it turns Delta off again.
    class EqPage : public ModulePage
    {
    public:
        EqPage (juce::AudioProcessorValueTreeState& s, EqModule& m) : ModulePage (s, m), eq (m) {}
        ~EqPage() override
        {
            eq.delta = false;
            eq.compare = false;
        }

    private:
        EqModule& eq;
    };
} // namespace

std::unique_ptr<juce::Component> EqModule::createPage (juce::AudioProcessorValueTreeState& state)
{
    delta = false;
    compare = false;
    auto page = std::make_unique<EqPage> (state, *this);
    page->addPicture (std::make_unique<EqCurve> (*this, state, juce::Colour (info.colour)), -1); // as big as the page allows
    auto* deltaButton = page->addSwitch ("Delta", "Plays only what the EQ adds or removes. Turn a knob and you hear exactly that part of the sound.");
    deltaButton->setToggleState (false, juce::dontSendNotification);
    deltaButton->onClick = [this, deltaButton] { delta = deltaButton->getToggleState(); };
    page->addSwitch (ids::steep, "Steep cuts", "Low cut and High cut at 24 dB per octave instead of 12: they take away much more just past the frequency.");
    page->addKnob (ids::lowCut, "Low cut");
    page->addKnob (ids::low, "Low");
    page->addKnob (ids::mid1, "Low mid");
    page->addKnob (ids::mid1Freq, "Freq");
    page->addKnob (ids::mid2, "High mid");
    page->addKnob (ids::mid2Freq, "Freq");
    page->addKnob (ids::high, "High");
    page->addKnob (ids::highCut, "High cut");
    return page;
}

// Starting points for a guitar in the mix; the values not listed stay at their defaults.
std::vector<FactoryBlockPreset> EqModule::getFactoryPresets() const
{
    return {
        // The Nikous Mix template's settings (buses, drums, synths, returns, game), so its tracks show a name.
        { "Master subsonic + air", { { ids::lowCut, 25.0f }, { ids::highCut, 20000.0f }, { ids::high, 1.5f } }, "Bus", "master: below 25 Hz out, air" },
        { "Lead vocal bus", { { ids::lowCut, 80.0f }, { ids::highCut, 20000.0f }, { ids::high, 1.0f } }, "Bus", "lows out, a touch of air" },
        { "Backing vocal bus", { { ids::lowCut, 140.0f }, { ids::highCut, 20000.0f } }, "Bus", "thin them under the lead" },
        { "Choir bus", { { ids::lowCut, 180.0f }, { ids::highCut, 20000.0f }, { ids::high, -1.5f } }, "Bus", "thin and a little darker" },
        { "Rhythm guitar bus", { { ids::lowCut, 100.0f }, { ids::highCut, 20000.0f }, { ids::mid1, -1.0f }, { ids::mid1Freq, 220.0f }, { ids::mid2, 1.0f }, { ids::mid2Freq, 3500.0f } }, "Bus", "tight lows, less mud, presence" },
        { "Lead guitar bus", { { ids::lowCut, 100.0f }, { ids::highCut, 20000.0f } }, "Bus", "just the lows out" },
        { "Acoustic bus", { { ids::lowCut, 80.0f }, { ids::highCut, 20000.0f }, { ids::high, 1.0f } }, "Bus", "lows out, air on top" },
        { "Low cut 25 Hz", { { ids::lowCut, 25.0f }, { ids::highCut, 20000.0f } }, "Bus", "subsonic only" },
        { "Low cut 30 Hz", { { ids::lowCut, 30.0f }, { ids::highCut, 20000.0f } }, "Bus", "bass, synth bus: rumble out" },
        { "Low cut 40 Hz", { { ids::lowCut, 40.0f }, { ids::highCut, 20000.0f } }, "Bus", "parallel and SFX buses" },
        { "Low cut 120 Hz", { { ids::lowCut, 120.0f }, { ids::highCut, 20000.0f } }, "Bus", "voices, thin sources" },
        { "Delay return", { { ids::lowCut, 250.0f }, { ids::highCut, 20000.0f } }, "Bus", "echoes without low mud" },
        { "Drums bus", { { ids::lowCut, 30.0f }, { ids::highCut, 20000.0f }, { ids::high, 1.5f } }, "Drums", "rumble out, a little air" },
        { "Kick", { { ids::lowCut, 30.0f }, { ids::highCut, 20000.0f }, { ids::low, 2.0f }, { ids::mid1, -4.0f }, { ids::mid1Freq, 350.0f }, { ids::mid2, 3.0f }, { ids::mid2Freq, 4000.0f } }, "Drums", "punch at 60, box out, click" },
        { "Snare", { { ids::lowCut, 90.0f }, { ids::highCut, 20000.0f }, { ids::mid1, 2.0f }, { ids::mid1Freq, 200.0f }, { ids::mid2, 2.0f }, { ids::mid2Freq, 5000.0f } }, "Drums", "body at 200, crack at 5k" },
        { "Toms", { { ids::lowCut, 60.0f }, { ids::highCut, 20000.0f }, { ids::mid1, -3.0f }, { ids::mid1Freq, 400.0f }, { ids::mid2, 2.0f }, { ids::mid2Freq, 4000.0f } }, "Drums", "box out at 400, attack at 4k" },
        { "Overheads", { { ids::lowCut, 180.0f }, { ids::highCut, 20000.0f }, { ids::high, 2.0f }, { ids::mid1, -2.0f }, { ids::mid1Freq, 400.0f } }, "Drums", "cymbals: lows out, air" },
        { "Room mics", { { ids::lowCut, 80.0f }, { ids::highCut, 10000.0f }, { ids::mid1, -2.0f }, { ids::mid1Freq, 500.0f } }, "Drums", "band-limited room" },
        { "Drum machine", { { ids::lowCut, 30.0f }, { ids::highCut, 20000.0f }, { ids::mid1, -2.0f }, { ids::mid1Freq, 400.0f } }, "Drums", "whole kit: lows, 400 dip" },
        { "Drum crush", { { ids::lowCut, 60.0f }, { ids::highCut, 10000.0f } }, "Drums", "parallel smash, band-limited" },
        { "Synth lead", { { ids::lowCut, 100.0f }, { ids::highCut, 20000.0f }, { ids::high, 1.0f }, { ids::mid1, -1.5f }, { ids::mid1Freq, 500.0f } }, "Instruments", "high-pass, mid dip, air" },
        { "Pad", { { ids::lowCut, 100.0f }, { ids::highCut, 12000.0f }, { ids::mid1, -2.0f }, { ids::mid1Freq, 500.0f } }, "Instruments", "band-limited, mid dip" },
        { "Synth bass", { { ids::lowCut, 30.0f }, { ids::highCut, 20000.0f }, { ids::mid1, -2.0f }, { ids::mid1Freq, 300.0f } }, "Instruments", "rumble and mud out" },
        { "Radio voice", { { ids::lowCut, 300.0f }, { ids::highCut, 3500.0f }, { ids::mid2, 4.0f }, { ids::mid2Freq, 1500.0f } }, "Game", "band-pass 300 Hz - 3.5 kHz" },
        { "PA horn", { { ids::lowCut, 400.0f }, { ids::highCut, 3000.0f }, { ids::mid2, 5.0f }, { ids::mid2Freq, 1800.0f } }, "Game", "loudspeaker band, 1.8k bite" },

        // Bass (BassStack's genres).
        { "Punk pick bite", { { ids::lowCut, 35.0f }, { ids::low, 1.0f }, { ids::mid1, -2.0f }, { ids::mid1Freq, 400.0f }, { ids::mid2, 4.0f },
                              { ids::mid2Freq, 1500.0f }, { ids::high, 2.0f }, { ids::highCut, 12000.0f } }, "Bass", "pick bass through loud guitars" },
        { "Indie round", { { ids::lowCut, 30.0f }, { ids::low, 2.0f }, { ids::mid1, -2.0f }, { ids::mid1Freq, 300.0f }, { ids::high, -3.0f },
                           { ids::highCut, 6000.0f } }, "Bass", "warm, rounded, no clank" },
        { "Synthwave sub", { { ids::lowCut, 30.0f }, { ids::low, 4.0f }, { ids::mid1, -4.0f }, { ids::mid1Freq, 400.0f }, { ids::mid2, 2.0f },
                             { ids::mid2Freq, 2500.0f }, { ids::highCut, 12000.0f } }, "Bass", "deep sub, mids out, some click" },

        { "Flat", { { ids::lowCut, 20.0f }, { ids::highCut, 20000.0f } }, "Guitar", "start from zero" },
        { "Tighten low end", { { ids::lowCut, 110.0f }, { ids::low, -2.0f } }, "Guitar", "high gain, busy mixes" },
        { "Cut mud 300 Hz", { { ids::mid1, -4.0f }, { ids::mid1Freq, 300.0f } }, "Guitar", "boomy cabs, dark amps" },
        { "Presence for the mix", { { ids::lowCut, 90.0f }, { ids::mid2, 2.5f }, { ids::mid2Freq, 2500.0f }, { ids::high, 1.5f } }, "Guitar", "guitar that cuts through" },
        { "Scoop", { { ids::low, 2.0f }, { ids::mid1, -5.0f }, { ids::mid1Freq, 500.0f }, { ids::high, 2.0f } }, "Guitar", "metal, pop punk rhythm" },
        { "Dark and warm", { { ids::low, 1.5f }, { ids::high, -3.5f }, { ids::highCut, 6000.0f } }, "Guitar", "jazz, soft cleans" },
        { "Tame high-gain fizz", { { ids::mid2, -3.0f }, { ids::mid2Freq, 4500.0f }, { ids::highCut, 7000.0f } }, "Guitar", "harsh distortion" },
        { "Telephone", { { ids::lowCut, 400.0f }, { ids::low, -6.0f }, { ids::mid2, 4.0f }, { ids::mid2Freq, 1500.0f },
                         { ids::high, -6.0f }, { ids::highCut, 3500.0f } }, "Guitar", "effect, intros" },
        { "Vocal clarity", { { ids::lowCut, 100.0f }, { ids::mid1, -2.5f }, { ids::mid1Freq, 300.0f }, { ids::mid2, 2.0f },
                             { ids::mid2Freq, 3500.0f }, { ids::high, 2.0f } }, "Vox", "most lead vocals" },
        { "Vocal de-mud", { { ids::lowCut, 120.0f }, { ids::mid1, -4.0f }, { ids::mid1Freq, 350.0f } }, "Vox", "boxy rooms, close mics" },
        { "Vocal air", { { ids::lowCut, 90.0f }, { ids::high, 3.5f }, { ids::highCut, 20000.0f } }, "Vox", "breathy, pop, ballads" },
        { "Backing vocals thin", { { ids::lowCut, 200.0f }, { ids::low, -3.0f }, { ids::mid2, -1.5f }, { ids::mid2Freq, 2500.0f } },
          "Vox", "stacks behind the lead" },
        // Dynamic: the band only acts while it is too much.
        { "Dynamic palm-mute boom", { { ids::lowCut, 80.0f }, { ids::low, -6.0f }, { ids::dyn[0], 1.0f }, { ids::threshold[0], -24.0f } },
          "Guitar", "tight chugs, full chords" },
        { "Dynamic harsh notes", { { ids::mid2, -5.0f }, { ids::mid2Freq, 3000.0f }, { ids::dyn[2], 1.0f }, { ids::threshold[2], -30.0f } },
          "Guitar", "tames piercing leads and spikes" },
        { "Dynamic fizz control", { { ids::high, -6.0f }, { ids::dyn[3], 1.0f }, { ids::threshold[3], -36.0f }, { ids::highCut, 16000.0f } },
          "Guitar", "fizz down only when it builds" },
        { "Vocal dynamic de-mud", { { ids::lowCut, 100.0f }, { ids::mid1, -5.0f }, { ids::mid1Freq, 300.0f }, { ids::dyn[1], 1.0f }, { ids::threshold[1], -30.0f } },
          "Vox", "boxy only on loud low notes" },
        { "Vocal dynamic de-harsh", { { ids::lowCut, 100.0f }, { ids::mid2, -5.0f }, { ids::mid2Freq, 3500.0f }, { ids::dyn[2], 1.0f }, { ids::threshold[2], -32.0f } },
          "Vox", "belted notes without the sting" },
        { "Vocal proximity control", { { ids::lowCut, 80.0f }, { ids::low, -6.0f }, { ids::dyn[0], 1.0f }, { ids::threshold[0], -28.0f } },
          "Vox", "boom only when you lean in" },
    };
}

} // namespace diesl
