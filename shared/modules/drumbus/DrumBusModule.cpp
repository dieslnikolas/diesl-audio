#include "DrumBusModule.h"

#include "shared/core/DspMath.h"
#include "shared/ui/ModulePage.h"

#include <cmath>
#include <map>

namespace diesl
{

const ModuleInfo DrumBusModule::info {
    "Drum Bus", "DRUMS", "Diesl Drum Bus",
    "Punch for any drums: transient shaper, parallel smash, low end, tape and a clipper. Turn Punch, or pick a preset.",
    ids::on, 0xffe8743b
};

void DrumBusModule::addParameters (juce::AudioProcessorValueTreeState::ParameterLayout& layout) const
{
    using namespace params;
    auto bipolar = [] (float v, int) { return (v > 0.005f ? "+" : "") + juce::String (juce::roundToInt (v * 100.0f)) + " %"; };
    addBool (layout, ids::on, "Drum Bus On", true);
    addFloat (layout, ids::punch, "Drum Bus Punch", Range (0.0f, 1.0f), 0.0f, formatPercent);
    addFloat (layout, ids::attack, "Drum Bus Attack", Range (-1.0f, 1.0f), 0.2f, bipolar);
    addFloat (layout, ids::sustain, "Drum Bus Sustain", Range (-1.0f, 1.0f), 0.0f, bipolar);
    addFloat (layout, ids::smash, "Drum Bus Smash", Range (0.0f, 1.0f), 0.5f, formatPercent);
    addFloat (layout, ids::mix, "Drum Bus Mix", Range (0.0f, 1.0f), 0.3f, formatPercent);
    addFloat (layout, ids::low, "Drum Bus Low", Range (0.0f, 9.0f, 0.1f), 2.0f, formatDb);
    addFloat (layout, ids::sub, "Drum Bus Sub", Range (0.0f, 1.0f), 0.0f, formatPercent);
    addFloat (layout, ids::warmth, "Drum Bus Warmth", Range (0.0f, 1.0f), 0.3f, formatPercent);
    addFloat (layout, ids::drive, "Drum Bus Drive", Range (0.0f, 18.0f, 0.1f), 2.0f, formatDb);
    addFloat (layout, ids::clip, "Drum Bus Clip", Range (0.0f, 12.0f, 0.1f), 2.0f, formatDb);
    addFloat (layout, ids::output, "Drum Bus Output", Range (-12.0f, 12.0f, 0.1f), 0.0f, formatDb);
}

juce::String DrumBusModule::help (const juce::String& id)
{
    static const std::map<juce::String, juce::String> texts {
        { ids::punch, "One knob for more punch: more attack, more parallel smash, more low end and a little more drive, "
                      "on top of the other knobs." },
        { ids::attack, "The start of every hit, louder (+) or softer (-). It follows the shape of the hit, not its level, so "
                       "ghost notes and accents get the same." },
        { ids::sustain, "What rings after the hit: more room and ring (+) or tighter, drier drums (-)." },
        { ids::smash, "How hard the parallel compressor squashes (a fast FET, as the Drums parallel smash preset). Mix sets "
                      "how much of it you hear." },
        { ids::mix, "The smashed drums under the untouched ones: 0 off, 30-50 % the New York trick, 100 % only smash." },
        { ids::low, "Weight on the kick (around 60 Hz) with a little less box (250 Hz); the rumble under 30 Hz goes." },
        { ids::sub, "Harmonics of the deepest lows, so the kick reads on small speakers and earbuds too." },
        { ids::warmth, "Tape warmth, the same as Diesl Tape's: fuller lows, body, softer highs and a little even grit." },
        { ids::drive, "How hard the tape is pushed: rounder, denser peaks." },
        { ids::clip, "Shaves the peaks above this many dB under full scale, softly. Louder drums without a limiter; 0 is off." },
        { ids::output, "Level after the bus." },
    };
    const auto it = texts.find (id);
    return it != texts.end() ? it->second : juce::String();
}

void DrumBusModule::attach (juce::AudioProcessorValueTreeState& s)
{
    enable = param (s, ids::on);
    punch = param (s, ids::punch);
    attack = param (s, ids::attack);
    sustain = param (s, ids::sustain);
    smash = param (s, ids::smash);
    mix = param (s, ids::mix);
    low = param (s, ids::low);
    sub = param (s, ids::sub);
    warmth = param (s, ids::warmth);
    drive = param (s, ids::drive);
    clip = param (s, ids::clip);
    output = param (s, ids::output);
}

void DrumBusModule::prepare (double sampleRate, int maxBlock, int)
{
    rate = sampleRate;
    blockSize = maxBlock;
    dry.assign ((size_t) (2 * maxBlock), 0.0f);
    smasher.prepare (sampleRate);
    smasher.setType (Compressor::Type::fet);
    cAttackFastA = timeCoeff (1.0f, rate);
    cAttackSlowA = timeCoeff (20.0f, rate);
    cAttackRel = timeCoeff (120.0f, rate);
    cSustainA = timeCoeff (1.0f, rate);
    cSustainFastR = timeCoeff (30.0f, rate);
    cSustainSlowR = timeCoeff (300.0f, rate);
    cGain = timeCoeff (0.5f, rate);
    for (int c = 0; c < 2; ++c)
    {
        tighten[c].set (Biquad::Type::highPass, rate, 30.0, 0.707);
        subBand[c].set (Biquad::Type::lowPass, rate, 90.0, 0.707);
        subClean[c].set (Biquad::Type::bandPass, rate, 160.0, 0.7);
    }
    lastLow = -100.0f;
    lastWarmth = -1.0f;
    reset();
}

void DrumBusModule::reset()
{
    smasher.reset();
    attackFast = attackSlow = sustainFast = sustainSlow = gainSmooth = 0.0f;
    for (int c = 0; c < 2; ++c)
    {
        for (auto* f : { &tighten[c], &kick[c], &box[c], &subBand[c], &subClean[c] })
            f->reset();
        tone[c].reset();
    }
    levelMost = -100.0f;
    gainMost = 0.0f;
    shownCounter = 0;
}

void DrumBusModule::setFilters (float lowDb)
{
    lastLow = lowDb;
    for (int c = 0; c < 2; ++c)
    {
        kick[c].set (Biquad::Type::peak, rate, 60.0, 1.0, lowDb);
        box[c].set (Biquad::Type::peak, rate, 250.0, 1.2, -0.4 * lowDb);
    }
}

void DrumBusModule::process (float* const* channels, int numChannels, int n)
{
    const int chans = std::min (numChannels, 2);
    if (n > blockSize && blockSize > 0) // more than prepared: in prepared-size pieces (the smash keeps a dry copy)
    {
        for (int start = 0; start < n; start += blockSize)
        {
            float* piece[2] { channels[0] + start, chans > 1 ? channels[1] + start : nullptr };
            process (piece, chans, std::min (blockSize, n - start));
        }
        return;
    }
    const float pu = val (punch);
    const float att = juce::jlimit (-1.0f, 1.0f, val (attack) + 0.5f * pu), sus = val (sustain);
    const float wet = juce::jlimit (0.0f, 1.0f, val (mix) + 0.35f * pu);
    if (const float l = val (low) + 3.0f * pu; std::abs (l - lastLow) > 1.0e-3f)
        setFilters (l);
    const float w = val (warmth);
    if (std::abs (w - lastWarmth) > 1.0e-4f)
    {
        lastWarmth = w;
        for (auto& t : tone)
            t.set (rate, w);
    }
    const float subAmount = 0.3f * val (sub);
    const float tapeGain = dbToGain (val (drive) + 3.0f * pu + tapeWarmthDriveDb (w)), asym = tapeWarmthAsym (w);
    const float clipDbNow = val (clip);
    const float ceiling = dbToGain (-clipDbNow);
    const bool clipping = clipDbNow > 0.05f;
    const float out = dbToGain (val (output));
    const int shownEvery = std::max (1, (int) (rate * 0.006));

    // 1. Transient shaper, then the low end. Both envelope pairs read the linked level; their difference in dB is
    // the shape of the hit. A small dead zone keeps the ripple of a low steady tone from wobbling the gain.
    for (int i = 0; i < n; ++i)
    {
        float level = 0.0f;
        for (int c = 0; c < chans; ++c)
            level = std::max (level, std::abs (channels[c][i]));
        attackFast = level + (level > attackFast ? cAttackFastA : cAttackRel) * (attackFast - level);
        attackSlow = level + (level > attackSlow ? cAttackSlowA : cAttackRel) * (attackSlow - level);
        sustainFast = level + (level > sustainFast ? cSustainA : cSustainFastR) * (sustainFast - level);
        sustainSlow = level + (level > sustainSlow ? cSustainA : cSustainSlowR) * (sustainSlow - level);
        // Ratios, no floor, so the level drops out; only a tail under -80 dB is not a decay any more (it is silence).
        constexpr float tiny = 1.0e-9f, silence = 1.0e-4f;
        const float onsetRaw = attackSlow > tiny ? gainToDb (attackFast / attackSlow) : (attackFast > tiny ? 24.0f : 0.0f);
        const float decayRaw = sustainSlow > silence ? gainToDb (sustainSlow / std::max (sustainFast, tiny)) : 0.0f;
        const float onset = std::max (0.0f, onsetRaw - 1.0f), decay = std::max (0.0f, decayRaw - 2.5f);
        const float target = juce::jlimit (-shaperRangeDb, shaperRangeDb,
                                           att * 0.5f * std::min (onset, 24.0f) + sus * std::min (decay, 24.0f));
        gainSmooth = target + cGain * (gainSmooth - target);
        const float g = dbToGain (gainSmooth);

        levelMost = std::max (levelMost, gainToDb (level));
        if (std::abs (gainSmooth) > std::abs (gainMost))
            gainMost = gainSmooth;
        if (++shownCounter >= shownEvery)
        {
            const int p = shownPos.load (std::memory_order_relaxed);
            gainShown[(size_t) p].store (gainMost, std::memory_order_relaxed);
            levelShown[(size_t) p].store (levelMost, std::memory_order_relaxed);
            shownPos.store ((p + 1) % history, std::memory_order_relaxed);
            shownCounter = 0;
            levelMost = -100.0f;
            gainMost = 0.0f;
        }

        for (int c = 0; c < chans; ++c)
        {
            float x = channels[c][i] * g;
            x = box[c].processSample (kick[c].processSample (x));
            if (subAmount > 0.0f)
                x += subAmount * subClean[c].processSample (std::tanh (4.0f * subBand[c].processSample (x)));
            channels[c][i] = x;
        }
    }

    // 2. Parallel smash: the Comp's FET, mixed under the untouched drums.
    float smashNow = 0.0f;
    if (wet > 0.0f)
    {
        const float s = val (smash);
        const float threshold = -10.0f - 26.0f * s;
        smasher.setParameters (threshold, 4.0f + 6.0f * s, 10.0f, 60.0f, 0.35f * -threshold);
        for (int c = 0; c < chans; ++c)
            std::copy (channels[c], channels[c] + n, dry.data() + (size_t) (c * blockSize));
        smasher.process (channels, chans, n);
        smashNow = smasher.reduction.load (std::memory_order_relaxed);
        for (int c = 0; c < chans; ++c)
        {
            const float* d = dry.data() + (size_t) (c * blockSize);
            for (int i = 0; i < n; ++i)
                channels[c][i] = d[i] + wet * (channels[c][i] - d[i]);
        }
    }

    // 3. Tape (Warmth and Drive), the tightening high-pass (it also takes the tape's DC), the clipper, the output.
    float clipMost = 0.0f;
    for (int c = 0; c < chans; ++c)
        for (int i = 0; i < n; ++i)
        {
            float x = tone[c].processSample (tapeSaturate (channels[c][i], tapeGain, asym));
            x = tighten[c].processSample (x);
            if (clipping)
            {
                const float y = clipSample (x, ceiling);
                if (std::abs (x) > 1.0e-6f)
                    clipMost = std::min (clipMost, gainToDb (std::abs (y) / std::abs (x)));
                x = y;
            }
            channels[c][i] = x * out;
        }
    smashDb.store (smashNow, std::memory_order_relaxed);
    clipDb.store (std::min (clipMost, clipDb.load (std::memory_order_relaxed) * 0.9f), std::memory_order_relaxed);
}

namespace
{
    // Left: the drums' level over the last second (dim) and what the shaper does to it right now (the coloured
    // line: up on the hits with Attack, up or down in the tails with Sustain). Right: how hard the smash squashes
    // and how much the clipper shaves, live.
    class DrumBusPicture : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
    {
    public:
        DrumBusPicture (DrumBusModule& m, juce::AudioProcessorValueTreeState& s, juce::Colour c) : module (m), state (s), colour (c)
        {
            setTooltip ("Left: the drums' level (grey) and the transient shaper's gain (colour), over the last second. "
                        "Right: the parallel smash's squeeze and the clipper's shave, live.");
            startTimerHz (30);
        }

