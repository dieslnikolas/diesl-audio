#include "DelayModule.h"

#include "shared/ui/ModulePage.h"

#include <map>

namespace diesl
{

const ModuleInfo DelayModule::info {
    "Delay", "DELAY", "Diesl Delay",
    "Stereo echo with darker repeats and a little tape wobble. Sync follows the project tempo.",
    ids::on, 0xff5ec8ff
};

const juce::StringArray& DelayModule::divisionNames()
{
    static const juce::StringArray names { "1/4", "1/8 dotted", "1/8", "1/8 triplet", "1/16", "1/4 dotted" };
    return names;
}

void DelayModule::addParameters (juce::AudioProcessorValueTreeState::ParameterLayout& layout) const
{
    addCoreParameters (layout);
    addDuckParameters (layout);
    if (returnAvailable)
        params::addBool (layout, ids::wetOnly, "Delay Return", false);
}

void DelayModule::addDuckParameters (juce::AudioProcessorValueTreeState::ParameterLayout& layout)
{
    using namespace params;
    addFloat (layout, ids::duck, "Delay Duck", Range (0.0f, 24.0f, 0.1f), 0.0f,
              [] (float v, int) { return v < 0.05f ? juce::String ("Off") : "-" + juce::String (v, 1) + " dB"; });
    addFloat (layout, ids::duckRelease, "Delay Duck Release", skewed (50.0f, 2000.0f, 400.0f), 300.0f, formatMs);
}

void DelayModule::addCoreParameters (juce::AudioProcessorValueTreeState::ParameterLayout& layout)
{
    using namespace params;
    addBool (layout, ids::on, "Delay On", false);
    addFloat (layout, ids::time, "Delay Time", skewed (20.0f, 2000.0f, 350.0f), 380.0f, formatMs);
    addBool (layout, ids::sync, "Delay Sync", true);
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ids::division, 1 }, "Delay Division", divisionNames(), 5));
    addFloat (layout, ids::feedback, "Delay Feedback", Range (0.0f, 0.95f), 0.3f, formatPercent);
    addFloat (layout, ids::mix, "Delay Mix", Range (0.0f, 1.0f), 0.25f, formatPercent);
    addFloat (layout, ids::tone, "Delay Tone", skewed (800.0f, 16000.0f, 3500.0f), 4000.0f, formatHz);
    addBool (layout, ids::pingPong, "Delay Ping-Pong", false);
}

juce::String DelayModule::help (const juce::String& id)
{
    static const std::map<juce::String, juce::String> texts {
        { ids::time, "Time between echoes (used when Tempo sync is off)." },
        { ids::sync, "Echo spacing follows the project tempo, set in notes with the menu next to it." },
        { ids::pingPong, "Repeats bounce between left and right." },
        { ids::duck, "Ducking: while you sing or play, the echoes are turned down by this much; they come up in the gaps. "
                     "The classic vocal delay that never gets in the way of the words." },
        { ids::duckRelease, "How fast the echoes come back after a phrase." },
        { ids::wetOnly, "Return: only the echoes, no dry sound. For an FX return track that the other tracks send to." },
        { ids::division, "Echo spacing in notes when Tempo sync is on; 1/8 dotted is the classic rhythmic delay." },
        { ids::feedback, "How many echoes you hear: low = one or two, high = a long trail." },
        { ids::mix, "How loud the echoes are compared to your guitar." },
        { ids::tone, "Darkens the echoes so they sit behind the guitar instead of fighting it." },
    };
    const auto it = texts.find (id);
    return it != texts.end() ? it->second : juce::String();
}

void DelayModule::attach (juce::AudioProcessorValueTreeState& s)
{
    enable = param (s, ids::on);
    time = param (s, ids::time);
    sync = param (s, ids::sync);
    division = param (s, ids::division);
    feedback = param (s, ids::feedback);
    mix = param (s, ids::mix);
    tone = param (s, ids::tone);
    pingPong = param (s, ids::pingPong);
    duck = param (s, ids::duck);
    duckRelease = param (s, ids::duckRelease);
    wetOnly = s.getRawParameterValue (ids::wetOnly);
}

void DelayModule::prepare (double sampleRate, int maxBlock, int)
{
    delay.prepare (sampleRate);
    scratch.assign ((size_t) maxBlock, 0.0f);
    dryL.assign ((size_t) maxBlock, 0.0f);
    dryR.assign ((size_t) maxBlock, 0.0f);
    duckGains.assign ((size_t) maxBlock, 1.0f);
    ducker.prepare (sampleRate);
}

float DelayModule::currentTimeMs() const
{
    const int d = juce::jlimit (0, (int) std::size (divisions) - 1, (int) val (division));
    return val (sync) > 0.5f ? (float) (60000.0 / tempo) * divisions[d] : val (time);
}

