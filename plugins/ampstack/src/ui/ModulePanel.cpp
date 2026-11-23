#include "ModulePanel.h"

#include "../SoundKit.h"

#include <map>

namespace ampstack
{

// --- Reverb picture -------------------------------------------------------------------------------

// What the reverb does to one pluck: the dry hit, the pre-delay gap, early reflections (denser and later
// for a bigger room) and the tail fading over the decay time, coloured by how bright it is. In Real space
// mode the tail is the envelope of the space's IR as it plays (after Size, Decay and Tone). Below, the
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
        const bool real = v (ids::revMode) > 0.5f;
        const auto space = real ? processor.getSpaceShape() : SpaceReverb::Shaped {};
        const bool hasSpace = ! space.envelopeDb.empty();

        auto r = getLocalBounds().toFloat();
        g.setColour (palette::background);
        g.fillRoundedRectangle (r, 8.0f);
        auto area = r.reduced (12.0f, 10.0f);
        auto bandArea = area.removeFromBottom (22.0f);
        area.removeFromBottom (8.0f);

        const float span = real ? std::max (0.6f, pre + (hasSpace ? space.seconds : 2.0f)) : std::max (0.6f, pre + decay * 1.15f);
        auto xFor = [&] (float t) { return area.getX() + area.getWidth() * t / span; };
        auto yFor = [&] (float db) { return juce::jmap (juce::jlimit (-60.0f, 0.0f, db), -60.0f, 0.0f, area.getBottom(), area.getY() + 14.0f); };

        g.setFont (DieslLookAndFeel::font (11.0f));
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

        if (real)
            paintSpace (g, space, area, xFor, yFor, pre, level, tail, isOn);
        else
            paintTail (g, area, xFor, yFor, span, pre, size, decay, level, tail, isOn);

        // Dry hit and pre-delay.
        g.setColour (palette::text);
        g.drawLine (xFor (0.0f) + 1.0f, yFor (-60.0f), xFor (0.0f) + 1.0f, yFor (0.0f), 2.4f);
        if (pre > 0.002f)
        {
            g.setColour (palette::textDim.withAlpha (0.12f));
            g.fillRect (juce::Rectangle<float> (xFor (0.0f) + 3.0f, area.getY(), xFor (pre) - xFor (0.0f) - 3.0f, area.getHeight()));
        }
        g.setColour (palette::textDim);
        g.setFont (DieslLookAndFeel::font (11.5f, true));
        juce::String header = "PRE-DELAY " + juce::String (juce::roundToInt (pre * 1000.0f)) + " ms   ";
        if (! real)
            header << "DECAY " << juce::String (decay, 2) << " s";
        else if (hasSpace)
            header << "DECAY " << juce::String (space.rt60, 2) << " s"
                   << (space.rt60 < space.naturalRt60 - 0.01f ? " (the space: " + juce::String (space.naturalRt60, 2) + " s)" : juce::String (" (as measured)"));
        g.drawText (header, area.withHeight (14.0f), juce::Justification::topRight);

        // Kept band (log 20 Hz - 20 kHz).
        auto fx = [&] (float f) { return bandArea.getX() + bandArea.getWidth() * std::log (f / 20.0f) / std::log (1000.0f); };
        g.setColour (palette::panelRaised);
        g.fillRoundedRectangle (bandArea, 4.0f);
        g.setGradientFill (juce::ColourGradient (tail.withAlpha (0.25f), fx (lowCut), 0.0f, tail.withAlpha (0.7f), fx (highCut), 0.0f, false));
        g.fillRoundedRectangle (juce::Rectangle<float> (fx (lowCut), bandArea.getY(), fx (highCut) - fx (lowCut), bandArea.getHeight()), 4.0f);
        g.setColour (palette::text);
        g.setFont (DieslLookAndFeel::font (11.0f, true));
        g.drawText ("REVERB KEEPS " + juce::String (juce::roundToInt (lowCut)) + " Hz - " + juce::String (highCut / 1000.0f, 1) + " kHz",
                    bandArea, juce::Justification::centred);
    }

