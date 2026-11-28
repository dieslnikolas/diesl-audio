#include "VocoderModule.h"

#include "shared/ui/ModulePage.h"

#include <map>
#include <numbers>

namespace diesl
{

const ModuleInfo VocoderModule::info {
    "Vocoder", "VOCODER", "Diesl Vocoder",
    "Robot voices: the words of your voice played by a synth. Built-in carriers follow your pitch, or play a synth on the sidechain.",
    ids::on, 0xff7be0ff
};

const juce::StringArray& VocoderModule::carrierNames()
{
    static const juce::StringArray names { "Robot (follows you)", "Chord (power chord)", "Whisper (noise)", "Sidechain synth" };
    return names;
}

const juce::StringArray& VocoderModule::bandChoices()
{
    static const juce::StringArray names { "12 bands", "16 bands", "24 bands", "32 bands" };
    return names;
}

void VocoderModule::addParameters (juce::AudioProcessorValueTreeState::ParameterLayout& layout) const
{
    using namespace params;
    addBool (layout, ids::on, "Vocoder On", false);
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ids::carrier, 1 }, "Vocoder Carrier", carrierNames(), 0));
    addFloat (layout, ids::octave, "Vocoder Octave", Range (-2.0f, 2.0f, 1.0f), 0.0f,
              [] (float v, int) { const int o = juce::roundToInt (v); return o == 0 ? juce::String ("as sung") : (o > 0 ? "+" : "") + juce::String (o) + " oct"; });
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ids::bands, 1 }, "Vocoder Bands", bandChoices(), 1));
    addFloat (layout, ids::response, "Vocoder Response", skewed (5.0f, 300.0f, 40.0f), 40.0f, formatMs);
    addFloat (layout, ids::formant, "Vocoder Formant", Range (-12.0f, 12.0f, 0.1f), 0.0f,
              [] (float v, int) { return std::abs (v) < 0.05f ? juce::String ("natural") : (v > 0 ? "+" : "") + juce::String (v, 1) + " st"; });
    addFloat (layout, ids::sibilance, "Vocoder Sibilance", Range (0.0f, 1.0f), 0.5f, formatPercent);
    addFloat (layout, ids::mix, "Vocoder Mix", Range (0.0f, 1.0f), 1.0f, formatPercent);
}

juce::String VocoderModule::help (const juce::String& id)
{
    static const std::map<juce::String, juce::String> texts {
        { ids::carrier, "What plays your words. Robot: a buzzy synth on the note you sing. Chord: a power chord on it. "
                        "Whisper: noise, a ghostly voice. Sidechain synth: any synth routed to the plugin's channels 3/4 "
                        "(in Reaper: select the vocal track, Side > Vocode with a synth - it makes the synth track and the routing)." },
        { ids::octave, "Moves the built-in carrier up or down by octaves." },
        { ids::bands, "How finely the voice is split. Fewer bands: the classic robot; more: clearer words." },
        { ids::response, "How fast the bands follow the voice. Short is crisp and talky, long is smooth and pad-like." },
        { ids::formant, "Moves the carrier's bands: up for a smaller, brighter voice, down for a bigger, darker one." },
        { ids::sibilance, "Lets the S, T and breath sounds of your real voice through, so the words stay clear." },
        { ids::mix, "Below 100 % your real voice is mixed back in under the vocoder." },
    };
    const auto it = texts.find (id);
    return it != texts.end() ? it->second : juce::String();
}

void VocoderModule::attach (juce::AudioProcessorValueTreeState& s)
{
    enable = param (s, ids::on);
    carrier = param (s, ids::carrier);
    octave = param (s, ids::octave);
    bands = param (s, ids::bands);
    response = param (s, ids::response);
    formant = param (s, ids::formant);
    sibilance = param (s, ids::sibilance);
    mix = param (s, ids::mix);
}

void VocoderModule::prepare (double sampleRate, int maxBlock, int)
{
    rate = sampleRate;
    tracker.prepare (sampleRate);
    for (auto* v : { &mono, &dryL, &dryR })
        v->assign ((size_t) maxBlock, 0.0f);
    sibilanceFilter.set (Biquad::Type::highPass, sampleRate, 5000.0, 0.707);
    attack = timeCoeff (1.0f, sampleRate);
    carRelease = timeCoeff (30.0f, sampleRate);
    activeBands = 0;
    reset();
}

