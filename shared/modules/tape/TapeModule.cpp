#include "TapeModule.h"

#include "shared/core/DspMath.h"
#include "shared/ui/ModulePage.h"

#include <cmath>
#include <map>

namespace diesl
{

const ModuleInfo TapeModule::info {
    "Tape", "TAPE", "Diesl Tape",
    "Warmth and lo-fi: the glow of tape and vinyl, wow and flutter, hiss, crackle and age.",
    ids::on, 0xffc59d5f
};

void TapeModule::addParameters (juce::AudioProcessorValueTreeState::ParameterLayout& layout) const
{
    using namespace params;
    addBool (layout, ids::on, "Tape On", true);
    addFloat (layout, ids::drive, "Tape Drive", Range (0.0f, 18.0f, 0.1f), 4.0f, formatDb);
    addFloat (layout, ids::warmth, "Tape Warmth", Range (0.0f, 1.0f), 0.5f, formatPercent);
    addFloat (layout, ids::wow, "Tape Wow", Range (0.0f, 1.0f), 0.2f, formatPercent);
    addFloat (layout, ids::flutter, "Tape Flutter", Range (0.0f, 1.0f), 0.1f, formatPercent);
    addFloat (layout, ids::hiss, "Tape Hiss", Range (0.0f, 1.0f), 0.1f, formatPercent);
    addFloat (layout, ids::crackle, "Tape Crackle", Range (0.0f, 1.0f), 0.0f, formatPercent);
    addFloat (layout, ids::age, "Tape Age", Range (0.0f, 1.0f), 0.25f, formatPercent);
    addFloat (layout, ids::output, "Tape Output", Range (-12.0f, 12.0f, 0.1f), 0.0f, formatDb);
}

juce::String TapeModule::help (const juce::String& id)
{
    static const std::map<juce::String, juce::String> texts {
        { ids::drive, "How hard the tape is pushed: soft rounding of the peaks with a little even-harmonic grit." },
        { ids::warmth, "The glow of a record or a reel: fuller lows (head bump), body in the low mids, softer highs, a gentle "
                       "squeeze and mono lows. The part that makes it sound 'warm'." },
        { ids::wow, "Slow pitch wobble of a worn transport (about half a second per swing). A little = lo-fi, a lot = seasick." },
        { ids::flutter, "Fast, fine pitch shake (about 7 Hz): the grainy unsteadiness of cheap cassette decks." },
        { ids::hiss, "Tape noise under everything. It plays even in the gaps, as real tape does." },
        { ids::crackle, "Vinyl: clicks, pops and the soft surface noise of a played record. More = an older record." },
        { ids::age, "Takes the highs and the deep lows away: 0 is a fresh reel, 100 % an old cassette (about 3 kHz on top)." },
        { ids::output, "Level after the tape." },
    };
    const auto it = texts.find (id);
    return it != texts.end() ? it->second : juce::String();
}

void TapeModule::attach (juce::AudioProcessorValueTreeState& s)
{
    enable = param (s, ids::on);
    drive = param (s, ids::drive);
    warmth = param (s, ids::warmth);
    wow = param (s, ids::wow);
    flutter = param (s, ids::flutter);
    hiss = param (s, ids::hiss);
    crackle = param (s, ids::crackle);
    age = param (s, ids::age);
    output = param (s, ids::output);
}

void TapeModule::prepare (double sampleRate, int, int)
{
    rate = sampleRate;
    for (auto& l : line)
        l.assign ((size_t) (sampleRate * (2.0 * baseMs + 2.0) / 1000.0) + 4, 0.0f);
    lastAge = lastWarmth = -1.0f;
    crackleTone.set (Biquad::Type::bandPass, rate, 2800.0, 0.6);
    for (auto& f : monoSplit)
        f.set (Biquad::Type::lowPass, rate, 150.0, 0.707);
    reset();
}

void TapeModule::reset()
{
    for (auto& l : line)
        std::fill (l.begin(), l.end(), 0.0f);
    write = 0;
    wowPhase = flutterPhase = 0.0;
    drift = driftTarget = 0.0f;
    driftCounter = 0;
    hissState[0] = hissState[1] = 0.0f;
    envelope = crackleLevel = surface = 0.0f;
    for (int c = 0; c < 2; ++c)
        for (auto* f : { &lowCut[c], &highCut[c], &bump[c], &body[c], &soft[c], &monoSplit[c] })
            f->reset();
    crackleTone.reset();
}

namespace
{
    double ageTop (float age) { return 20000.0 * std::pow (0.15, (double) age); } // 20 kHz fresh, 3 kHz old
    double ageBottom (float age) { return 20.0 + 110.0 * age; }
} // namespace

void TapeModule::setFilters (float a, float w)
{
    lastAge = a;
    lastWarmth = w;
    for (int c = 0; c < 2; ++c)
    {
        highCut[c].set (Biquad::Type::lowPass, rate, std::min (ageTop (a), rate * 0.45), 0.707);
        lowCut[c].set (Biquad::Type::highPass, rate, ageBottom (a), 0.707);
        bump[c].set (Biquad::Type::peak, rate, 100.0, 0.9, 4.5 * w);
        body[c].set (Biquad::Type::peak, rate, 280.0, 0.8, 1.5 * w);
        soft[c].set (Biquad::Type::highShelf, rate, 7000.0, 0.7, -3.0 * w);
    }
}

float TapeModule::responseDb (float w, float a, double f, double sr)
{
    Biquad lc, hc, b, bo, so;
    hc.set (Biquad::Type::lowPass, sr, std::min (ageTop (a), sr * 0.45), 0.707);
    lc.set (Biquad::Type::highPass, sr, ageBottom (a), 0.707);
    b.set (Biquad::Type::peak, sr, 100.0, 0.9, 4.5 * w);
    bo.set (Biquad::Type::peak, sr, 280.0, 0.8, 1.5 * w);
    so.set (Biquad::Type::highShelf, sr, 7000.0, 0.7, -3.0 * w);
    return (float) (lc.magnitudeDb (f, sr) + hc.magnitudeDb (f, sr) + b.magnitudeDb (f, sr) + bo.magnitudeDb (f, sr) + so.magnitudeDb (f, sr));
}

void TapeModule::process (float* const* channels, int numChannels, int n)
{
    const float w = val (warmth);
    if (const float a = val (age); std::abs (a - lastAge) > 1.0e-4f || std::abs (w - lastWarmth) > 1.0e-4f)
        setFilters (a, w);
    const int chans = std::min (numChannels, 2);
    const int size = (int) line[0].size();
    // Warmth pushes the tape a little too: some rounding even at Drive 0.
    const float g = dbToGain (val (drive) + 3.0f * w);
    const float asym = 0.12f * w;
    const float out = dbToGain (val (output));
    const float wowDepth = val (wow), flutterDepth = val (flutter);
    const float hissLevel = val (hiss) > 0.001f ? dbToGain (-80.0f + 42.0f * val (hiss)) : 0.0f;
    const float ck = val (crackle);
    const double clickChance = ck > 0.001f ? (1.0 + 40.0 * ck * ck) / rate : 0.0;
    const float surfaceLevel = ck > 0.001f ? dbToGain (-74.0f + 22.0f * ck) : 0.0f;
    const double wowStep = 0.55 / rate, flutterStep = 7.1 / rate;
    const float base = baseMs * 0.001f * (float) rate;
    const float envAttack = timeCoeff (10.0f, rate), envRelease = timeCoeff (200.0f, rate);
    float squeezeMost = 0.0f, crackMost = 0.0f, wobbleNow = 0.0f;

    for (int i = 0; i < n; ++i)
    {
        // Wow: a slow sine plus a wandering drift; flutter: a fast sine.
        if (--driftCounter <= 0)
        {
            driftTarget = nextNoise();
            driftCounter = (int) (rate * 0.7);
        }
        drift += 0.00002f * (driftTarget - drift);
        const float wowNow = 0.7f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * wowPhase) + 0.3f * drift;
        const float flutterNow = (float) std::sin (2.0 * juce::MathConstants<double>::pi * flutterPhase);
        wowPhase += wowStep;
        flutterPhase += flutterStep;
        if (wowPhase >= 1.0)
            wowPhase -= 1.0;
        if (flutterPhase >= 1.0)
            flutterPhase -= 1.0;
        wobbleNow = wowDepth * wowNow + 0.3f * flutterDepth * flutterNow;
        const float delay = base + (wowMs * wowDepth * wowNow + flutterMs * flutterDepth * flutterNow) * 0.001f * (float) rate;

        // The squeeze: a slow, gentle compression of the loud parts, up to 3 dB with full Warmth.
        float level = 0.0f;
        for (int c = 0; c < chans; ++c)
            level = std::max (level, std::abs (channels[c][i]));
        envelope = level > envelope ? level + envAttack * (envelope - level) : level + envRelease * (envelope - level);
        const float over = gainToDb (std::max (envelope, 1.0e-6f)) + 24.0f;
        const float squeeze = w > 0.0f && over > 0.0f ? -std::min (3.0f * w, over * 0.25f * w) : 0.0f;
        squeezeMost = std::min (squeezeMost, squeeze);
        const float squeezeGain = dbToGain (squeeze);

        // Vinyl: random clicks (a short burst of filtered noise) on top of a soft surface noise.
        float vinyl = 0.0f;
        if (clickChance > 0.0)
        {
            if ((double) (nextNoise() * 0.5f + 0.5f) < clickChance)
            {
                crackleLevel = (0.02f + 0.16f * (0.5f + 0.5f * nextNoise())) * (0.3f + 0.7f * ck); // about -35..-15 dB, as a played record
                crackleDecay = std::exp (-1.0f / (float) (rate * (0.0005 + 0.002 * (0.5 + 0.5 * nextNoise()))));
            }
            surface += 0.05f * (nextNoise() - surface);
            vinyl = crackleTone.processSample (crackleLevel * nextNoise()) + surfaceLevel * surface * 6.0f;
            crackleLevel *= crackleDecay;
            crackMost = std::max (crackMost, crackleLevel);
        }

        float pos = (float) write - delay;
        while (pos < 0.0f)
            pos += (float) size;
        if (pos >= (float) size) // a hair below zero plus size can round up to size
            pos -= (float) size;
        const int i0 = (int) pos;
        const float frac = pos - (float) i0;
        const int i1 = (i0 + 1) % size;

        float ys[2] {};
        for (int c = 0; c < chans; ++c)
        {
            // Soft tape saturation, a little asymmetric (even harmonics), normalised so quiet sounds keep their level.
            const float x = channels[c][i] * squeezeGain;
            const float xs = x + asym * x * x;
            line[c][(size_t) write] = g > 1.0001f ? std::tanh (g * xs) / g : xs;
            float y = line[c][(size_t) i0] + frac * (line[c][(size_t) i1] - line[c][(size_t) i0]);
            if (hissLevel > 0.0f)
            {
                hissState[c] = nextNoise() - 0.6f * hissState[c]; // tilted towards the highs, like tape hiss
                y += hissLevel * hissState[c];
            }
            y += vinyl;
            y = soft[c].processSample (body[c].processSample (bump[c].processSample (y)));
            ys[c] = highCut[c].processSample (lowCut[c].processSample (y)); // the deep lows go too: removes the DC of the asymmetry
        }
        // Mono lows, as cut into a record: below about 150 Hz both sides move towards their sum.
        if (chans == 2 && w > 0.0f)
        {
            const float lowL = monoSplit[0].processSample (ys[0]), lowR = monoSplit[1].processSample (ys[1]);
            const float mono = 0.5f * (lowL + lowR);
            ys[0] += w * (mono - lowL);
            ys[1] += w * (mono - lowR);
        }
        for (int c = 0; c < chans; ++c)
            channels[c][i] = ys[c] * out;
        write = (write + 1) % size;
    }
    wobbleShown.store (wobbleNow, std::memory_order_relaxed);
    squeezeDb.store (squeezeMost, std::memory_order_relaxed);
    crackleShown.store (std::max (crackMost, crackleShown.load (std::memory_order_relaxed) * 0.8f), std::memory_order_relaxed);
    reelAngle.store (reelAngle.load (std::memory_order_relaxed) + 2.0 * juce::MathConstants<double>::pi * 0.4 * n / rate * (1.0 + 0.15 * wobbleNow),
                     std::memory_order_relaxed);
}