private:
    template <typename XFor, typename YFor>
    void paintTail (juce::Graphics& g, juce::Rectangle<float> area, XFor xFor, YFor yFor, float span, float pre, float size, float decay, float level,
                    juce::Colour tail, bool isOn)
    {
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
    }

    // The space's real envelope from the pre-delay on: the direct sound, its reflections and the tail.
    template <typename XFor, typename YFor>
    void paintSpace (juce::Graphics& g, const SpaceReverb::Shaped& space, juce::Rectangle<float> area, XFor xFor, YFor yFor,
                     float pre, float level, juce::Colour tail, bool isOn)
    {
        if (space.envelopeDb.empty())
        {
            g.setColour (palette::textDim);
            g.setFont (DieslLookAndFeel::font (13.0f));
            g.drawText ("No space loaded yet", area, juce::Justification::centred);
            return;
        }
        const int count = (int) space.envelopeDb.size();
        juce::Path env;
        env.startNewSubPath (xFor (pre), yFor (-60.0f));
        for (int k = 0; k < count; ++k)
            env.lineTo (xFor (pre + space.seconds * (float) k / (float) count), yFor (level - 4.0f + space.envelopeDb[(size_t) k]));
        env.lineTo (xFor (pre + space.seconds), yFor (-60.0f));
        env.closeSubPath();
        g.setGradientFill (juce::ColourGradient (tail.withAlpha (isOn ? 0.75f : 0.2f), xFor (pre), area.getY(),
                                                 tail.withAlpha (isOn ? 0.15f : 0.05f), xFor (pre + space.seconds), area.getBottom(), false));
        g.fillPath (env);
        g.setColour (tail.withAlpha (isOn ? 0.95f : 0.35f));
        g.strokePath (env, juce::PathStrokeType (1.2f));
    }

    void timerCallback() override { repaint(); }
    AmpStackProcessor& processor;
    juce::Colour colour;
};

// --- Space picker (Reverb, Real space) ----------------------------------------------------------

// The spaces in the library's Spaces folder, the credit of the chosen one (OpenAIR's are CC BY: the authors are
// named wherever a space is picked) and, while the folder is empty, the way to the Sound kit.
class ModulePanel::SpacePicker : public juce::Component, private juce::Timer
{
public:
    SpacePicker (AmpStackProcessor& p, juce::Colour c) : processor (p), colour (c)
    {
        box.setColour (juce::ComboBox::backgroundColourId, palette::panel);
        box.setColour (juce::ComboBox::outlineColourId, palette::outline);
        box.setColour (juce::ComboBox::textColourId, palette::text);
        box.setColour (juce::ComboBox::arrowColourId, palette::textDim);
        box.setTextWhenNothingSelected ("Pick a space");
        box.setTooltip ("Measured rooms and halls in Music/AmpStack/Spaces. Size, Decay and Tone reshape the space, "
                        "the other knobs work as in Algorithmic mode.");
        box.onChange = [this] {
            const int i = box.getSelectedItemIndex();
            if (i >= 0 && i < files.size() && files[i] != processor.getSpaceStatus().file)
                processor.loadSpace (files[i]);
        };
        kitButton.setTooltip ("Opens the Sound kit: four free spaces from the OpenAIR library, one click each");
        kitButton.onClick = [this] { if (onOpenKit) onOpenKit(); };
        addChildComponent (box);
        addAndMakeVisible (kitButton);
        refresh();
        startTimer (1500);
    }

    std::function<void()> onOpenKit;

    void refresh()
    {
        files = spaceFiles();
        box.clear (juce::dontSendNotification);
        juce::StringArray names;
        for (const auto& f : files)
            names.add (spaceName (f));
        for (int i = 0; i < files.size(); ++i)
        {
            // Several files of one space (positions in the room) get their file name too.
            const bool shared = names.indexOf (names[i]) != i || names.indexOf (names[i], false, i + 1) >= 0;
            box.addItem (shared ? names[i] + " / " + files[i].getFileNameWithoutExtension() : names[i], i + 1);
        }
        box.setSelectedItemIndex (files.indexOf (processor.getSpaceStatus().file), juce::dontSendNotification);
        box.setVisible (! files.isEmpty());
        resized();
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (palette::background);
        g.fillRoundedRectangle (r, 8.0f);
        g.setColour (colour);
        g.fillRoundedRectangle (r.removeFromLeft (4.0f).reduced (0.0f, 8.0f), 2.0f);

        auto text = getLocalBounds().reduced (16, 8).withTrimmedRight (130);
        const auto status = processor.getSpaceStatus();
        if (files.isEmpty())
        {
            g.setColour (palette::text);
            g.setFont (DieslLookAndFeel::font (15.0f, true));
            g.drawText (status.state == AmpStackProcessor::LoadState::failed ? status.message : "No spaces in your library yet",
                        text.removeFromTop (text.getHeight() / 2), juce::Justification::bottomLeft);
            g.setColour (palette::textDim);
            g.setFont (DieslLookAndFeel::font (12.5f));
            g.drawFittedText ("Get four free OpenAIR spaces in the Sound kit (a room, a stairwell chamber, a hall, York Minster), "
                              "or put any stereo IR .wav into Music/AmpStack/Spaces.", text, juce::Justification::topLeft, 2, 0.85f);
            return;
        }

        text.removeFromTop (32);
        g.setFont (DieslLookAndFeel::font (12.5f));
        juce::String line;
        if (status.state == AmpStackProcessor::LoadState::failed)
            line = status.message;
        else if (status.state == AmpStackProcessor::LoadState::loading)
            line = "Loading " + spaceName (status.file) + " ...";
        else if (status.file == juce::File())
            line = "No space chosen: the reverb plays only the dry sound";
        else if (const auto* item = kitItemForSpace (status.file); item != nullptr && item->credit != nullptr)
            line = spaceName (status.file) + "  |  " + item->credit;
        else
            line = "Your own IR: " + status.file.getFileName();
        g.setColour (status.state == AmpStackProcessor::LoadState::failed ? palette::off : palette::textDim);
        g.drawFittedText (line, text, juce::Justification::centredLeft, 1, 0.8f);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (16, 8);
        kitButton.setBounds (r.removeFromRight (116).withSizeKeepingCentre (116, 30));
        box.setBounds (r.removeFromTop (30).removeFromLeft (std::min (380, r.getWidth() - 10)));
    }

private:
    void timerCallback() override
    {
        // A download landed (or a file went away): list again.
        if (spaceFiles() != files)
            refresh();
    }

