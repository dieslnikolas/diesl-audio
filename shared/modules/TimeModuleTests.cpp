// Doubler, Delay, Reverb and Pitch as modules (issue #1): what each does on its own, as the Diesl plugins run them.
#include "TestFramework.h"
#include "shared/modules/delay/DelayModule.h"
#include "shared/modules/doubler/DoublerModule.h"
#include "shared/modules/pitch/PitchModule.h"
#include "shared/modules/reverb/ReverbModule.h"
#include "shared/core/LibraryFolder.h"
#include "shared/tests/ModuleTestHelpers.h"

#include <juce_audio_formats/juce_audio_formats.h>

using namespace diesl;
using namespace test;

namespace
{
constexpr double sr = 48000.0;

std::vector<float> click (int n, int at, float amp = 0.5f)
{
    std::vector<float> v ((size_t) n, 0.0f);
    v[(size_t) at] = amp;
    return v;
}

int firstAbove (const std::vector<float>& v, float level, int from)
{
    for (int i = from; i < (int) v.size(); ++i)
        if (std::abs (v[(size_t) i]) > level)
            return i;
    return -1;
}
} // namespace

TEST ("doubler module: a mono take comes out wide, the original stays in the middle")
{
    ModuleProcessor p (std::make_unique<DoublerModule>());
    setParam (p.getState(), DoublerModule::ids::on, 1.0f);
    p.prepareToPlay (sr, 256);
    auto l = sine (196.0, sr, 48000, 0.3f), r = l;
    runStereo (p, l, r, 256);
    double side = 0.0, mid = 0.0;
    for (size_t i = 24000; i < l.size(); ++i)
    {
        side += std::pow (l[i] - r[i], 2.0);
        mid += std::pow (l[i] + r[i], 2.0);
    }
    INFO ("side / mid " << 10.0 * std::log10 (side / mid) << " dB");
    CHECK_GT (10.0 * std::log10 (side / mid), -20.0);
    CHECK (finite (l.data(), (int) l.size()) && finite (r.data(), (int) r.size()));
}

TEST ("delay module: synced echo follows the host tempo, mono folds back")
{
    ModuleProcessor p (std::make_unique<DelayModule>());
    auto& d = dynamic_cast<DelayModule&> (p.getModule());
    setParam (p.getState(), DelayModule::ids::on, 1.0f);
    setParam (p.getState(), DelayModule::ids::sync, 1.0f);
    setParam (p.getState(), DelayModule::ids::division, 0.0f); // 1/4
    setParam (p.getState(), DelayModule::ids::feedback, 0.0f);
    setParam (p.getState(), DelayModule::ids::mix, 0.5f);
    p.prepareToPlay (sr, 256);
    d.setTempo (100.0); // a quarter = 600 ms
    CHECK_NEAR (d.currentTimeMs(), 600.0, 0.01);

    // Mono: one channel in, the echo still comes out on it.
    std::vector<float> x = click (48000, 1000);
    float* chans[] { x.data() };
    d.reset();
    for (int i = 0; i < (int) x.size(); i += 256)
    {
        float* c[] { chans[0] + i };
        d.process (c, 1, std::min (256, (int) x.size() - i));
    }
    const int echo = firstAbove (x, 0.02f, 1100);
    INFO ("echo at " << (echo - 1000) * 1000.0 / sr << " ms");
    CHECK_NEAR ((echo - 1000) * 1000.0 / sr, 600.0, 15.0); // the tape wobble moves it a little
}

TEST ("reverb module: algorithmic tail, real space from the library, the space travels with the state")
{
    const auto home = libraryFolder();
    const auto spaceDir = home.getChildFile ("Spaces/Test Room");
    spaceDir.createDirectory();
    const auto file = spaceDir.getChildFile ("test_room.wav");
    {
        // A short decaying noise burst, stereo.
        juce::AudioBuffer<float> ir (2, 9600);
        juce::Random rng (5);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < ir.getNumSamples(); ++i)
                ir.setSample (c, i, (rng.nextFloat() * 2.0f - 1.0f) * std::exp (-i / 1500.0f));
        file.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> out = std::make_unique<juce::FileOutputStream> (file);
        auto writer = wav.createWriterFor (out, juce::AudioFormatWriterOptions {}.withSampleRate (sr).withNumChannels (2).withBitsPerSample (24));
        writer->writeFromAudioSampleBuffer (ir, 0, ir.getNumSamples());
    }

    ModuleProcessor p (std::make_unique<ReverbModule>());
    auto& rev = dynamic_cast<ReverbModule&> (p.getModule());
    setParam (p.getState(), ReverbModule::ids::on, 1.0f);
    setParam (p.getState(), ReverbModule::ids::mix, 1.0f);
    setParam (p.getState(), ReverbModule::ids::predelay, 0.0f);
    p.prepareToPlay (sr, 256);

    // Algorithmic: a click rings on.
    auto l = click (48000, 100), r = l;
    runStereo (p, l, r, 256);
    CHECK_GT (rms (l.data() + 4800, 4800), 1.0e-4f);

    // Real space by reference: loads, plays, and the reference survives a state round trip.
    setParam (p.getState(), ReverbModule::ids::mode, 1.0f);
    rev.loadSpaceReference ("@Spaces/Test Room|test_room");
    CHECK (rev.waitForSpace (10000));
    CHECK (rev.getSpaceReference() == "@Spaces/Test Room|test_room");
    l = click (48000, 100);
    r = l;
    runStereo (p, l, r, 256);
    CHECK_GT (rms (l.data() + 1000, 4800), 1.0e-4f);

    juce::MemoryBlock blob;
    p.getStateInformation (blob);
    ModuleProcessor q (std::make_unique<ReverbModule>());
    q.setStateInformation (blob.getData(), (int) blob.getSize());
    auto& rev2 = dynamic_cast<ReverbModule&> (q.getModule());
    CHECK (rev2.waitForSpace (10000));
    CHECK (rev2.getSpaceReference() == "@Spaces/Test Room|test_room");

    // A missing download keeps its reference and says what is missing.
    rev2.loadSpaceReference ("@Spaces/Nowhere|nothing");
    CHECK (rev2.getSpaceStatus().state == ReverbModule::LoadState::failed);
    CHECK (rev2.getSpaceReference() == "@Spaces/Nowhere|nothing");
    spaceDir.deleteRecursively();
}