namespace
{
    // Left: the two reels turning (they speed up and slow down with the wobble), the tape between them and what
    // the tape does right now (squeeze, crackle). Right: the tone it gives - the warm low bump and the aged top -
    // and under it the pitch wobble over the last seconds.
    class TapePicture : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
    {
    public:
        TapePicture (TapeModule& m, juce::AudioProcessorValueTreeState& s, juce::Colour c) : module (m), state (s), colour (c)
        {
            setTooltip ("Left: the reels, turning unevenly with Wow and Flutter; the squeeze Warmth adds and the vinyl crackle, live. "
                        "Right: the tone of the tape - the warm bump in the lows, the softer top with Age - and the pitch wobble over time.");
            wobble.fill (0.0f);
            startTimerHz (30);
        }

        void paint (juce::Graphics& g) override
        {
            auto v = [this] (const char* id) { return state.getRawParameterValue (id)->load(); };
            const float w = v (TapeModule::ids::warmth), a = v (TapeModule::ids::age);
            const bool isOn = v (TapeModule::ids::on) > 0.5f;
            auto r = getLocalBounds().toFloat();
            auto left = r.removeFromLeft (r.getWidth() * 0.42f);
            r.removeFromLeft (12.0f);
            for (auto box : { left, r })
            {
                g.setColour (palette::background);
                g.fillRoundedRectangle (box, 8.0f);
            }

            // Reels.
            auto deck = left.reduced (18.0f, 16.0f);
            const float radius = std::min (deck.getWidth() * 0.2f, deck.getHeight() * 0.34f);
            const juce::Point<float> c1 (deck.getX() + deck.getWidth() * 0.27f, deck.getY() + radius + 8.0f),
                c2 (deck.getX() + deck.getWidth() * 0.73f, deck.getY() + radius + 8.0f);
            const float angle = (float) module.reelAngle.load();
            const auto tape = colour.interpolatedWith (juce::Colour (0xff5a3a20), 0.5f);
            juce::Path band;
            band.startNewSubPath (c1.x, c1.y + radius * 0.9f);
            band.lineTo (c2.x, c2.y + radius * 0.6f);
            g.setColour (tape.withAlpha (isOn ? 0.9f : 0.3f));
            g.strokePath (band, juce::PathStrokeType (3.0f));
            for (auto [centre, wound] : { std::pair { c1, 0.9f }, std::pair { c2, 0.6f } })
            {
                g.setColour (tape.withAlpha (isOn ? 0.85f : 0.3f));
                g.fillEllipse (juce::Rectangle<float> (radius * 2.0f * wound, radius * 2.0f * wound).withCentre (centre));
                g.setColour (palette::panelRaised);
                g.drawEllipse (juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (centre), 2.0f);
                g.fillEllipse (juce::Rectangle<float> (radius * 0.5f, radius * 0.5f).withCentre (centre));
                for (int k = 0; k < 3; ++k)
                {
                    const float t = angle + (float) k * juce::MathConstants<float>::twoPi / 3.0f;
                    g.setColour (palette::text.withAlpha (isOn ? 0.8f : 0.3f));
                    g.drawLine (centre.x + std::cos (t) * radius * 0.15f, centre.y + std::sin (t) * radius * 0.15f,
                                centre.x + std::cos (t) * radius * 0.45f, centre.y + std::sin (t) * radius * 0.45f, 2.0f);
                }
            }
            // Warmth glow under the reels, squeeze and crackle readouts.
            auto info = deck.withTrimmedTop (radius * 2.0f + 20.0f);
            g.setColour (juce::Colour (0xffffa040).withAlpha ((isOn ? 0.15f : 0.05f) + 0.35f * w * (isOn ? 1.0f : 0.2f)));
            g.fillRoundedRectangle (info.removeFromTop (6.0f).withTrimmedRight (info.getWidth() * (1.0f - std::max (0.05f, w))), 3.0f);
            info.removeFromTop (8.0f);
            g.setColour (palette::textDim);
            g.setFont (DieslLookAndFeel::font (11.5f, true));
            g.drawText ("WARMTH " + juce::String (juce::roundToInt (w * 100.0f)) + " %   SQUEEZE " + juce::String (module.squeezeDb.load(), 1) + " dB",
                        info.removeFromTop (16.0f), juce::Justification::left);
            const float crack = module.crackleShown.load();
            g.setColour (crack > 0.02f ? palette::text : palette::textDim);
            g.drawText (crack > 0.02f ? "CRACKLE  *" : "CRACKLE", info.removeFromTop (16.0f), juce::Justification::left);

            // Tone curve 20 Hz - 20 kHz, +-12 dB, with the pitch wobble underneath.
            auto plot = r.reduced (14.0f, 12.0f);
            g.setColour (palette::textDim);
            g.setFont (DieslLookAndFeel::font (11.5f, true));
            g.drawText ("THE TAPE'S TONE", plot.removeFromTop (16.0f), juce::Justification::left);
            auto wob = plot.removeFromBottom (plot.getHeight() * 0.3f);
            plot.removeFromBottom (8.0f);
            auto fx = [&] (double f) { return plot.getX() + plot.getWidth() * (float) (std::log (f / 20.0) / std::log (1000.0)); };
            auto fy = [&] (float db) { return plot.getCentreY() - juce::jlimit (-12.0f, 12.0f, db) / 12.0f * plot.getHeight() * 0.5f; };
            g.setFont (DieslLookAndFeel::font (10.5f));
            for (double f : { 100.0, 1000.0, 10000.0 })
            {
                g.setColour (palette::outline.withAlpha (0.6f));
                g.drawVerticalLine ((int) fx (f), plot.getY(), plot.getBottom());
                g.setColour (palette::textDim.withAlpha (0.7f));
                g.drawText (f < 1000.0 ? "100 Hz" : (f < 5000.0 ? "1 kHz" : "10 kHz"), juce::Rectangle<float> (fx (f) + 3.0f, plot.getBottom() - 12.0f, 50.0f, 11.0f),
                            juce::Justification::left);
            }
            g.setColour (palette::outline);
            g.drawHorizontalLine ((int) fy (0.0f), plot.getX(), plot.getRight());
            juce::Path curve, fill;
            fill.startNewSubPath (plot.getX(), fy (0.0f));
            for (int i = 0; i <= 120; ++i)
            {
                const double f = 20.0 * std::pow (1000.0, i / 120.0);
                const juce::Point<float> p (fx (f), fy (TapeModule::responseDb (w, a, f)));
                i == 0 ? curve.startNewSubPath (p) : curve.lineTo (p);
                fill.lineTo (p);
            }
            fill.lineTo (plot.getRight(), fy (0.0f));
            fill.closeSubPath();
            g.setColour (colour.withAlpha (isOn ? 0.25f : 0.08f));
            g.fillPath (fill);
            g.setColour (colour.withAlpha (isOn ? 1.0f : 0.4f));
            g.strokePath (curve, juce::PathStrokeType (2.0f));

            g.setColour (palette::outline.withAlpha (0.6f));
            g.drawHorizontalLine ((int) wob.getCentreY(), wob.getX(), wob.getRight());
            juce::Path pitch;
            for (int i = 0; i < history; ++i)
            {
                const float value = wobble[(size_t) ((pos + i) % history)];
                const juce::Point<float> p (wob.getX() + wob.getWidth() * (float) i / (float) (history - 1),
                                            wob.getCentreY() - juce::jlimit (-1.0f, 1.0f, value) * wob.getHeight() * 0.45f);
                i == 0 ? pitch.startNewSubPath (p) : pitch.lineTo (p);
            }
            g.setColour (palette::text.withAlpha (isOn ? 0.8f : 0.3f));
            g.strokePath (pitch, juce::PathStrokeType (1.4f));
            g.setColour (palette::textDim);
            g.drawText ("PITCH WOBBLE", wob, juce::Justification::topLeft);
        }