    AmpStackProcessor& processor;
    juce::Colour colour;
    juce::ComboBox box;
    juce::TextButton kitButton { "Sound kit" };
    juce::Array<juce::File> files;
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
            g.setFont (DieslLookAndFeel::font (11.0f, true));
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
        g.setFont (DieslLookAndFeel::font (11.5f, true));
        g.drawText ("HOW LATE THE DOUBLES PLAY", r.reduced (14.0f, 8.0f).withHeight (14.0f), juce::Justification::topLeft);
        const auto labels = t.removeFromLeft (72.0f);
        auto xFor = [&] (float ms) { return t.getX() + t.getWidth() * juce::jlimit (0.0f, 45.0f, ms) / 45.0f; };
        g.setFont (DieslLookAndFeel::font (11.0f));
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

// --- Amp capture info ------------------------------------------------------------------------------

// What the loaded capture is: its place in a pack, the rate it was trained at, its stored loudness (what
// Normalise does with it), its input calibration, and a meter of how hard the guitar hits it.
class ModulePanel::AmpInfo : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    AmpInfo (AmpStackProcessor& p, juce::Colour c) : processor (p), colour (c)
    {
        setTooltip ("About the loaded capture. The bar is the level going into it (after Input): "
                    "a hotter signal drives the capture harder, like turning up the guitar into a real amp.");
        startTimerHz (20);
    }