        void paint (juce::Graphics& g) override
        {
            auto v = [this] (const char* id) { return state.getRawParameterValue (id)->load(); };
            const bool isOn = v (DrumBusModule::ids::on) > 0.5f;
            auto r = getLocalBounds().toFloat();
            auto right = r.removeFromRight (r.getWidth() * 0.26f);
            r.removeFromRight (12.0f);
            for (auto box : { r, right })
            {
                g.setColour (palette::background);
                g.fillRoundedRectangle (box, 8.0f);
            }

            auto plot = r.reduced (14.0f, 12.0f);
            g.setColour (palette::textDim);
            g.setFont (DieslLookAndFeel::font (11.5f, true));
            g.drawText ("THE HITS AND THE SHAPER", plot.removeFromTop (16.0f), juce::Justification::left);
            g.setFont (DieslLookAndFeel::font (10.5f));
            auto levelY = [&] (float db) { return plot.getBottom() - juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f) * plot.getHeight(); };
            auto gainY = [&] (float db) { return plot.getCentreY() - juce::jlimit (-1.0f, 1.0f, db / DrumBusModule::shaperRangeDb) * plot.getHeight() * 0.45f; };
            for (float db : { -6.0f, 0.0f, 6.0f })
            {
                g.setColour (palette::outline.withAlpha (db == 0.0f ? 1.0f : 0.5f));
                g.drawHorizontalLine ((int) gainY (db), plot.getX(), plot.getRight());
                g.setColour (palette::textDim.withAlpha (0.7f));
                g.drawText ((db > 0.0f ? "+" : "") + juce::String ((int) db) + " dB", juce::Rectangle<float> (plot.getRight() - 44.0f, gainY (db) - 12.0f, 44.0f, 11.0f),
                            juce::Justification::right);
            }
            const int start = module.shownPos.load();
            const int count = DrumBusModule::history;
            auto xAt = [&] (int i) { return plot.getX() + plot.getWidth() * (float) i / (float) (count - 1); };
            juce::Path levelFill, gainLine;
            levelFill.startNewSubPath (plot.getX(), plot.getBottom());
            for (int i = 0; i < count; ++i)
            {
                const auto k = (size_t) ((start + i) % count);
                levelFill.lineTo (xAt (i), levelY (module.levelShown[k].load()));
                const juce::Point<float> p (xAt (i), gainY (module.gainShown[k].load()));
                i == 0 ? gainLine.startNewSubPath (p) : gainLine.lineTo (p);
            }
            levelFill.lineTo (plot.getRight(), plot.getBottom());
            levelFill.closeSubPath();
            g.setColour (palette::textDim.withAlpha (isOn ? 0.25f : 0.1f));
            g.fillPath (levelFill);
            g.setColour (colour.withAlpha (isOn ? 1.0f : 0.4f));
            g.strokePath (gainLine, juce::PathStrokeType (2.0f));

