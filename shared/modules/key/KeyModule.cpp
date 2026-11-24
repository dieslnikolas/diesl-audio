#include "KeyModule.h"

#include "shared/ui/ModulePage.h"

namespace diesl
{

const ModuleInfo KeyModule::info {
    "Key", "KEY", "Diesl Key",
    "Names the key of what plays through it: put it on the master and play the song. The sound is not touched.",
    ids::on, 0xff9be15d
};

namespace
{
    juce::StringArray keyNames()
    {
        juce::StringArray names;
        for (int k = 0; k < 24; ++k)
            names.add (KeyFinder::name (k));
        return names;
    }
} // namespace

void KeyModule::addParameters (juce::AudioProcessorValueTreeState::ParameterLayout& layout) const
{
    using namespace params;
    addBool (layout, ids::on, "Key On", true);
    addFloat (layout, ids::memory, "Key Memory", Range (5.0f, 120.0f, 1.0f), 20.0f, [] (float v, int) { return juce::String ((int) v) + " s"; });
    // Written by the plugin, read by host scripts.
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ids::detected, 1 }, "Detected Key", keyNames(), 0));
    addFloat (layout, ids::confidence, "Confidence", Range (0.0f, 100.0f, 0.1f), 0.0f, [] (float v, int) { return juce::String ((int) v) + " %"; });
}

juce::String KeyModule::help (const juce::String& id)
{
    if (id == ids::memory)
        return "How many seconds of the song the guess is based on. Longer is steadier; shorter follows a key change faster.";
    if (id == ids::detected)
        return "The key it hears (written by the plugin, for host scripts).";
    if (id == ids::confidence)
        return "How sure it is: over 70 % is solid, under 45 % means the song is ambiguous or too little was heard.";
    return {};
}

void KeyModule::attach (juce::AudioProcessorValueTreeState& s)
{
    enable = param (s, ids::on);
    memory = param (s, ids::memory);
    detectedParam = dynamic_cast<juce::RangedAudioParameter*> (s.getParameter (ids::detected));
    confidenceParam = dynamic_cast<juce::RangedAudioParameter*> (s.getParameter (ids::confidence));
}

void KeyModule::prepare (double sampleRate, int, int)
{
    rate = sampleRate;
    ring.assign ((size_t) fftSize, 0.0f);
    work.assign ((size_t) fftSize * 2, 0.0f);
    window.resize ((size_t) fftSize);
    for (int i = 0; i < fftSize; ++i)
        window[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi * (float) i / (float) (fftSize - 1));
    binClass.assign ((size_t) fftSize / 2, -1);
    for (int i = 1; i < fftSize / 2; ++i)
    {
        const double f = i * sampleRate / fftSize;
        if (f >= 65.0 && f <= 2000.0)
        {
            const int m = (int) std::floor (12.0 * std::log2 (f / 440.0) + 69.5);
            binClass[(size_t) i] = ((m % 12) + 12) % 12;
        }
    }
    write = sinceHop = 0;
}

void KeyModule::process (float* const* channels, int numChannels, int n)
{
    if (forgetRequested.exchange (false))
    {
        chroma.fill (0.0f);
        heardSeconds = 0.0f;
        key = -1;
        confidence = 0.0f;
    }
    for (int i = 0; i < n; ++i)
    {
        float s = 0.0f;
        for (int c = 0; c < numChannels; ++c)
            s += channels[c][i];
        ring[(size_t) write] = s / (float) std::max (1, numChannels);
        write = (write + 1) % fftSize;
        if (++sinceHop >= hop)
        {
            sinceHop = 0;
            analyse();
        }
    }
}

void KeyModule::analyse()
{
    for (int i = 0; i < fftSize; ++i)
        work[(size_t) i] = ring[(size_t) ((write + i) % fftSize)] * window[(size_t) i];
    std::fill (work.begin() + fftSize, work.end(), 0.0f);
    fft.performFrequencyOnlyForwardTransform (work.data());

    std::array<float, 12> frame {};
    float total = 0.0f;
    for (int i = 1; i < fftSize / 2; ++i)
        if (const int pc = binClass[(size_t) i]; pc >= 0)
        {
            frame[(size_t) pc] += work[(size_t) i];
            total += work[(size_t) i];
        }
    // About -70 dBFS of energy in the band: nothing plays, the guess stays as it was.
    if (total < 0.5f)
        return;
    const float decay = (float) std::exp (-hop / rate / std::max (1.0f, val (memory)));
    for (int pc = 0; pc < 12; ++pc)
    {
        chroma[(size_t) pc] = chroma[(size_t) pc] * decay + frame[(size_t) pc] / total;
        chromaShown[(size_t) pc].store (chroma[(size_t) pc], std::memory_order_relaxed);
    }
    heardSeconds = heardSeconds.load() + (float) (hop / rate);
    const auto r = KeyFinder::find (chroma);
    key = r.key;
    second = r.second;
    confidence = r.confidence;
}