    void paint (juce::Graphics& g) override
    {
        const auto info = processor.getAmpInfo();
        const auto pack = processor.getAmpPack();
        const auto file = processor.getModelStatus().file;
        const bool normalise = processor.getState().getRawParameterValue (ids::ampNormalise)->load() > 0.5f;

        auto r = getLocalBounds().toFloat();
        g.setColour (palette::background);
        g.fillRoundedRectangle (r, 8.0f);
        auto area = r.reduced (16.0f, 12.0f);
        auto meterArea = area.removeFromBottom (34.0f);
        area.removeFromBottom (8.0f);

        auto khz = [] (double hz) {
            const bool whole = std::abs (hz - std::round (hz / 1000.0) * 1000.0) < 1.0;
            return juce::String (hz / 1000.0, whole ? 0 : 1) + " kHz";
        };
        struct Cell
        {
            juce::String title, value, detail;
        };
        Cell cells[4] { { "GAIN STEP", "Single capture", "no pack of gain steps" }, { "TRAINED AT", "-", {} },
                        { "LOUDNESS", "-", {} }, { "INPUT CALIBRATION", "-", {} } };
        if (pack.isPack())
            cells[0] = { "GAIN STEP", juce::String (pack.index + 1) + " of " + juce::String (pack.files.size()),
                         Library::packStepName (file.getFileNameWithoutExtension()) };
        if (info.loaded)
        {
            const double host = processor.getSampleRate();
            cells[1].value = khz (info.trainedRate);
            if (host <= 0.0 || std::abs (host - info.trainedRate) < 0.5)
                cells[1].detail = "same as the session";
            else if (std::abs (info.runRate - info.trainedRate) < 0.5)
                cells[1].detail = "resampled to " + khz (host);
            else
                cells[1].detail = "runs at " + khz (host) + " (low latency)";

            const bool hasLoudness = ! std::isnan (info.loudnessDb);
            cells[2].value = hasLoudness ? juce::String (info.loudnessDb, 1) + " dB" : juce::String ("not in the file");
            if (! normalise)
                cells[2].detail = "Normalise is off";
            else if (! hasLoudness)
                cells[2].detail = "Normalise leaves it";
            else
                cells[2].detail = "Normalise: " + juce::String (info.normalisationDb >= 0.0f ? "+" : "") + juce::String (info.normalisationDb, 1) + " dB";

            const bool calibrated = ! std::isnan (info.inputLevelDbu);
            cells[3].value = calibrated ? "0 dBFS = " + juce::String (info.inputLevelDbu, 1) + " dBu" : juce::String ("not calibrated");
            cells[3].detail = calibrated ? "interface level of the capture" : "the file does not say";
        }

        const float cellW = area.getWidth() / 4.0f;
        for (int i = 0; i < 4; ++i)
        {
            auto cell = area.removeFromLeft (cellW).withTrimmedLeft (i == 0 ? 0.0f : 12.0f).withTrimmedRight (4.0f);
            if (i > 0)
            {
                g.setColour (palette::outline);
                g.drawVerticalLine ((int) cell.getX() - 8, cell.getY() + 4.0f, cell.getBottom() - 4.0f);
            }
            g.setColour (palette::textDim);
            g.setFont (DieslLookAndFeel::font (11.5f, true));
            g.drawText (cells[i].title, cell.removeFromTop (16.0f), juce::Justification::left, true);
            g.setColour (info.loaded ? palette::text : palette::textDim);
            g.setFont (DieslLookAndFeel::font (17.0f, true));
            g.drawText (cells[i].value, cell.removeFromTop (24.0f), juce::Justification::left, true);
            g.setColour (palette::textDim);
            g.setFont (DieslLookAndFeel::font (12.5f));
            g.drawText (cells[i].detail, cell.removeFromTop (17.0f), juce::Justification::left, true);
            // The pack as a row of dots, the playing step lit.
            if (i == 0 && pack.isPack())
            {
                const int n = pack.files.size();
                const float dot = juce::jlimit (3.0f, 8.0f, (cell.getWidth() - 4.0f) / (float) n - 3.0f);
                for (int k = 0; k < n; ++k)
                {
                    g.setColour (k == pack.index ? colour : palette::outline.brighter (0.3f));
                    g.fillEllipse (cell.getX() + (float) k * (dot + 3.0f), cell.getY() + 4.0f, dot, dot);
                }
            }
        }

        // Level into the capture, -60 ... 0 dBFS.
        g.setColour (palette::textDim);
        g.setFont (DieslLookAndFeel::font (11.5f, true));
        auto label = meterArea.removeFromLeft (150.0f);
        g.drawText ("LEVEL INTO THE AMP", label.removeFromTop (16.0f), juce::Justification::left);
        g.setFont (DieslLookAndFeel::font (12.5f));
        g.drawText (level > -59.0f ? juce::String (level, 1) + " dBFS peak" : juce::String ("no signal"), label, juce::Justification::left);
        const auto bar = meterArea.withTrimmedRight (8.0f).withHeight (10.0f).translated (0.0f, 5.0f);
        g.setColour (palette::panelRaised);
        g.fillRoundedRectangle (bar, 5.0f);
        auto xFor = [&bar] (float db) { return bar.getX() + bar.getWidth() * (juce::jlimit (-60.0f, 0.0f, db) + 60.0f) / 60.0f; };
        if (level > -60.0f)
        {
            g.setColour (level > -3.0f ? palette::danger : colour);
            g.fillRoundedRectangle (bar.withRight (xFor (level)), 5.0f);
        }
        if (hold > -60.0f)
        {
            g.setColour (palette::text);
            g.fillRect (juce::Rectangle<float> (2.0f, bar.getHeight() + 4.0f).withCentre ({ xFor (hold), bar.getCentreY() }));
        }
        g.setFont (DieslLookAndFeel::font (10.5f));
        g.setColour (palette::textDim.withAlpha (0.8f));
        for (float db : { -48.0f, -36.0f, -24.0f, -12.0f, 0.0f })
            g.drawText (juce::String ((int) db) + (db == 0.0f ? " dB" : ""),
                        juce::Rectangle<float> (40.0f, 12.0f).withCentre ({ xFor (db) - (db == 0.0f ? 18.0f : 0.0f), bar.getBottom() + 9.0f }),
                        juce::Justification::centred);
    }

private:
    void timerCallback() override
    {
        const float peak = juce::Decibels::gainToDecibels (processor.ampInputPeak.exchange (0.0f), -100.0f);
        level = std::max (peak, level - 1.5f); // falls about 30 dB a second
        if (peak >= hold || ++holdAge > 30)
        {
            hold = peak;
            holdAge = 0;
        }
        repaint();
    }