void DelayModule::process (float* const* channels, int numChannels, int n)
{
    float* left = channels[0];
    float* right = numChannels > 1 ? channels[1] : scratch.data();
    if (numChannels < 2)
        std::copy (left, left + n, right);
    const float* gains = nullptr;
    if (const float d = val (duck); d > 0.05f)
    {
        ducker.compute (left, right, n, d, val (duckRelease), duckGains.data());
        gains = duckGains.data();
    }
    // Return: keep the input and take the dry part (1 - 0.4 mix) off afterwards.
    const bool returnOnly = wetOnly != nullptr && wetOnly->load() > 0.5f;
    if (returnOnly)
    {
        std::copy (left, left + n, dryL.data());
        std::copy (right, right + n, dryR.data());
    }
    delay.process (left, right, n, currentTimeMs(), val (feedback), val (mix), val (tone), val (pingPong) > 0.5f, gains);
    if (returnOnly)
    {
        const float dry = 1.0f - 0.4f * val (mix);
        for (int i = 0; i < n; ++i)
        {
            left[i] -= dry * dryL[(size_t) i];
            right[i] -= dry * dryR[(size_t) i];
        }
    }
    if (numChannels < 2)
        for (int i = 0; i < n; ++i)
            left[i] = 0.5f * (left[i] + right[i]);
}

namespace
{
    // With tempo sync on, the division menu sets the spacing and the Time knob greys out.
    class DelayPage : public ModulePage, private juce::Timer
    {
    public:
        DelayPage (juce::AudioProcessorValueTreeState& s, DelayModule& m) : ModulePage (s, m)
        {
            addSwitch (DelayModule::ids::sync, "Tempo sync", "Echo spacing follows the project tempo");
            addSwitch (DelayModule::ids::pingPong, "Ping-pong", "Repeats bounce between left and right");
            if (s.getParameter (DelayModule::ids::wetOnly) != nullptr)
                addSwitch (DelayModule::ids::wetOnly, "Return", "Only the echoes, no dry sound: for an FX return track");
            divisionBox = addChoice (DelayModule::ids::division, DelayModule::divisionNames(), "Echo spacing in notes when Tempo sync is on");
            timeKnob = addKnob (DelayModule::ids::time, "Time");
            addKnob (DelayModule::ids::feedback, "Feedback");
            addKnob (DelayModule::ids::mix, "Mix");
            addKnob (DelayModule::ids::tone, "Tone");
            addKnob (DelayModule::ids::duck, "Duck");
            addKnob (DelayModule::ids::duckRelease, "Release");
            timerCallback();
            startTimerHz (10);
        }

    private:
        void timerCallback() override
        {
            const bool synced = state.getRawParameterValue (DelayModule::ids::sync)->load() > 0.5f;
            timeKnob->setEnabled (! synced);
            timeKnob->setAlpha (synced ? 0.35f : 1.0f);
            divisionBox->setEnabled (synced);
        }

        Knob* timeKnob = nullptr;
        juce::ComboBox* divisionBox = nullptr;
    };
} // namespace

std::unique_ptr<juce::Component> DelayModule::createPage (juce::AudioProcessorValueTreeState& state)
{
    return std::make_unique<DelayPage> (state, *this);
}

std::vector<FactoryBlockPreset> DelayModule::getFactoryPresets() const
{
    // Division index: 0 1/4, 1 1/8 dotted, 2 1/8, 3 1/8 triplet, 4 1/16, 5 1/4 dotted.
    return {
        { "Quarter note return", { { ids::sync, 1 }, { ids::division, 0 }, { ids::feedback, 0.3f }, { ids::mix, 1.0f }, { ids::tone, 5000 },
                          { ids::wetOnly, 1.0f } }, "Bus", "delay return, 1/4, filtered" },
        { "PA slapback", { { ids::sync, 0 }, { ids::time, 110 }, { ids::feedback, 0.15f }, { ids::mix, 0.25f }, { ids::tone, 3000 } },
          "Game", "loudspeaker slap" },

        { "Slapback", { { ids::sync, 0 }, { ids::time, 110 }, { ids::feedback, 0.1f }, { ids::mix, 0.25f }, { ids::tone, 3500 } }, "Guitar", "rockabilly, blues" },
        { "Dotted eighth", { { ids::sync, 1 }, { ids::division, 1 }, { ids::feedback, 0.35f }, { ids::mix, 0.25f }, { ids::tone, 4500 } }, "Guitar", "U2-style rhythm echo" },
        { "Quarter ping-pong", { { ids::sync, 1 }, { ids::division, 0 }, { ids::feedback, 0.4f }, { ids::mix, 0.25f },
                                 { ids::pingPong, 1 } }, "Guitar", "wide leads" },
        { "Ambient trail", { { ids::sync, 1 }, { ids::division, 5 }, { ids::feedback, 0.6f }, { ids::mix, 0.3f },
                             { ids::tone, 2500 }, { ids::pingPong, 1 } }, "Guitar", "post-rock, pads" },
        { "Vocal slap", { { ids::sync, 0 }, { ids::time, 95 }, { ids::feedback, 0.05f }, { ids::mix, 0.15f }, { ids::tone, 3000 } },
          "Vox", "rock and punk vocals" },
        { "Vocal throw quarter", { { ids::sync, 1 }, { ids::division, 0 }, { ids::feedback, 0.3f }, { ids::mix, 0.18f },
                                   { ids::tone, 3000 }, { ids::pingPong, 1 } }, "Vox", "ends of lines, ballads" },
        { "Vocal throw ducked", { { ids::sync, 1 }, { ids::division, 1 }, { ids::feedback, 0.35f }, { ids::mix, 0.3f },
                                  { ids::tone, 3000 }, { ids::pingPong, 1 }, { ids::duck, 10 }, { ids::duckRelease, 250 } },
          "Vox", "echoes only between the words" },
    };
}

} // namespace diesl