void VocoderModule::reset()
{
    tracker.reset();
    for (auto& b : band)
    {
        for (auto& f : b.mod)
            f.reset();
        for (auto& f : b.car)
            f.reset();
        b.modEnv = b.carEnv = 0.0f;
    }
    sibilanceFilter.reset();
    for (auto& p : phases)
        p = 0.0;
    carrierHz = 110.0;
}

void VocoderModule::setupBands (int count, float formantSemitones)
{
    // Log-spaced from 120 Hz to 8 kHz; two band-passes in a row per band for a steeper split.
    const double lo = 120.0, hi = 8000.0, octaves = std::log2 (hi / lo);
    const double widthOct = octaves / count;
    const double q = 0.8 / (2.0 * std::sinh (std::log (2.0) / 2.0 * widthOct));
    const double shift = std::pow (2.0, formantSemitones / 12.0);
    for (int i = 0; i < count; ++i)
    {
        const double fc = lo * std::pow (2.0, (i + 0.5) * widthOct);
        for (auto& f : band[(size_t) i].mod)
            f.set (Biquad::Type::bandPass, rate, fc, q);
        for (auto& f : band[(size_t) i].car)
            f.set (Biquad::Type::bandPass, rate, std::min (fc * shift, rate * 0.45), q);
    }
    activeBands = count;
    shownFormant = formantSemitones;
}

// A band-limited saw (polyBLEP), so the carrier does not alias on high notes.
float VocoderModule::oscillator (double hz, double& phase) const
{
    const double dt = hz / rate;
    phase += dt;
    if (phase >= 1.0)
        phase -= 1.0;
    double v = 2.0 * phase - 1.0;
    if (phase < dt)
    {
        const double t = phase / dt;
        v -= t + t - t * t - 1.0;
    }
    else if (phase > 1.0 - dt)
    {
        const double t = (phase - 1.0) / dt;
        v -= t * t + t + t + 1.0;
    }
    return (float) v;
}