    AmpStackProcessor& processor;
    juce::Colour colour;
    float level = -100.0f, hold = -100.0f;
    int holdAge = 0;
};

// --- Cabinet IR picture -----------------------------------------------------------------------------

// The loaded IR's frequency response (what the cabinet does to the tone), with its length and rate.
class ModulePanel::CabPicture : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    CabPicture (AmpStackProcessor& p, juce::Colour c) : processor (p), colour (c)
    {
        setTooltip ("The cabinet's frequency response: how much of each frequency the IR keeps (0 dB = its loudest point). "
                    "Most guitar cabinets fall off steeply above about 5 kHz and below about 80 Hz. With Mic, Distance or "
                    "Resonance moved, the thin line is the IR as measured and the bright one what you hear.");
        startTimerHz (15);
    }

    void timerCallback() override
    {
        if (const auto v = processor.getCabVoicing(); ! (v == shownVoicing))
        {
            shownVoicing = v;
            repaint();
        }
    }

    void paint (juce::Graphics& g) override
    {
        const auto status = processor.getImpulseStatus();
        const auto info = processor.getImpulseInfo();
        auto r = getLocalBounds().toFloat();
        g.setColour (palette::background);
        g.fillRoundedRectangle (r, 8.0f);
        auto area = r.reduced (14.0f, 10.0f);
        auto top = area.removeFromTop (18.0f);
        g.setColour (palette::textDim);
        g.setFont (DieslLookAndFeel::font (11.5f, true));
        g.drawText ("FREQUENCY RESPONSE", top, juce::Justification::left);
        if (info.length > 0)
        {
            g.setFont (DieslLookAndFeel::font (12.5f));
            g.drawText (juce::String (info.lengthMs(), 1) + " ms (" + juce::String (info.length) + " samples)   "
                            + juce::String (info.sampleRate / 1000.0, 1) + " kHz   "
                            + (info.channels > 1 ? juce::String (info.channels) + " channels, first used" : juce::String ("mono")),
                        top.withTrimmedLeft (140.0f), juce::Justification::right, true);
        }
        area.removeFromTop (6.0f);
        auto labels = area.removeFromBottom (14.0f);
        auto plot = area.withTrimmedLeft (34.0f).withTrimmedRight (6.0f);

        constexpr float floorDb = -48.0f;
        auto xFor = [&plot] (float hz) { return plot.getX() + plot.getWidth() * std::log (hz / 20.0f) / std::log (1000.0f); };
        auto yFor = [&plot] (float db) { return plot.getY() + plot.getHeight() * juce::jlimit (0.0f, 1.0f, db / floorDb); };
        g.setFont (DieslLookAndFeel::font (10.5f));
        for (float db : { 0.0f, -12.0f, -24.0f, -36.0f, -48.0f })
        {
            g.setColour (palette::outline.withAlpha (0.6f));
            g.drawHorizontalLine ((int) yFor (db), plot.getX(), plot.getRight());
            g.setColour (palette::textDim.withAlpha (0.8f));
            g.drawText (juce::String ((int) db), juce::Rectangle<float> (area.getX(), yFor (db) - 6.0f, 30.0f, 12.0f), juce::Justification::right);
        }
        for (float hz : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f, 20000.0f })
        {
            g.setColour (palette::outline.withAlpha (0.6f));
            g.drawVerticalLine ((int) xFor (hz), plot.getY(), plot.getBottom());
            g.setColour (palette::textDim.withAlpha (0.8f));
            const auto text = hz >= 1000.0f ? juce::String ((int) (hz / 1000.0f)) + "k" : juce::String ((int) hz);
            g.drawText (text, juce::Rectangle<float> (40.0f, 14.0f).withCentre ({ juce::jmin (xFor (hz), plot.getRight() - 10.0f), labels.getCentreY() }),
                        juce::Justification::centred);
        }

        if (info.responseDb.empty())
        {
            g.setColour (palette::textDim);
            g.setFont (DieslLookAndFeel::font (14.0f));
            const bool none = status.file == juce::File();
            g.drawText (none ? "No IR loaded" : (status.state == AmpStackProcessor::LoadState::failed ? "Could not read the IR" : "Measuring..."),
                        plot, juce::Justification::centred);
            return;
        }
        // What the Mic, Distance and Resonance knobs do, on top of the measured response.
        const auto voicing = processor.getCabVoicing();
        const double rate = processor.getSampleRate() > 0.0 ? processor.getSampleRate() : 48000.0;
        auto pathOf = [&] (bool voiced) {
            juce::Path path;
            for (int i = 0; i < ImpulseInfo::responsePoints; ++i)
            {
                const float hz = ImpulseInfo::frequencyAt (i);
                const float db = info.responseDb[(size_t) i] + (voiced ? CabVoicing::responseDb (voicing, rate, hz) : 0.0f);
                const juce::Point<float> pt { xFor (hz), yFor (std::min (db, 0.0f)) };
                if (i == 0)
                    path.startNewSubPath (pt);
                else
                    path.lineTo (pt);
            }
            return path;
        };
        if (! voicing.neutral())
        {
            g.setColour (palette::textDim.withAlpha (0.7f));
            g.strokePath (pathOf (false), juce::PathStrokeType (1.0f));
        }
        juce::Path curve = pathOf (! voicing.neutral());
        auto fill = curve;
        fill.lineTo (plot.getRight(), plot.getBottom());
        fill.lineTo (plot.getX(), plot.getBottom());
        fill.closeSubPath();
        g.setGradientFill (juce::ColourGradient (colour.withAlpha (0.35f), 0.0f, plot.getY(), colour.withAlpha (0.02f), 0.0f, plot.getBottom(), false));
        g.fillPath (fill);
        g.setColour (colour);
        g.strokePath (curve, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

private:
    AmpStackProcessor& processor;
    juce::Colour colour;
    CabVoicing::Settings shownVoicing;
};