            // Meters: smash and clip reduction, 0..-24 / 0..-12 dB, growing down.
            auto meters = right.reduced (14.0f, 12.0f);
            g.setColour (palette::textDim);
            g.setFont (DieslLookAndFeel::font (11.5f, true));
            g.drawText ("PUNCH " + juce::String (juce::roundToInt (v (DrumBusModule::ids::punch) * 100.0f)) + " %", meters.removeFromTop (16.0f),
                        juce::Justification::left);
            meters.removeFromTop (8.0f);
            const float smashNow = module.smashDb.load(), clipNow = module.clipDb.load();
            const float mixNow = juce::jlimit (0.0f, 1.0f, v (DrumBusModule::ids::mix) + 0.35f * v (DrumBusModule::ids::punch));
            const float half = (meters.getWidth() - 12.0f) * 0.5f;
            struct Meter { const char* label; float db, range, alpha; };
            for (auto [label, db, range, alpha] : { Meter { "SMASH", smashNow, 24.0f, 0.4f + 0.6f * mixNow },
                                                    Meter { "CLIP", clipNow, 12.0f, 1.0f } })
            {
                auto col = meters.removeFromLeft (half);
                meters.removeFromLeft (12.0f);
                auto text = col.removeFromBottom (30.0f);
                g.setColour (palette::panelRaised);
                g.fillRoundedRectangle (col, 4.0f);
                const float amount = juce::jlimit (0.0f, 1.0f, -db / range);
                g.setColour (colour.withAlpha ((isOn ? 0.9f : 0.3f) * alpha));
                g.fillRoundedRectangle (col.withHeight (col.getHeight() * amount), 4.0f);
                g.setColour (palette::textDim);
                g.setFont (DieslLookAndFeel::font (10.5f, true));
                g.drawText (label, text.removeFromTop (15.0f), juce::Justification::centred);
                g.setColour (palette::text);
                g.drawText (juce::String (db, 1) + " dB", text, juce::Justification::centred);
            }
        }

