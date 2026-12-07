// Diesl Space (#24): the track dips where the sidechain source plays, and only there.
#include "TestFramework.h"
#include "shared/modules/space/SpaceModule.h"
#include "shared/tests/AllocationCounter.h"
#include "shared/tests/ModuleTestHelpers.h"

using namespace diesl;
using namespace test;

namespace
{
constexpr double sr = 48000.0;
constexpr int block = 512;

float toneDb (const std::vector<float>& v, double hz, int from)
{
    // The level of one frequency in v (a single-bin DFT over the tail).
    double re = 0.0, im = 0.0;
    for (size_t i = (size_t) from; i < v.size(); ++i)
    {
        const double ph = 2.0 * std::numbers::pi * hz * (double) i / sr;
        re += v[i] * std::cos (ph);
        im += v[i] * std::sin (ph);
    }
    const double amp = 2.0 * std::sqrt (re * re + im * im) / (double) (v.size() - (size_t) from);
    return (float) (20.0 * std::log10 (amp + 1.0e-12));
}

// Main: two quiet tones (a low one and one where the source sits); sidechain: a loud tone at keyHz (0 = silence).
// Returns how far each main tone dropped (dB, negative = dipped) once it settled.
std::pair<float, float> dips (ModuleProcessor& p, double lowHz, double midHz, double keyHz, float keyAmp = 0.3f)
{
    p.getModule().reset();
    const int blocks = 60;
    std::vector<float> out;
    juce::AudioBuffer<float> buffer (4, block);
    juce::MidiBuffer midi;
    for (int k = 0; k < blocks; ++k)
    {
        for (int i = 0; i < block; ++i)
        {
            const double t = (k * block + i) / sr;
            const float main = 0.05f * (float) (std::sin (2.0 * std::numbers::pi * lowHz * t) + std::sin (2.0 * std::numbers::pi * midHz * t));
            const float key = keyHz > 0.0 ? keyAmp * (float) std::sin (2.0 * std::numbers::pi * keyHz * t) : 0.0f;
            buffer.setSample (0, i, main);
            buffer.setSample (1, i, main);
            buffer.setSample (2, i, key);
            buffer.setSample (3, i, key);
        }
        p.processBlock (buffer, midi);
        out.insert (out.end(), buffer.getReadPointer (0), buffer.getReadPointer (0) + block);
    }
    const int from = (blocks - 20) * block;
    const float ref = (float) (20.0 * std::log10 (0.05));
    return { toneDb (out, lowHz, from) - ref, toneDb (out, midHz, from) - ref };
}

void withSidechain (ModuleProcessor& p)
{
    auto layout = p.getBusesLayout();
    layout.inputBuses.getReference (1) = juce::AudioChannelSet::stereo();
    CHECK (p.setBusesLayout (layout));
    p.prepareToPlay (sr, block);
}
} // namespace

TEST ("space: dips the track where the source plays, leaves the rest alone")
{
    ModuleProcessor p (std::make_unique<SpaceModule>());
    CHECK (p.getBusCount (true) == 2);
    setParam (p.getState(), SpaceModule::ids::amount, 1.0f);
    setParam (p.getState(), SpaceModule::ids::range, 9.0f);
    withSidechain (p);

    // A vocal-ish tone at 1 kHz: the guitars' 1 kHz goes down by about Range, their 100 Hz stays.
    const auto [low, mid] = dips (p, 100.0, 1000.0, 1000.0);
    INFO ("100 Hz: " << low << " dB, 1 kHz: " << mid << " dB");
    CHECK_LT (mid, -6.0f);
    CHECK_GT (mid, -12.0f);
    CHECK_GT (low, -0.5f);

    // Source silent: nothing moves.
    const auto [low0, mid0] = dips (p, 100.0, 1000.0, 0.0);
    INFO ("without the source: 100 Hz " << low0 << " dB, 1 kHz " << mid0 << " dB");
    CHECK_NEAR (low0, 0.0f, 0.1f);
    CHECK_NEAR (mid0, 0.0f, 0.1f);
}