// The playing pack step under the Gain knob, cut short with "..." when it does not fit.
class ModulePanel::StepLabel : public juce::Label
{
public:
    void paint (juce::Graphics& g) override
    {
        g.setColour (palette::textDim);
        g.setFont (DieslLookAndFeel::font (12.5f));
        g.drawText (getText(), getLocalBounds(), juce::Justification::centredTop, true);
    }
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
        g.setFont (DieslLookAndFeel::font (20.0f, true));
        g.drawFittedText (empty ? (kind == Library::Kind::amp ? "No amp model loaded" : (kind == Library::Kind::pedal ? "No pedal capture loaded" : "No cabinet IR loaded"))
                                : st.file.getFileNameWithoutExtension(),
                          text.removeFromTop (text.getHeight() * 0.55f).toNearestInt(), juce::Justification::bottomLeft, 1, 0.8f);

        juce::String detail;
        g.setColour (palette::textDim);
        switch (st.state)
        {
            case AmpStackProcessor::LoadState::loading: detail = "Loading..."; break;
            case AmpStackProcessor::LoadState::failed: detail = "Could not load: " + st.message; g.setColour (palette::danger); break;
            case AmpStackProcessor::LoadState::ready:
                detail = st.file.getParentDirectory().getFileName();
                if (const auto pack = processor.getAmpPack(); kind == Library::Kind::amp && pack.isPack())
                    detail << "   -   Gain " << (pack.index + 1) << " / " << pack.files.size() << "  "
                           << Library::packStepName (st.file.getFileNameWithoutExtension());
                break;
            case AmpStackProcessor::LoadState::empty:
                detail = kind != Library::Kind::cab ? "Pick a .nam capture in the library on the right"
                                                    : "Pick a .wav cabinet IR in the library on the right";
                break;
        }
        g.setFont (DieslLookAndFeel::font (14.0f));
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
    modulePage.reset();
    presetBar.reset();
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
            { "Algorithmic", "A smooth synthetic room: Size and Decay shape it freely, from a booth to an endless wash." },
            { "Real space", "A measured room, chamber, hall or cathedral (an impulse response). Size stretches it, Decay shortens it." },
        };
        if (auto it = modeHelp.find (labels[i]); it != modeHelp.end())
            b->setTooltip (it->second);
        addAndMakeVisible (b);
    }
}

Knob* ModulePanel::addKnob (const char* id, const char* label)
{
    auto* k = knobs.add (new Knob (processor.getState(), id, label, colour, parameterHelp (id)));
    addAndMakeVisible (k);
    return k;
}

juce::String ModulePanel::descriptionFor (Module m)
{
    switch (m)
    {
        case Module::gate: return GateModule::info.description;
        case Module::comp: return CompModule::info.description;
        case Module::pitch: return "Moves your guitar up to an octave down or up: -12 with Tone around 500 Hz is a bass line, -2 drop D, Dry / Wet blends your guitar back in.";
        case Module::amp: return "The amp itself (a NAM capture of the head, no speaker). The speaker comes from the CAB block next to it.";
        case Module::cab: return "The speaker cabinet (an impulse response). Leave it off only for amp captures that already include a cabinet.";
        case Module::pedal: return "A captured drive, fuzz or boost pedal in front of the amp (any .nam pedal capture).";
        case Module::delay: return "Stereo echo with darker repeats and a little tape wobble. Sync follows the project tempo.";
        case Module::reverb: return "Room to hall, synthetic or a measured real space. Size sets how big it is, Decay how long it rings, Tone darkens the tail.";
        case Module::eq: return EqModule::info.description;
        case Module::doubler: return "Turns one take into a wide double-tracked pair. Works best on rhythm parts.";
    }
    return {};
}

