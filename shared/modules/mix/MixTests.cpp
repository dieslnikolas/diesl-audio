#include "TestFramework.h"
#include "shared/modules/mix/MixModule.h"
#include "shared/tests/ModuleTestHelpers.h"

#include <numbers>

using namespace diesl;
using namespace test;

namespace
{
constexpr double sr = 48000.0;

// Runs the bus over whole buffers in 512 blocks: main left / right in place, groups as stereo pairs (4 at most).
void runBus (MixBus& bus, std::vector<float>& l, std::vector<float>& r, const std::vector<std::vector<float>>& groups, const MixBus::Settings& s)
{
    for (int start = 0; start < (int) l.size(); start += 512)
    {
        const int n = std::min (512, (int) l.size() - start);
        const float* g[8] {};
        for (size_t c = 0; c < groups.size(); ++c)
            g[c] = groups[c].data() + start;
        bus.process (l.data() + start, r.data() + start, n, groups.empty() ? nullptr : g, (int) groups.size(), s);
    }
}

MixBus::Settings quietSettings()
{
    MixBus::Settings s;
    s.ceilingDb = 0.0f; // nothing in these tests gets near it
    return s;
}
} // namespace

TEST ("mix: Sum adds each group with its gain, Watch only measures")
{
    MixBus bus;
    bus.prepare (sr, 512);
    const int n = 96000, lat = bus.getLatencySamples(); // long enough for the 300 ms meters to settle
    // Bass on 5/6 (group 1), guitars on 7/8 (group 2), nothing on the main input.
    const auto bass = sine (110.0, sr, n, 0.2f), gtr = sine (1000.0, sr, n, 0.1f), zero = std::vector<float> ((size_t) n, 0.0f);
    std::vector<std::vector<float>> groups { zero, zero, bass, bass, gtr, gtr };

    auto s = quietSettings();
    s.groupDb = { 0.0f, 0.0f, -6.0f, 0.0f };
    auto l = zero, r = zero;
    runBus (bus, l, r, groups, s);
    INFO ("bass " << tone (l, 110.0, sr, 12000) << ", guitars " << tone (l, 1000.0, sr, 12000));
    CHECK_NEAR (tone (l, 110.0, sr, 12000), 0.2, 0.005);
    CHECK_NEAR (tone (r, 1000.0, sr, 12000), 0.1 * dbToGain (-6.0f), 0.004);
    CHECK_NEAR (l[(size_t) (n - 1)], bass[(size_t) (n - 1 - lat)] + 0.5f * gtr[(size_t) (n - 1 - lat)], 1.0e-3);

    // The meters see each group after its gain: a sine of 0.2 is -17 dB RMS.
    CHECK_NEAR (bus.levelDb[2].load(), gainToDb (0.2f / std::sqrt (2.0f)), 0.3);
    CHECK_NEAR (bus.levelDb[3].load(), gainToDb (0.05f / std::sqrt (2.0f)), 0.3);
    CHECK_LT (bus.levelDb[1].load(), -90.0f);
    CHECK (bus.groupChannelsSeen.load() == 6);

    // Watch: the groups stay out of the output and their gains do nothing to the meters.
    s.sum = false;
    bus.reset();
    auto main = sine (440.0, sr, n, 0.3f), mainR = main;
    const auto main0 = main;
    runBus (bus, main, mainR, groups, s);
    CHECK_NEAR (tone (main, 110.0, sr, 12000), 0.0, 1.0e-3);
    CHECK_NEAR (main[(size_t) (n - 1)], main0[(size_t) (n - 1 - lat)], 1.0e-4);
    CHECK_NEAR (bus.levelDb[3].load(), gainToDb (0.1f / std::sqrt (2.0f)), 0.3);
}