TEST ("pitch module: reports its latency, low latency switch is stored and shortens it")
{
    ModuleProcessor p (std::make_unique<PitchModule>());
    auto& pitch = dynamic_cast<PitchModule&> (p.getModule());
    setParam (p.getState(), PitchModule::ids::on, 1.0f);
    p.prepareToPlay (sr, 256);
    const int normal = p.getLatencySamples();
    CHECK_NEAR (normal * 1000.0 / sr, 10.6, 0.2);

    p.setLowLatency (true);
    CHECK_LT (pitch.getLatencySamples() * 1000.0 / sr, 3.5);
    juce::MemoryBlock blob;
    p.getStateInformation (blob);
    ModuleProcessor q (std::make_unique<PitchModule>());
    q.prepareToPlay (sr, 256);
    q.setStateInformation (blob.getData(), (int) blob.getSize());
    CHECK (dynamic_cast<PitchModule&> (q.getModule()).fast.load());
    CHECK (q.getLatencySamples() == pitch.getLatencySamples());

    // Both channels an octave down.
    setParam (q.getState(), PitchModule::ids::on, 1.0f);
    setParam (q.getState(), PitchModule::ids::semitones, -12.0f);
    setParam (q.getState(), PitchModule::ids::mix, 1.0f);
    auto l = sine (220.0, sr, 48000, 0.3f), r = l;
    runStereo (q, l, r, 256);
    CHECK_GT (db (tone (l, 110.0, sr, 24000)), db (0.3f) - 3.0);
    CHECK_GT (db (tone (r, 110.0, sr, 24000)), db (0.3f) - 3.0);
}

TEST ("ducking: the reverb and delay tails dip while the dry sound plays and bloom after it")
{
    // A phrase (1 s of a note), then silence.
    auto phrase = [] {
        std::vector<float> v (96000, 0.0f);
        for (int i = 0; i < 48000; ++i)
            v[(size_t) i] = 0.3f * (float) std::sin (2.0 * std::numbers::pi * 220.0 * i / sr);
        return v;
    };
    struct Case
    {
        const char* name;
        std::function<std::unique_ptr<EffectModule>()> make;
        const char* on, *mix, *duck, *release;
        float dryGain; // the dry part at Mix 50 %
    };
    const Case cases[] {
        { "reverb", [] { return std::make_unique<ReverbModule>(); }, ReverbModule::ids::on, ReverbModule::ids::mix, ReverbModule::ids::duck, ReverbModule::ids::duckRelease, 0.75f },
        { "delay", [] { return std::make_unique<DelayModule>(); }, DelayModule::ids::on, DelayModule::ids::mix, DelayModule::ids::duck, DelayModule::ids::duckRelease, 0.8f },
    };
    for (const auto& c : cases)
    {
        auto run = [&] (float duckDb) {
            ModuleProcessor p (c.make());
            setParam (p.getState(), c.on, 1.0f);
            setParam (p.getState(), c.mix, 0.5f);
            setParam (p.getState(), c.duck, duckDb);
            setParam (p.getState(), c.release, 80.0f);
            if (p.getState().getParameter (DelayModule::ids::sync) != nullptr)
            {
                setParam (p.getState(), DelayModule::ids::sync, 0.0f);
                setParam (p.getState(), DelayModule::ids::time, 120.0f);
                setParam (p.getState(), DelayModule::ids::feedback, 0.5f);
            }
            p.prepareToPlay (sr, 256);
            auto l = phrase(), r = l;
            runStereo (p, l, r, 256);
            return l;
        };
        const auto dry = phrase();
        // The wet part during the second half of the phrase: output minus the dry part.
        auto wetDuring = [&] (const std::vector<float>& y) {
            std::vector<float> w (24000);
            for (int i = 0; i < 24000; ++i)
                w[(size_t) i] = y[(size_t) (24000 + i)] - c.dryGain * dry[(size_t) (24000 + i)];
            return db (rms (w));
        };
        const auto plain = run (0.0f), ducked = run (12.0f);
        const float tailPlain = db (rms (plain.data() + 62000, 9600)), tailDucked = db (rms (ducked.data() + 62000, 9600));
        INFO (c.name << ": wet during the phrase " << wetDuring (plain) << " -> " << wetDuring (ducked) << " dB, tail after it "
                     << tailPlain << " -> " << tailDucked << " dB");
        CHECK_LT (wetDuring (ducked), wetDuring (plain) - 8.0);
        CHECK_NEAR (tailDucked, tailPlain, 4.0); // it blooms back once the phrase ends
    }
}