void VocoderModule::process (float* const* channels, int numChannels, int n)
{
    static const int counts[] { 12, 16, 24, 32 };
    const int count = counts[juce::jlimit (0, 3, (int) val (bands))];
    const float form = val (formant);
    if (count != activeBands || std::abs (form - shownFormant) > 0.01f)
        setupBands (count, form);

    auto type = (Carrier) juce::jlimit (0, 3, (int) val (carrier));
    const bool external = type == Carrier::sidechain && sidechainAvailable && key != nullptr && keyChannels > 0;
    if (type == Carrier::sidechain && ! external)
        type = Carrier::robot; // nothing on the sidechain: the built-in carrier
    float keyPeak = external ? 0.0f : -1.0f;
    if (external)
        for (int c = 0; c < keyChannels; ++c)
            keyPeak = std::max (keyPeak, std::max (juce::FloatVectorOperations::findMaximum (key[c], n), -juce::FloatVectorOperations::findMinimum (key[c], n)));
    sidechainPeak.store (keyPeak, std::memory_order_relaxed);

    const float release = timeCoeff (val (response), rate);
    const float sib = val (sibilance), wet = val (mix);
    const double octaveFactor = std::pow (2.0, std::round (val (octave)));
    const double glide = 1.0 - std::exp (-1.0 / (0.015 * rate));
    // A gain that brings the vocoder to about the level of the voice (measured with the tests' voice).
    const float makeup = 2.0f;

    for (int i = 0; i < n; ++i)
    {
        float s = 0.0f;
        for (int c = 0; c < numChannels; ++c)
            s += channels[c][i];
        mono[(size_t) i] = s / (float) std::max (1, numChannels);
    }
    std::copy (channels[0], channels[0] + n, dryL.begin());
    if (numChannels > 1)
        std::copy (channels[1], channels[1] + n, dryR.begin());

    tracker.push (mono.data(), n);
    if (tracker.frequency() > 0.0)
    {
        // The robot sings on the nearest semitone of what you sing.
        const double note = std::round (tracker.midi());
        const double target = 440.0 * std::pow (2.0, (note - 69.0) / 12.0) * octaveFactor;
        carrierHz = carrierHz <= 0.0 ? target : carrierHz;
        carrierTarget = target;
    }

    float peak[maxBands] {};
    for (int i = 0; i < n; ++i)
    {
        carrierHz += glide * (carrierTarget - carrierHz);
        float car = 0.0f;
        switch (type)
        {
            case Carrier::robot: car = oscillator (carrierHz, phases[0]); break;
            case Carrier::chord:
                car = 0.5f * (oscillator (carrierHz, phases[0]) + oscillator (carrierHz * 1.4983, phases[1]) + oscillator (carrierHz * 2.0, phases[2]));
                break;
            case Carrier::whisper: car = noise.nextFloat() * 2.0f - 1.0f; break;
            case Carrier::sidechain:
            {
                float k = 0.0f;
                for (int c = 0; c < keyChannels; ++c)
                    k += key[c][i];
                car = k / (float) keyChannels;
                break;
            }
        }

        const float m = mono[(size_t) i];
        float out = 0.0f;
        for (int b = 0; b < activeBands; ++b)
        {
            auto& bd = band[(size_t) b];
            const float mb = bd.mod[1].processSample (bd.mod[0].processSample (m));
            const float cb = bd.car[1].processSample (bd.car[0].processSample (car));
            const float am = std::abs (mb), ac = std::abs (cb);
            bd.modEnv = am + (am > bd.modEnv ? attack : release) * (bd.modEnv - am);
            bd.carEnv = ac + (ac > bd.carEnv ? attack : carRelease) * (bd.carEnv - ac);
            // The carrier band brought to the voice's band level (at most +26 dB, so a silent carrier band stays quiet).
            out += cb * bd.modEnv * std::min (20.0f, 1.0f / (bd.carEnv + 1.0e-4f));
            peak[b] = std::max (peak[b], bd.modEnv);
        }
        out = out * makeup + sib * sibilanceFilter.processSample (m);

        channels[0][i] = dryL[(size_t) i] + wet * (out - dryL[(size_t) i]);
        if (numChannels > 1)
            channels[1][i] = dryR[(size_t) i] + wet * (out - dryR[(size_t) i]);
    }
    for (int b = 0; b < maxBands; ++b)
        bandLevel[(size_t) b].store (b < activeBands ? std::min (1.0f, peak[b] * 8.0f) : 0.0f, std::memory_order_relaxed);
}

namespace
{
    // The voice's band levels as bars, low to high: what the carrier is shaped by right now.
    class VocoderPicture : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
    {
    public:
        VocoderPicture (VocoderModule& m, juce::AudioProcessorValueTreeState& s, juce::Colour c)
            : module (m), carrier (s.getRawParameterValue (VocoderModule::ids::carrier)), colour (c)
        {
            setTooltip ("Your voice split into bands, low to high: each bar is how loud that band is right now, and the "
                        "carrier is shaped the same way. Talk and the bars move like a spectrum.");
            startTimerHz (30);
        }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            g.setColour (palette::background);
            g.fillRoundedRectangle (r, 8.0f);
            auto area = r.reduced (14.0f, 12.0f);
            const int count = std::max (1, module.bandCount());
            const float w = area.getWidth() / (float) count;
            for (int b = 0; b < count; ++b)
            {
                shown[(size_t) b] = std::max (module.bandLevel[(size_t) b].load (std::memory_order_relaxed), shown[(size_t) b] * 0.9f);
                const float h = std::sqrt (shown[(size_t) b]) * area.getHeight();
                auto bar = juce::Rectangle<float> (area.getX() + w * (float) b + 1.5f, area.getBottom() - h, w - 3.0f, h);
                g.setColour (colour.withAlpha (0.25f + 0.75f * shown[(size_t) b]));
                g.fillRoundedRectangle (bar, 2.0f);
            }
            g.setColour (palette::textDim);
            g.setFont (DieslLookAndFeel::font (11.0f));
            g.drawText ("120 Hz", area.removeFromBottom (14.0f), juce::Justification::left);
            g.drawText ("8 kHz", area.withHeight (14.0f).withY (r.getBottom() - 26.0f), juce::Justification::right);