TEST ("mix: tilt brightens or darkens around 1 kHz, the limiter holds the ceiling")
{
    for (float tiltDb : { 4.0f, -4.0f })
    {
        MixBus bus;
        bus.prepare (sr, 512);
        auto s = quietSettings();
        s.tiltDb = tiltDb;
        auto lo = sine (60.0, sr, 24000, 0.1f), hi = sine (12000.0, sr, 24000, 0.1f), loR = lo, hiR = hi;
        runBus (bus, lo, loR, {}, s);
        bus.reset();
        runBus (bus, hi, hiR, {}, s);
        const float loDb = db (tone (lo, 60.0, sr, 12000) / 0.1f), hiDb = db (tone (hi, 12000.0, sr, 12000) / 0.1f);
        INFO ("tilt " << tiltDb << ": 60 Hz " << loDb << " dB, 12 kHz " << hiDb << " dB");
        CHECK_NEAR (hiDb - loDb, tiltDb, 0.6);
        CHECK_NEAR (hiDb, 0.5f * tiltDb, 0.4);
    }

    MixBus bus;
    bus.prepare (sr, 512);
    MixBus::Settings s;
    s.inputDb = 12.0f;
    s.ceilingDb = -1.0f;
    auto l = sine (90.0, sr, 24000, 0.7f), r = l;
    const auto drums = sine (200.0, sr, 24000, 0.8f);
    runBus (bus, l, r, { drums, drums }, s);
    float peak = 0.0f;
    for (size_t i = 0; i < l.size(); ++i)
        peak = std::max ({ peak, std::abs (l[i]), std::abs (r[i]) });
    CHECK_LT (peak, dbToGain (-1.0f) + 1.0e-4f);
    CHECK_LT (bus.getReduction(), -6.0f);
    CHECK (finite (l.data(), (int) l.size()));
}

TEST ("mix: clashes are where two groups are about as loud, never in quiet tails")
{
    constexpr int bands = 8;
    std::array<std::array<float, bands>, MixLanes::count> db {};
    for (auto& lane : db)
        lane.fill (-110.0f);
    // Bass loud in the lows, close to the guitars at band 2; guitars and vox closer still at band 5, guitars well above
    // vox at band 6; at band 7 both close but quiet (the vox 32 dB under the loudest point).
    db[2] = { -20, -18, -30, -60, -70, -80, -90, -100 };
    db[3] = { -60, -50, -32, -28, -26, -24, -20, -40 };
    db[4] = { -90, -80, -60, -50, -40, -25, -34, -50 };
    const std::array<bool, MixLanes::count> present { false, false, true, true, true };
    const auto c = MixClashes<bands>::find (db, present);
    CHECK (c.worstBand == 5);
    CHECK (c.first[5] == 3 && c.second[5] == 4);
    CHECK_GT (c.amount[5], 0.9f);
    CHECK_LT (c.amount[6], 0.3f);  // 14 dB apart
    CHECK_NEAR (c.amount[2], 1.0f - 2.0f / 12.0f, 1.0e-4); // bass and guitars 2 dB apart
    CHECK_LT (c.amount[7], 1.0e-4f); // too quiet to count
    CHECK_LT (c.amount[0], 1.0e-4f); // the guitars 40 dB under the bass

    // One lane alone never clashes.
    const std::array<bool, MixLanes::count> one { false, false, true, false, false };
    CHECK (MixClashes<bands>::find (db, one).worstBand == -1);
}

