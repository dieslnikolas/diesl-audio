#include "SaturationModule.h"

#include "shared/ui/ModulePage.h"

#include <map>

namespace diesl
{

const ModuleInfo SaturationModule::info {
    "Saturation", "SATURATE", "Diesl Saturation",
    "Warmth and grit: tape, tube or console. Drive changes the character, not the volume.",
    ids::on, 0xffff6b4a
};

const juce::StringArray& SaturationModule::typeNames()
{
    static const juce::StringArray names { "Tape", "Tube", "Console" };
    return names;
}

float SaturationModule::shape (Type t, float x, float g)
{
    const float z = g * x;
    switch (t)
    {
        case Type::tape: return std::tanh (z) / g;
        case Type::tube:
        {
            // Biased: the positive half saturates earlier than the negative one (even harmonics).
            constexpr float bias = 0.35f;
            static const float t0 = std::tanh (bias), slope = 1.0f - t0 * t0;
            return (std::tanh (z + bias) - t0) / (g * slope);
        }
        case Type::console:
        {
            // A harder knee: nearly linear, then it bites.
            const float z2 = z * z;
            return z / std::sqrt (std::sqrt (1.0f + z2 * z2)) / g;
        }
    }
    return x;
}

void SaturationModule::addParameters (juce::AudioProcessorValueTreeState::ParameterLayout& layout) const
{
    using namespace params;
    addBool (layout, ids::on, "Saturation On", false);
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ids::type, 1 }, "Saturation Type", typeNames(), 0));
    addFloat (layout, ids::drive, "Saturation Drive", Range (0.0f, 24.0f, 0.1f), 6.0f, formatDb);
    addFloat (layout, ids::tone, "Saturation Tone", skewed (2000.0f, 20000.0f, 7000.0f), 20000.0f,
              [] (float v, int) { return v >= 19900.0f ? juce::String ("Open") : juce::String (v / 1000.0f, 1) + " kHz"; });
    addFloat (layout, ids::mix, "Saturation Mix", Range (0.0f, 1.0f), 1.0f, formatPercent);
    addFloat (layout, ids::output, "Saturation Output", Range (-12.0f, 12.0f, 0.1f), 0.0f, formatDb);
}

juce::String SaturationModule::help (const juce::String& id)
{
    static const std::map<juce::String, juce::String> texts {
        { ids::type, "Tape: soft and smooth, rounds off peaks. Tube: warm and thick (even harmonics), gritty when pushed. "
                     "Console: clean for longer, then it bites, like an API or Neve channel." },
        { ids::drive, "How hard the sound is driven. 2-6 dB is warmth you feel more than hear, 10 dB and more is audible grit." },
        { ids::tone, "Darkens only the saturated sound: takes the fizz off a hard drive." },
        { ids::mix, "Below 100 % the clean sound is blended back in (parallel saturation): grit with the attack kept." },
        { ids::output, "Level after the saturation, to match the block on and off." },
    };
    const auto it = texts.find (id);
    return it != texts.end() ? it->second : juce::String();
}

void SaturationModule::attach (juce::AudioProcessorValueTreeState& s)
{
    enable = param (s, ids::on);
    type = param (s, ids::type);
    drive = param (s, ids::drive);
    tone = param (s, ids::tone);
    mix = param (s, ids::mix);
    output = param (s, ids::output);
}

void SaturationModule::prepare (double sampleRate, int maxBlock, int)
{
    rate = sampleRate;
    oversampling = std::make_unique<juce::dsp::Oversampling<float>> (maxChannels, 1, juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, false, true);
    oversampling->initProcessing ((size_t) maxBlock);
    latency = juce::roundToInt (oversampling->getLatencyInSamples());
    dry.setSize (maxChannels, maxBlock + latency + 1);
    lastTone = -1.0f;
    reset();
}

void SaturationModule::reset()
{
    if (oversampling != nullptr)
        oversampling->reset();
    dry.clear();
    for (auto& f : toneFilter)
        f.reset();
}