            // With the Sidechain carrier: whether a synth is heard, and how to get one there.
            if (juce::roundToInt (carrier->load()) == (int) VocoderModule::Carrier::sidechain)
            {
                const float peak = module.sidechainPeak.load (std::memory_order_relaxed);
                heldPeak = std::max (peak, heldPeak * 0.97f);
                const bool routed = peak >= 0.0f, heard = heldPeak > 0.001f;
                const juce::String text = ! routed ? "No synth on 3/4: Robot plays. In Reaper: select this track, Side > Vocode with a synth"
                                          : heard  ? "Synth heard on 3/4: hold chords on the synth track and sing"
                                                   : "Synth routed to 3/4 but silent: arm its track and hold a chord";
                g.setColour (heard ? colour : palette::textDim.brighter (0.3f));
                g.setFont (DieslLookAndFeel::font (12.0f));
                g.drawText (text, r.reduced (14.0f, 8.0f).removeFromTop (16.0f), juce::Justification::centred);
            }
        }

    private:
        void timerCallback() override { repaint(); }
        VocoderModule& module;
        std::atomic<float>* carrier;
        juce::Colour colour;
        std::array<float, VocoderModule::maxBands> shown {};
        float heldPeak = 0.0f;
    };
} // namespace

std::unique_ptr<juce::Component> VocoderModule::createPage (juce::AudioProcessorValueTreeState& state)
{
    auto page = std::make_unique<ModulePage> (state, *this);
    page->addPicture (std::make_unique<VocoderPicture> (*this, state, juce::Colour (info.colour)), 170);
    page->addChoice (ids::carrier, carrierNames(), sidechainAvailable ? "What plays your words; Sidechain synth: a synth on channels 3/4 (Reaper: Side > Vocode with a synth)"
                                                                      : "What plays your words (Sidechain synth needs the Diesl Vocoder plugin)");
    page->addChoice (ids::bands, bandChoices(), "How finely the voice is split");
    page->addKnob (ids::octave, "Octave");
    page->addKnob (ids::response, "Response");
    page->addKnob (ids::formant, "Formant");
    page->addKnob (ids::sibilance, "Sibilance");
    page->addKnob (ids::mix, "Mix");
    return page;
}

std::vector<FactoryBlockPreset> VocoderModule::getFactoryPresets() const
{
    return {
        { "Robot", { { ids::carrier, 0 }, { ids::bands, 0 }, { ids::response, 25 }, { ids::sibilance, 0.4f } }, "Vox", "classic robot voice" },
        { "Daft chord", { { ids::carrier, 1 }, { ids::bands, 1 }, { ids::response, 40 }, { ids::sibilance, 0.5f } }, "Vox", "power chord, 80s, French house" },
        { "Deep machine", { { ids::carrier, 0 }, { ids::octave, -1 }, { ids::bands, 1 }, { ids::formant, -4 }, { ids::response, 30 } }, "Vox", "big, dark, menacing" },
        { "Small robot", { { ids::carrier, 0 }, { ids::octave, 1 }, { ids::bands, 1 }, { ids::formant, 5 }, { ids::response, 20 } }, "Vox", "tiny, toy-like" },
        { "Whisper ghost", { { ids::carrier, 2 }, { ids::bands, 2 }, { ids::response, 60 }, { ids::sibilance, 0.3f } }, "Vox", "ghostly, intros" },
        { "Choir pad", { { ids::carrier, 1 }, { ids::bands, 2 }, { ids::response, 150 }, { ids::mix, 0.6f } }, "Vox", "slow, under the real voice" },
        { "Synth on sidechain", { { ids::carrier, 3 }, { ids::bands, 3 }, { ids::response, 30 }, { ids::sibilance, 0.5f } }, "Vox", "your synth plays the words" },
    };
}

} // namespace diesl