TEST ("mix plugin: the group buses come in on channels 3-10")
{
    ModuleProcessor p (std::make_unique<MixModule>());
    auto layout = p.getBusesLayout();
    CHECK (layout.inputBuses.size() == 2);
    layout.inputBuses.getReference (1) = juce::AudioChannelSet::discreteChannels (8);
    CHECK (p.setBusesLayout (layout));
    setParam (p.getState(), MixModule::ids::ceiling, 0.0f);
    setParam (p.getState(), MixModule::ids::vox, -6.0f);
    p.prepareToPlay (sr, 512);
    const int lat = p.getLatencySamples();
    CHECK (lat > 0);

    // Vox on 9/10 only, then read the output once the latency has passed.
    juce::AudioBuffer<float> buffer (10, 512);
    juce::MidiBuffer midi;
    const auto vox = sine (500.0, sr, 512 * 40, 0.2f);
    std::vector<float> out;
    for (int k = 0; k < 40; ++k)
    {
        buffer.clear();
        for (int c : { 8, 9 })
            buffer.copyFrom (c, 0, vox.data() + k * 512, 512);
        p.processBlock (buffer, midi);
        out.insert (out.end(), buffer.getReadPointer (0), buffer.getReadPointer (0) + 512);
    }
    CHECK_NEAR (tone (out, 500.0, sr, 10240), 0.1, 0.003);
    CHECK_NEAR (out.back(), 0.5f * vox[vox.size() - 1 - (size_t) lat], 1.0e-3);
    auto& mix = dynamic_cast<MixModule&> (p.getModule());
    CHECK (mix.getBus().groupChannelsSeen.load() == 8);
    CHECK_GT (mix.getBus().levelDb[4].load(), -25.0f);
}

TEST ("mix plugin: the page with four groups routed")
{
    const auto shotDir = juce::SystemStats::getEnvironmentVariable ("AMPSTACK_SCREENSHOT", {});
    ModuleProcessor p (std::make_unique<MixModule>());
    auto layout = p.getBusesLayout();
    layout.inputBuses.getReference (1) = juce::AudioChannelSet::discreteChannels (8);
    CHECK (p.setBusesLayout (layout));
    p.prepareToPlay (sr, 512);
    std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());

    // Rough stand-ins: noise hits for the drums, a low note with a few harmonics for the bass, a chord of harmonics
    // for the guitars and a sung vowel for the vox, the last two sharing the 1-3 kHz area.
    juce::Random rng (7);
    auto harmonics = [] (double f0, int count, double t, float level, float tilt) {
        double v = 0.0;
        for (int h = 1; h <= count; ++h)
            v += std::pow ((double) tilt, h - 1) * std::sin (2.0 * std::numbers::pi * f0 * h * t);
        return level * (float) v;
    };
    juce::AudioBuffer<float> buffer (10, 512);
    juce::MidiBuffer midi;
    for (int k = 0; k < 160; ++k)
    {
        for (int i = 0; i < 512; ++i)
        {
            const int n = k * 512 + i;
            const double t = n / sr;
            const float hit = std::exp (-(float) (n % 12000) / 1500.0f);
            const float drums = 0.5f * hit * (rng.nextFloat() * 2.0f - 1.0f) + 0.6f * hit * (float) std::sin (2.0 * std::numbers::pi * 55.0 * t);
            const float bass = harmonics (82.4, 6, t, 0.25f, 0.5f);
            const float gtr = harmonics (196.0, 20, t, 0.08f, 0.85f) + harmonics (293.7, 16, t, 0.06f, 0.85f);
            const float vox = harmonics (220.0, 14, t, 0.1f, 0.8f) * (0.6f + 0.4f * (float) std::sin (2.0 * std::numbers::pi * 5.0 * t));
            const float rest = harmonics (523.3, 4, t, 0.03f, 0.5f);
            const float values[10] { rest, rest, drums, drums, bass, bass, gtr, 0.9f * gtr, vox, vox };
            for (int c = 0; c < 10; ++c)
                buffer.setSample (c, i, values[c]);
        }
        p.processBlock (buffer, midi);
        if (k % 4 == 0)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (8);
    }
    juce::MessageManager::getInstance()->runDispatchLoopUntil (80);
    auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
    CHECK (image.isValid());
    auto& bus = dynamic_cast<MixModule&> (p.getModule()).getBus();
    for (int l = 0; l < MixLanes::count; ++l)
        CHECK_GT (bus.levelDb[(size_t) l].load(), -50.0f);
    if (shotDir.isNotEmpty())
    {
        const auto file = juce::File (shotDir).getChildFile ("Diesl-Mix-groups.png");
        file.deleteFile();
        juce::FileOutputStream stream (file);
        juce::PNGImageFormat().writeImageToStream (image, stream);
    }
}