    private:
        static constexpr int history = 150;
        void timerCallback() override
        {
            wobble[(size_t) pos] = module.wobbleShown.load();
            pos = (pos + 1) % history;
            repaint();
        }
        TapeModule& module;
        juce::AudioProcessorValueTreeState& state;
        juce::Colour colour;
        std::array<float, history> wobble {};
        int pos = 0;
    };
} // namespace

std::unique_ptr<juce::Component> TapeModule::createPage (juce::AudioProcessorValueTreeState& state)
{
    auto page = std::make_unique<ModulePage> (state, *this);
    page->addPicture (std::make_unique<TapePicture> (*this, state, juce::Colour (info.colour)), 200);
    page->addKnob (ids::drive, "Drive");
    page->addKnob (ids::warmth, "Warmth");
    page->addKnob (ids::wow, "Wow");
    page->addKnob (ids::flutter, "Flutter");
    page->addKnob (ids::hiss, "Hiss");
    page->addKnob (ids::crackle, "Crackle");
    page->addKnob (ids::age, "Age");
    page->addKnob (ids::output, "Output");
    return page;
}

std::vector<FactoryBlockPreset> TapeModule::getFactoryPresets() const
{
    using V = std::vector<std::pair<const char*, float>>;
    auto preset = [] (float drive, float warm, float wowA, float flut, float hissA, float crack, float ageA) {
        return V { { ids::drive, drive }, { ids::warmth, warm }, { ids::wow, wowA }, { ids::flutter, flut },
                   { ids::hiss, hissA }, { ids::crackle, crack }, { ids::age, ageA } };
    };
    return {
        { "Studio reel", preset (3, 0.45f, 0.03f, 0.03f, 0, 0, 0.05f), "Mix", "warmth and glue, clean" },
        { "Vinyl warmth", preset (2, 0.85f, 0.08f, 0.02f, 0, 0.15f, 0.25f), "Mix", "the glow of a record" },
        { "Old record", preset (4, 0.8f, 0.25f, 0.05f, 0, 0.6f, 0.65f), "Lo-fi", "dusty, crackling, distant" },
        { "Worn cassette", preset (6, 0.5f, 0.5f, 0.4f, 0.3f, 0, 0.6f), "Lo-fi", "old demo, memories" },
        { "Lo-fi beat", preset (5, 0.7f, 0.3f, 0.2f, 0.15f, 0.25f, 0.45f), "Lo-fi", "chill beats, keys" },
        { "VHS warble", preset (4, 0.4f, 0.9f, 0.3f, 0.25f, 0, 0.5f), "Lo-fi", "80s video, dreamy pads" },
        { "Old radio", preset (8, 0.3f, 0.15f, 0.3f, 0.35f, 0.2f, 0.9f), "FX", "intros, a distant song" },
    };
}

} // namespace diesl