void KeyModule::timerCallback()
{
    // The result as parameters, from the message thread.
    if (const int k = key.load(); k >= 0 && detectedParam != nullptr)
        if (const float v = detectedParam->convertTo0to1 ((float) k); std::abs (detectedParam->getValue() - v) > 1.0e-4f)
            detectedParam->setValueNotifyingHost (v);
    if (confidenceParam != nullptr)
        if (const float v = confidenceParam->convertTo0to1 (confidence.load() * 100.0f); std::abs (confidenceParam->getValue() - v) > 0.002f)
            confidenceParam->setValueNotifyingHost (v);
}

namespace
{
    // The key in big letters, how sure, the runner-up, and the twelve pitch classes as bars (the key's scale lit).
    class KeyPicture : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
    {
    public:
        KeyPicture (KeyModule& m, juce::Colour c) : module (m), colour (c)
        {
            setMouseCursor (juce::MouseCursor::PointingHandCursor);
            setTooltip ("Green: the key's root. Blue: the other notes of its scale. Grey: notes outside it. Click to forget what "
                        "was heard and listen again (after a key change).");
            startTimerHz (8);
        }

        void mouseUp (const juce::MouseEvent&) override { module.forget(); }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            g.setColour (palette::background);
            g.fillRoundedRectangle (r, 8.0f);
            auto area = r.reduced (18.0f, 12.0f);
            auto top = area.removeFromTop (70.0f);
            const int k = module.key.load();
            const float conf = module.confidence.load() * 100.0f;
            if (k < 0 || module.heardSeconds.load() < 2.0f)
            {
                g.setColour (palette::textDim);
                g.setFont (DieslLookAndFeel::font (22.0f));
                g.drawText ("Listening... play the song", top, juce::Justification::centredLeft);
            }
            else
            {
                static const char* notes[12] { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
                const auto name = juce::String (notes[k % 12]) + (k >= 12 ? " minor" : " major");
                g.setColour (conf > 70.0f ? palette::on : (conf > 45.0f ? juce::Colour (0xffffc04d) : palette::off));
                g.setFont (DieslLookAndFeel::font (44.0f, true));
                g.drawText (name, top.removeFromLeft (320.0f), juce::Justification::centredLeft);
                g.setColour (palette::textDim);
                g.setFont (DieslLookAndFeel::font (15.0f));
                g.drawText ("confidence " + juce::String ((int) conf) + " %   or: " + KeyFinder::name (module.second.load())
                                + "   heard " + juce::String ((int) module.heardSeconds.load()) + " s",
                            top, juce::Justification::centredLeft);
            }

            const int root = std::max (0, k) % 12;
            const bool minor = k >= 12;
            static const int majorSteps[] { 0, 2, 4, 5, 7, 9, 11 }, minorSteps[] { 0, 2, 3, 5, 7, 8, 10 };
            float mx = 1.0e-6f;
            for (auto& c : module.chromaShown)
                mx = std::max (mx, c.load());
            g.setColour (palette::textDim.withAlpha (0.7f));
            g.setFont (DieslLookAndFeel::font (11.5f));
            g.drawText ("click to listen again", r.reduced (14.0f, 8.0f), juce::Justification::topRight);
            auto bars = area.withTrimmedBottom (18.0f);
            const float w = bars.getWidth() / 12.0f;
            static const char* labels[12] { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
            for (int i = 0; i < 12; ++i)
            {
                const int d = (i - root + 12) % 12;
                bool inScale = false;
                for (int s : (minor ? minorSteps : majorSteps))
                    inScale = inScale || s == d;
                const float h = bars.getHeight() * module.chromaShown[(size_t) i].load() / mx;
                g.setColour (k < 0 ? palette::outline : (d == 0 ? palette::on : (inScale ? juce::Colour (0xff6fa8ff) : palette::outline)));
                g.fillRoundedRectangle (juce::Rectangle<float> (bars.getX() + w * (float) i + 3.0f, bars.getBottom() - h, w - 6.0f, h), 3.0f);
                g.setColour (palette::textDim);
                g.setFont (DieslLookAndFeel::font (12.0f));
                g.drawText (labels[i], juce::Rectangle<float> (bars.getX() + w * (float) i, bars.getBottom() + 2.0f, w, 16.0f), juce::Justification::centred);
            }
        }

    private:
        void timerCallback() override { repaint(); }
        KeyModule& module;
        juce::Colour colour;
    };
} // namespace

std::unique_ptr<juce::Component> KeyModule::createPage (juce::AudioProcessorValueTreeState& state)
{
    auto page = std::make_unique<ModulePage> (state, *this);
    page->addPicture (std::make_unique<KeyPicture> (*this, juce::Colour (info.colour)), 240);
    page->addKnob (ids::memory, "Memory");
    return page;
}

} // namespace diesl