void SaturationModule::process (float* const* channels, int numChannels, int n)
{
    numChannels = std::min (numChannels, maxChannels);
    const auto t = getType();
    const float g = dbToGain (val (drive)), wet = val (mix), out = dbToGain (val (output));
    if (const float tn = val (tone); tn != lastTone)
    {
        for (auto& f : toneFilter)
            f.set (Biquad::Type::lowPass, rate, std::min (tn, (float) rate * 0.45f), 0.6);
        lastTone = tn;
    }

    // The dry sound for Mix, delayed by the oversampling's latency so the two line up: kept in a line of
    // `latency` samples at the front of `dry`.
    // Low latency: the curve at the host rate, no oversampling, so the dry line has no delay either.
    const bool fast = lowLatency.load();
    if (fast != wasLowLatency)
    {
        wasLowLatency = fast;
        reset();
    }
    const int lag = fast ? 0 : latency;
    for (int c = 0; c < numChannels; ++c)
        std::copy (channels[c], channels[c] + n, dry.getWritePointer (c) + lag);

    if (fast)
    {
        for (int c = 0; c < numChannels; ++c)
            for (int i = 0; i < n; ++i)
                channels[c][i] = shape (t, channels[c][i], g);
    }
    else
    {
        juce::dsp::AudioBlock<float> block (const_cast<float**> (channels), (size_t) numChannels, (size_t) n);
        auto up = oversampling->processSamplesUp (block);
        for (size_t c = 0; c < up.getNumChannels(); ++c)
        {
            float* x = up.getChannelPointer (c);
            for (size_t i = 0; i < up.getNumSamples(); ++i)
                x[i] = shape (t, x[i], g);
        }
        oversampling->processSamplesDown (block);
    }

    for (int c = 0; c < numChannels; ++c)
    {
        float* x = channels[c];
        if (lastTone < 19900.0f)
            for (int i = 0; i < n; ++i)
                x[i] = toneFilter[c].processSample (x[i]);
        float* d = dry.getWritePointer (c);
        if (wet < 1.0f)
            for (int i = 0; i < n; ++i)
                x[i] = d[i] + wet * (x[i] - d[i]);
        std::copy (d + n, d + n + lag, d); // the newest `lag` samples wait for the next block
        juce::FloatVectorOperations::multiply (x, out, n);
    }
}

namespace
{
    // The curve: level in (along) against level out (up), with the clean line for comparison.
    class SaturationPicture : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
    {
    public:
        SaturationPicture (SaturationModule& m, juce::Colour c) : module (m), colour (c)
        {
            setTooltip ("The curve the sound is driven into: straight = clean, the more it bends near the top, the more the "
                        "peaks are rounded off (and the more harmonics). Tube bends one side earlier than the other.");
            startTimerHz (10);
        }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            g.setColour (palette::background);
            g.fillRoundedRectangle (r, 8.0f);
            auto area = r.reduced (16.0f, 12.0f).withSizeKeepingCentre (std::min (r.getWidth() - 32.0f, (r.getHeight() - 24.0f) * 2.2f), r.getHeight() - 24.0f);
            g.setColour (palette::outline);
            g.drawHorizontalLine ((int) area.getCentreY(), area.getX(), area.getRight());
            g.drawVerticalLine ((int) area.getCentreX(), area.getY(), area.getBottom());
            g.setColour (palette::outline.brighter (0.2f));
            g.drawLine (area.getX(), area.getBottom(), area.getRight(), area.getY(), 1.0f);

            const auto t = module.getType();
            const float gain = dbToGain (module.getDriveDb());
            juce::Path p;
            for (int i = 0; i <= 200; ++i)
            {
                const float x = -1.0f + 2.0f * (float) i / 200.0f;
                const float y = juce::jlimit (-1.2f, 1.2f, SaturationModule::shape (t, x, gain) * gain / std::max (1.0f, gain * 0.5f));
                const juce::Point<float> pt (area.getX() + area.getWidth() * (x + 1.0f) * 0.5f, area.getCentreY() - area.getHeight() * 0.5f * y);
                i == 0 ? p.startNewSubPath (pt) : p.lineTo (pt);
            }
            g.setColour (colour);
            g.strokePath (p, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved));
            g.setColour (palette::textDim);
            g.setFont (DieslLookAndFeel::font (11.5f, true));
            g.drawText (SaturationModule::typeNames()[(int) t].toUpperCase() + "  +" + juce::String (module.getDriveDb(), 1) + " dB",
                        r.reduced (14.0f, 10.0f), juce::Justification::topLeft);
        }

    private:
        void timerCallback() override { repaint(); }
        SaturationModule& module;
        juce::Colour colour;
    };
} // namespace