TEST ("reverb gate: a hit opens a big tail that stops dead after the gate time, off leaves it ringing")
{
    // A snare-like hit: 30 ms of decaying noise, then silence.
    auto hit = [] {
        std::vector<float> v (48000, 0.0f);
        juce::Random rng (3);
        for (int i = 0; i < 1440; ++i)
            v[(size_t) i] = 0.5f * (rng.nextFloat() * 2.0f - 1.0f) * (1.0f - (float) i / 1440.0f);
        return v;
    };
    auto run = [&] (float gateMs) {
        ModuleProcessor p (std::make_unique<ReverbModule>());
        setParam (p.getState(), ReverbModule::ids::on, 1.0f);
        setParam (p.getState(), ReverbModule::ids::mix, 1.0f);
        setParam (p.getState(), ReverbModule::ids::size, 0.8f);
        setParam (p.getState(), ReverbModule::ids::decay, 3.0f);
        setParam (p.getState(), ReverbModule::ids::predelay, 0.0f);
        setParam (p.getState(), ReverbModule::ids::gate, gateMs);
        p.prepareToPlay (sr, 256);
        auto l = hit(), r = l;
        runStereo (p, l, r, 256);
        return l;
    };
    const auto open = run (0.0f), gated = run (250.0f);
    // 250 ms gate: the hold starts at the hit's last loud sample (~30 ms) and the gate shuts in ~12 ms.
    const float during = db (rms (gated.data() + 4800, 4800)), duringOpen = db (rms (open.data() + 4800, 4800));
    const float after = db (rms (gated.data() + 19200, 4800)), afterOpen = db (rms (open.data() + 19200, 4800));
    INFO ("100-200 ms: " << duringOpen << " -> " << during << " dB; 400-500 ms: " << afterOpen << " -> " << after << " dB");
    CHECK_NEAR (during, duringOpen, 1.0);  // the tail is all there while the gate is open
    CHECK_GT (afterOpen, -60.0f);          // without the gate the 3 s tail still rings
    CHECK_LT (after, afterOpen - 40.0f);   // with it, the tail has stopped dead
    CHECK (finite (gated.data(), (int) gated.size()));
}

TEST ("reverb, delay and doubler Return: only the effect, no dry sound (FX return and ADT tracks)")
{
    for (int which = 0; which < 3; ++which)
    {
        std::unique_ptr<EffectModule> module;
        if (which == 0)
            module = std::make_unique<ReverbModule>();
        else if (which == 1)
            module = std::make_unique<DelayModule>();
        else
            module = std::make_unique<DoublerModule>();
        ModuleProcessor p (std::move (module));
        auto& s = p.getState();
        if (which == 0)
        {
            setParam (s, ReverbModule::ids::on, 1.0f);
            setParam (s, ReverbModule::ids::mix, 1.0f);
            setParam (s, ReverbModule::ids::predelay, 20.0f);
            setParam (s, ReverbModule::ids::wetOnly, 1.0f);
        }
        else if (which == 2)
        {
            setParam (s, DoublerModule::ids::on, 1.0f);
            setParam (s, DoublerModule::ids::mix, 1.0f);
            setParam (s, DoublerModule::ids::wetOnly, 1.0f);
        }
        else
        {
            setParam (s, DelayModule::ids::on, 1.0f);
            setParam (s, DelayModule::ids::sync, 0.0f);
            setParam (s, DelayModule::ids::time, 100.0f);
            setParam (s, DelayModule::ids::mix, 1.0f);
            setParam (s, DelayModule::ids::wetOnly, 1.0f);
        }
        p.prepareToPlay (sr, 256);
        auto l = click (24000, 1000), r = l;
        runStereo (p, l, r, 256);
        // The click itself is gone, the effect comes later.
        float atClick = 0.0f, later = 0.0f;
        for (int i = 990; i < 1010; ++i)
            atClick = std::max (atClick, std::abs (l[(size_t) i]));
        for (int i = 1200; i < 24000; ++i)
            later = std::max (later, std::abs (l[(size_t) i]));
        INFO ((which == 0 ? "reverb" : which == 1 ? "delay" : "doubler") << ": at the click " << atClick << ", later " << later);
        CHECK_LT (atClick, 1.0e-4f);
        CHECK_GT (later, 0.001f);
    }
}