void ModulePanel::rebuild()
{
    const auto& info = infoFor (module);
    colour = juce::Colour (info.colour);

    knobs.clear();
    modulePage.reset();
    switchAttachments.clear();
    switches.clear();
    divisionAttachment.reset();
    divisionBox.reset();
    fileSlot.reset();
    builtPackSize = 0;
    ampInfo.reset();
    cabPicture.reset();
    stepLabel.reset();
    reverbPicture.reset();
    spacePicker.reset();
    doublerPicture.reset();
    normaliseAttachment.reset();
    normaliseButton.reset();
    modeButtons.clear();
    modeParamId = {};

    power = std::make_unique<PowerButton> (processor.getState(), info.enableId, colour);
    addAndMakeVisible (*power);
    presetBar.reset();
    if (auto spec = blockPresetSpec (module))
    {
        if (module == Module::reverb)
        {
            spec->currentFile = [this] { return processor.getSpaceReference(); };
            spec->loadFile = [this] (const juce::String& ref) { processor.loadSpaceReference (ref); };
        }
        presetBar = std::make_unique<BlockPresetBar> (processor.getState(), std::move (*spec), colour);
        addAndMakeVisible (*presetBar);
    }

    switch (module)
    {
        case Module::gate:
        case Module::comp:
        case Module::eq:
            modulePage = processor.getEffectModule (module)->createPage (processor.getState());
            addAndMakeVisible (*modulePage);
            break;

        case Module::pitch:
            addKnob (ids::shiftSemitones, "Interval");
            addKnob (ids::shiftMix, "Dry / Wet");
            addKnob (ids::pitchTone, "Tone");
            addKnob (ids::shiftGlide, "Glide");
            break;

        case Module::amp:
            fileSlot = std::make_unique<FileSlot> (*this, processor, Library::Kind::amp, colour);
            fileSlot->browse.onClick = [this] { if (onBrowse) onBrowse (Library::Kind::amp); };
            addAndMakeVisible (*fileSlot);
            ampInfo = std::make_unique<AmpInfo> (processor, colour);
            addAndMakeVisible (*ampInfo);
            // A pack of captures (gain 1 ... 10): Gain steps through them, Input becomes the fine trim on top.
            // Without a pack the knob stays, greyed, and says why.
            builtPackSize = processor.getAmpPack().isPack() ? processor.getAmpPack().files.size() : 0;
            {
                auto* stepKnob = addKnob (ids::ampStep, "Gain");
                stepKnob->setComponentID (ids::ampStep);
                if (builtPackSize > 0)
                {
                    stepKnob->slider.setRange (1.0, (double) builtPackSize, 1.0);
                    stepKnob->slider.setMouseDragSensitivity (40 * builtPackSize);
                    stepKnob->slider.textFromValueFunction = [this] (double v) {
                        return juce::String (juce::roundToInt (v)) + " / " + juce::String (processor.getAmpPack().files.size());
                    };
                }
                else
                {
                    stepKnob->slider.textFromValueFunction = [] (double) { return juce::String ("-"); };
                    stepKnob->setEnabled (false);
                    stepKnob->setAlpha (0.35f);
                    stepKnob->slider.setTooltip (noGainStepsHelp);
                }
                stepLabel = std::make_unique<StepLabel>();
                stepLabel->setComponentID ("amp_step_name");
                addAndMakeVisible (*stepLabel);
                updateStepLabel();
            }
            addKnob (ids::ampInput, builtPackSize > 0 ? "Input trim" : "Input");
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
            addModeButtons (ids::revMode, { "Algorithmic", "Real space" }, { 0, 1 });
            if (builtMode == 1)
            {
                spacePicker = std::make_unique<SpacePicker> (processor, colour);
                spacePicker->onOpenKit = [this] { if (onOpenKit) onOpenKit(); };
                addAndMakeVisible (*spacePicker);
            }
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
            cabPicture = std::make_unique<CabPicture> (processor, colour);
            addAndMakeVisible (*cabPicture);
            addKnob (ids::cabMic, "Mic");
            addKnob (ids::cabDistance, "Distance");
            addKnob (ids::cabResonance, "Resonance");
            addKnob (ids::cabLevel, "Level");
            break;

        case Module::doubler:
            doublerPicture = std::make_unique<DoublerPicture> (processor, colour);
            addAndMakeVisible (*doublerPicture);
            addKnob (ids::dblMix, "Double");
            addKnob (ids::dblWidth, "Width");
            addKnob (ids::dblSpread, "Spread");
            addKnob (ids::dblHumanize, "Humanize");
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
    g.setFont (DieslLookAndFeel::font (24.0f, true));
    g.drawText (infoFor (module).name, header.removeFromTop (30), juce::Justification::centredLeft);
    g.setColour (palette::textDim);
    g.setFont (DieslLookAndFeel::font (14.0f));
    g.drawFittedText (descriptionFor (module), header, juce::Justification::topLeft, 1, 0.85f);
}

void ModulePanel::resized()
{
    auto r = getLocalBounds().reduced (24, 18);
    auto header = r.removeFromTop (56);
    if (power != nullptr)
        power->setBounds (header.removeFromRight (40).withSizeKeepingCentre (36, 36));
    if (presetBar != nullptr)
        presetBar->setBounds (header.withTrimmedRight (10).removeFromTop (30).removeFromRight (BlockPresetBar::preferredWidth));
    r.removeFromTop (16);

    if (modulePage != nullptr)
    {
        modulePage->setBounds (r);
        return;
    }

    if (fileSlot != nullptr)
    {
        fileSlot->setBounds (r.removeFromTop (92));
        r.removeFromTop (20);
    }
    // The Reverb's mode comes first, then (Real space) the space, then its picture.
    if (module == Module::reverb && ! modeButtons.isEmpty())
    {
        auto row = r.removeFromTop (34);
        for (auto* b : modeButtons)
        {
            b->setBounds (row.removeFromLeft (170));
            row.removeFromLeft (8);
        }
        r.removeFromTop (12);
    }
    if (spacePicker != nullptr)
    {
        spacePicker->setBounds (r.removeFromTop (66));
        r.removeFromTop (12);
    }
    for (juce::Component* picture : { (juce::Component*) reverbPicture.get(), (juce::Component*) doublerPicture.get(),
                                      (juce::Component*) ampInfo.get(), (juce::Component*) cabPicture.get() })
        if (picture != nullptr)
        {
            picture->setBounds (r.removeFromTop (picture == ampInfo.get() ? 138
                                                 : picture == cabPicture.get() ? 180
                                                 : spacePicker != nullptr ? 150
                                                 : module == Module::reverb ? 168 : 190));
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
    if (! modeButtons.isEmpty() && module != Module::reverb)
    {
        auto row = r.removeFromTop (36);
        for (auto* b : modeButtons)
        {
            b->setBounds (row.removeFromLeft (170));
            row.removeFromLeft (8);
        }
        r.removeFromTop (16);
    }
    if (normaliseButton != nullptr)
        normaliseButton->setBounds (r.removeFromBottom (38).removeFromLeft (230));
    if (stepLabel != nullptr)
        r.removeFromBottom (24);

    // Knobs: one row, centred, as large as the space allows.
    if (! knobs.isEmpty())
    {
        const int count = knobs.size();
        const int knobW = juce::jlimit (78, 132, r.getWidth() / count);
        const int knobH = juce::jlimit (110, 168, r.getHeight());
        auto row = r.withSizeKeepingCentre (knobW * count, knobH);
        for (auto* k : knobs)
            k->setBounds (row.removeFromLeft (knobW));
        // The step name sits under the Gain knob (the first one), a little wider than it.
        if (stepLabel != nullptr)
            stepLabel->setBounds (knobs[0]->getBounds().withY (knobs[0]->getBottom()).withHeight (18).expanded (14, 0));
    }
}

void ModulePanel::timerCallback()
{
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
    // The Gain step knob comes and goes with the pack.
    if (module == Module::amp)
        if (const auto pack = processor.getAmpPack(); (pack.isPack() ? pack.files.size() : 0) != builtPackSize)
            return rebuild();
    if (fileSlot != nullptr)
        fileSlot->repaint();
    for (juce::Component* c : { (juce::Component*) ampInfo.get(), (juce::Component*) cabPicture.get() })
        if (c != nullptr)
            c->repaint();
    updateStepLabel();
    if (spacePicker != nullptr)
        spacePicker->refresh();
}

void ModulePanel::updateStepLabel()
{
    if (stepLabel == nullptr)
        return;
    const auto pack = processor.getAmpPack();
    const auto file = processor.getModelStatus().file;
    stepLabel->setText (pack.isPack() ? Library::packStepName (file.getFileNameWithoutExtension()) : juce::String(), juce::dontSendNotification);
    stepLabel->setTooltip (pack.isPack() ? file.getFileName() : juce::String());
    stepLabel->repaint();
}

} // namespace ampstack