std::unique_ptr<juce::Component> SaturationModule::createPage (juce::AudioProcessorValueTreeState& state)
{
    auto page = std::make_unique<ModulePage> (state, *this);
    page->addPicture (std::make_unique<SaturationPicture> (*this, juce::Colour (info.colour)), 170);
    page->addChoice (ids::type, typeNames(), "Tape: soft. Tube: warm, even harmonics. Console: clean, then it bites.");
    page->addKnob (ids::drive, "Drive");
    page->addKnob (ids::tone, "Tone");
    page->addKnob (ids::mix, "Mix");
    page->addKnob (ids::output, "Output");
    return page;
}

std::vector<FactoryBlockPreset> SaturationModule::getFactoryPresets() const
{
    return {
        // The Nikous Mix template's settings, so its tracks show a name.
        { "Console 4 dB", { { ids::type, 2 }, { ids::drive, 4 } }, "Bus", "console colour, 4 dB" },
        { "Console 5 dB", { { ids::type, 2 }, { ids::drive, 5 } }, "Bus", "console colour, 5 dB" },
        { "Console 6 dB", { { ids::type, 2 }, { ids::drive, 6 } }, "Bus", "console colour, 6 dB" },
        { "Console 7 dB", { { ids::type, 2 }, { ids::drive, 7 } }, "Bus", "console colour, 7 dB" },
        { "Console 8 dB", { { ids::type, 2 }, { ids::drive, 8 } }, "Bus", "console colour, 8 dB" },
        { "Console 10 dB", { { ids::type, 2 }, { ids::drive, 10 } }, "Bus", "console colour, 10 dB" },
        { "Console 12 dB", { { ids::type, 2 }, { ids::drive, 12 } }, "Bus", "console colour, 12 dB" },
        { "Console 15 dB", { { ids::type, 2 }, { ids::drive, 15 } }, "Bus", "console colour, 15 dB" },
        { "Tape 4 dB", { { ids::type, 0 }, { ids::drive, 4 } }, "Bus", "tape colour, 4 dB" },
        { "Tape 14 dB", { { ids::type, 0 }, { ids::drive, 14 } }, "Bus", "tape colour, 14 dB" },

        { "Warm tape", { { ids::type, 0 }, { ids::drive, 4 } }, "Vox", "any vocal, felt more than heard" },
        { "Tube glow", { { ids::type, 1 }, { ids::drive, 6 } }, "Vox", "thicker, warmer lead" },
        { "Console colour", { { ids::type, 2 }, { ids::drive, 6 } }, "Vox", "Neve / API channel feel" },
        { "Punk grit", { { ids::type, 1 }, { ids::drive, 14 }, { ids::tone, 9000 } }, "Vox", "shouted vocals that break up" },
        { "Parallel crush", { { ids::type, 1 }, { ids::drive, 20 }, { ids::tone, 7000 }, { ids::mix, 0.35f } }, "Vox", "grit under a clean voice" },
        { "Bass warmth", { { ids::type, 0 }, { ids::drive, 8 } }, "Instruments", "bass reads on small speakers" },
        { "Drum smash", { { ids::type, 2 }, { ids::drive, 16 }, { ids::mix, 0.5f } }, "Drums", "parallel drive on a drum bus" },
        { "Bus glue tape", { { ids::type, 0 }, { ids::drive, 3 } }, "Bus", "mix bus, gentle tape" },
        { "Guitar edge", { { ids::type, 2 }, { ids::drive, 8 }, { ids::tone, 10000 } }, "Guitar", "more bite after the amp" },
    };
}

} // namespace diesl