    private:
        void timerCallback() override { repaint(); }
        DrumBusModule& module;
        juce::AudioProcessorValueTreeState& state;
        juce::Colour colour;
    };
} // namespace

std::unique_ptr<juce::Component> DrumBusModule::createPage (juce::AudioProcessorValueTreeState& state)
{
    auto page = std::make_unique<ModulePage> (state, *this);
    page->addPicture (std::make_unique<DrumBusPicture> (*this, state, juce::Colour (info.colour)), 200);
    page->addKnob (ids::punch, "Punch");
    page->addKnob (ids::attack, "Attack");
    page->addKnob (ids::sustain, "Sustain");
    page->addKnob (ids::smash, "Smash");
    page->addKnob (ids::mix, "Mix");
    page->addKnob (ids::low, "Low");
    page->addKnob (ids::sub, "Sub");
    page->addKnob (ids::warmth, "Warmth");
    page->addKnob (ids::drive, "Drive");
    page->addKnob (ids::clip, "Clip");
    page->addKnob (ids::output, "Output");
    return page;
}

std::vector<FactoryBlockPreset> DrumBusModule::getFactoryPresets() const
{
    using V = std::vector<std::pair<const char*, float>>;
    auto preset = [] (float pu, float att, float sus, float sm, float mx, float lo, float sb, float warm, float drv, float cl) {
        return V { { ids::punch, pu }, { ids::attack, att }, { ids::sustain, sus }, { ids::smash, sm }, { ids::mix, mx },
                   { ids::low, lo }, { ids::sub, sb }, { ids::warmth, warm }, { ids::drive, drv }, { ids::clip, cl } };
    };
    return {
        { "Punk room smash", preset (0.5f, 0.3f, 0.4f, 0.8f, 0.5f, 2.0f, 0.0f, 0.3f, 6.0f, 3.0f), "Drums", "loud room, smashed, raw" },
        { "Indie tight", preset (0.3f, 0.4f, -0.4f, 0.4f, 0.25f, 2.5f, 0.1f, 0.2f, 2.0f, 2.0f), "Drums", "dry, tight, upfront" },
        { "Lo-fi squash", preset (0.2f, -0.3f, 0.6f, 1.0f, 0.7f, 1.0f, 0.0f, 0.9f, 8.0f, 6.0f), "Drums", "squashed, dusty, warm" },
        { "Synthwave 80s bus", preset (0.4f, 0.5f, -0.2f, 0.5f, 0.35f, 3.0f, 0.3f, 0.3f, 3.0f, 4.0f), "Drums", "drum machines, big and clipped" },
        { "Ambient soft", preset (0.0f, -0.4f, 0.3f, 0.3f, 0.2f, 1.0f, 0.0f, 0.6f, 0.0f, 0.0f), "Drums", "soft hits, long tails" },
    };
}

} // namespace diesl