TEST ("space: Amount scales the dip, a quieter source asks for less, High keeps the top")
{
    ModuleProcessor p (std::make_unique<SpaceModule>());
    setParam (p.getState(), SpaceModule::ids::range, 12.0f);
    withSidechain (p);

    float last = 1.0f;
    for (float amount : { 0.0f, 0.3f, 0.6f, 1.0f })
    {
        setParam (p.getState(), SpaceModule::ids::amount, amount);
        const float mid = dips (p, 100.0, 1000.0, 1000.0).second;
        INFO ("Amount " << amount << ": 1 kHz " << mid << " dB");
        if (amount == 0.0f)
            CHECK_NEAR (mid, 0.0f, 0.1f);
        else
            CHECK_LT (mid, last - 1.0f);
        last = mid;
    }

    // Only as much as needed: a source 30 dB quieter dips less.
    const float loud = dips (p, 100.0, 1000.0, 1000.0, 0.3f).second, quiet = dips (p, 100.0, 1000.0, 1000.0, 0.01f).second;
    INFO ("loud source " << loud << " dB, quiet " << quiet << " dB");
    CHECK_GT (quiet, loud + 3.0f);

    // High below the source: the 1 kHz never dips.
    setParam (p.getState(), SpaceModule::ids::high, 500.0f);
    const float capped = dips (p, 100.0, 1000.0, 1000.0).second;
    INFO ("High 500 Hz: 1 kHz " << capped << " dB");
    CHECK_GT (capped, -1.5f);
}

TEST ("space: Bass under kick dips only the lows")
{
    ModuleProcessor p (std::make_unique<SpaceModule>());
    withSidechain (p);
    BlockPresets presets (p.getState(), BlockPresetSpec::forModule (p.getModule()));
    CHECK (presets.load ("Bass under kick"));

    // A kick at 60 Hz on the key: the bass's 60 Hz dips. A click at 3 kHz (above High): its 3 kHz does not.
    const float low = dips (p, 60.0, 3000.0, 60.0, 0.5f).first, high = dips (p, 60.0, 3000.0, 3000.0, 0.5f).second;
    INFO ("60 Hz under the kick " << low << " dB, 3 kHz under the click " << high << " dB");
    CHECK_LT (low, -4.0f);
    CHECK_GT (high, -0.5f);
}

TEST ("space: the page shows the source and the dip")
{
    ModuleProcessor p (std::make_unique<SpaceModule>());
    setParam (p.getState(), SpaceModule::ids::amount, 0.8f);
    withSidechain (p);
    std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
    // A vowel-ish source: a few harmonics of 220 Hz with formants around 700 Hz and 2.5 kHz.
    juce::AudioBuffer<float> buffer (4, block);
    juce::MidiBuffer midi;
    for (int k = 0; k < 40; ++k)
    {
        for (int i = 0; i < block; ++i)
        {
            const double t = (k * block + i) / sr;
            float key = 0.0f;
            for (int h = 1; h <= 16; ++h)
            {
                const double hz = 220.0 * h;
                const double formant = std::exp (-std::pow (std::log2 (hz / 700.0), 2) * 3.0) + 0.5 * std::exp (-std::pow (std::log2 (hz / 2500.0), 2) * 3.0);
                key += (float) (0.15 * formant * std::sin (2.0 * std::numbers::pi * hz * t));
            }
            buffer.setSample (0, i, 0.0f);
            buffer.setSample (1, i, 0.0f);
            buffer.setSample (2, i, key);
            buffer.setSample (3, i, key);
        }
        p.processBlock (buffer, midi);
    }
    juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
    CHECK (image.isValid());
    CHECK (dynamic_cast<SpaceModule&> (p.getModule()).sourceHeard.load());
    if (const auto shotDir = juce::SystemStats::getEnvironmentVariable ("AMPSTACK_SCREENSHOT", {}); shotDir.isNotEmpty())
    {
        const auto file = juce::File (shotDir).getChildFile ("Diesl-Space-ducking.png");
        file.deleteFile();
        juce::FileOutputStream stream (file);
        juce::PNGImageFormat().writeImageToStream (image, stream);
    }
}

TEST ("space: ducks against another Diesl instance picked by name, and lets go when it is silent or gone")
{
    // One table for both instances, as two Diesl plugins in one host share it.
    InstanceRegistry registry { juce::File() };
    auto vocal = std::make_unique<ModuleProcessor> (std::make_unique<SpaceModule>(), registry);
    juce::AudioProcessor::TrackProperties track;
    track.name = "Lead vocal";
    vocal->updateTrackProperties (track);
    vocal->prepareToPlay (sr, block);

    ModuleProcessor guitars (std::make_unique<SpaceModule>(), registry);
    setParam (guitars.getState(), SpaceModule::ids::amount, 1.0f);
    setParam (guitars.getState(), SpaceModule::ids::range, 9.0f);
    withSidechain (guitars);
    auto& space = dynamic_cast<SpaceModule&> (guitars.getModule());
    std::vector<juce::String> names;
    for (const auto& i : space.listSources())
        names.push_back (i.name);
    CHECK (names == std::vector<juce::String> { "Lead vocal" }); // not itself
    space.setSource ("Lead vocal");

    // The guitars play 100 Hz and 1 kHz; the vocal instance plays vocalHz (0 = silence, < 0 = the instance is gone).
    // The sidechain carries a loud 1 kHz all the time, which the guitars must not listen to now.
    auto run = [&] (double vocalHz, bool countAllocs = false) {
        guitars.getModule().reset();
        const int blocks = 60;
        std::vector<float> out;
        juce::AudioBuffer<float> g (4, block), v (2, block);
        juce::MidiBuffer midi;
        for (int k = 0; k < blocks; ++k)
        {
            for (int i = 0; i < block; ++i)
            {
                const double t = (k * block + i) / sr;
                const float main = 0.05f * (float) (std::sin (2.0 * std::numbers::pi * 100.0 * t) + std::sin (2.0 * std::numbers::pi * 1000.0 * t));
                const float side = 0.3f * (float) std::sin (2.0 * std::numbers::pi * 1000.0 * t);
                const float voice = vocalHz > 0.0 ? 0.3f * (float) std::sin (2.0 * std::numbers::pi * vocalHz * t) : 0.0f;
                g.setSample (0, i, main);
                g.setSample (1, i, main);
                g.setSample (2, i, side);
                g.setSample (3, i, side);
                v.setSample (0, i, voice);
                v.setSample (1, i, voice);
            }
            if (vocal != nullptr)
                vocal->processBlock (v, midi);
            countAllocations = countAllocs;
            guitars.processBlock (g, midi);
            countAllocations = false;
            out.insert (out.end(), g.getReadPointer (0), g.getReadPointer (0) + block);
        }
        const int from = (blocks - 20) * block;
        const float ref = (float) (20.0 * std::log10 (0.05));
        return std::pair { toneDb (out, 100.0, from) - ref, toneDb (out, 1000.0, from) - ref };
    };

    // The vocal sings 1 kHz: the guitars dip there, like with the sidechain, and keep their 100 Hz. Real-time safe.
    allocations = 0;
    const auto [low, mid] = run (1000.0, true);
    INFO ("vocal at 1 kHz: 100 Hz " << low << " dB, 1 kHz " << mid << " dB");
    CHECK_LT (mid, -5.0f);
    CHECK_GT (mid, -12.0f);
    CHECK_GT (low, -0.5f);
    CHECK (allocations.load() == 0);
    CHECK (space.sourceHeard.load());

    // The page with the picker set to the vocal, while it sings.
    {
        std::unique_ptr<juce::AudioProcessorEditor> editor (guitars.createEditor());
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
        CHECK (image.isValid());
        if (const auto shotDir = juce::SystemStats::getEnvironmentVariable ("AMPSTACK_SCREENSHOT", {}); shotDir.isNotEmpty())
        {
            const auto file = juce::File (shotDir).getChildFile ("Diesl-Space-source.png");
            file.deleteFile();
            juce::FileOutputStream stream (file);
            juce::PNGImageFormat().writeImageToStream (image, stream);
        }
    }

    // Silent vocal: once the last dip has let go (Speed), nothing dips (and the loud sidechain is ignored).
    run (0.0);
    const auto [low0, mid0] = run (0.0);
    INFO ("vocal silent: 100 Hz " << low0 << " dB, 1 kHz " << mid0 << " dB");
    CHECK_NEAR (low0, 0.0f, 0.1f);
    CHECK_NEAR (mid0, 0.0f, 0.1f);

    // The vocal sings, then its plugin is removed: the dip lets go at once, before the picker looks again.
    run (1000.0);
    vocal.reset();
    const auto [lowGone, midGone] = run (-1.0);
    INFO ("vocal gone: 100 Hz " << lowGone << " dB, 1 kHz " << midGone << " dB");
    CHECK_NEAR (lowGone, 0.0f, 0.1f);
    CHECK_NEAR (midGone, 0.0f, 0.1f);
    space.refreshSource();
    CHECK (space.listSources().empty());

    // The pick is saved with the plugin; back on the sidechain it works as before.
    juce::MemoryBlock saved;
    guitars.getStateInformation (saved);
    space.setSource ({});
    guitars.setStateInformation (saved.getData(), (int) saved.getSize());
    CHECK (space.getSource() == "Lead vocal");
    space.setSource ({});
    const auto [lowSide, midSide] = run (-1.0);
    INFO ("sidechain again: 100 Hz " << lowSide << " dB, 1 kHz " << midSide << " dB");
    CHECK_LT (midSide, -6.0f);
    CHECK_GT (lowSide, -0.5f);
}
