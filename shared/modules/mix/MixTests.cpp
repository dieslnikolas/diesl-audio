#include "TestFramework.h"
#include "shared/modules/mix/MixModule.h"
#include "shared/tests/ModuleTestHelpers.h"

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
} // namespace

TEST ("mix: each group is added with its gain")
{
    MixBus bus;
    bus.prepare (sr, 512);
    const int n = 96000, lat = bus.getLatencySamples(); // long enough for the 300 ms meters to settle
    // Bass on 5/6 (group 1), guitars on 7/8 (group 2), nothing on the main input.
    const auto bass = sine (110.0, sr, n, 0.2f), gtr = sine (1000.0, sr, n, 0.1f), zero = std::vector<float> ((size_t) n, 0.0f);
    std::vector<std::vector<float>> groups { zero, zero, bass, bass, gtr, gtr };

    MixBus::Settings s;
    s.ceilingDb = 0.0f; // nothing here gets near it
    s.groupDb = { 0.0f, 0.0f, -6.0f, 0.0f };
    auto l = zero, r = zero;
    runBus (bus, l, r, groups, s);
    CHECK_NEAR (tone (l, 110.0, sr, 12000), 0.2, 0.005);
    CHECK_NEAR (tone (r, 1000.0, sr, 12000), 0.1 * dbToGain (-6.0f), 0.004);
    CHECK_NEAR (l[(size_t) (n - 1)], bass[(size_t) (n - 1 - lat)] + 0.5f * gtr[(size_t) (n - 1 - lat)], 1.0e-3);

    // The meters see each group after its gain: a sine of 0.2 is -17 dB RMS.
    CHECK_NEAR (bus.levelDb[2].load(), gainToDb (0.2f / std::sqrt (2.0f)), 0.3);
    CHECK_NEAR (bus.levelDb[3].load(), gainToDb (0.05f / std::sqrt (2.0f)), 0.3);
    CHECK_LT (bus.levelDb[1].load(), -90.0f);
    CHECK (bus.groupChannelsSeen.load() == 6);
}

TEST ("mix: the limiter holds the ceiling")
{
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

TEST ("mix: a tilt lifts one end and lowers the other, around 1 kHz")
{
    MixTone t;
    t.prepare (sr);
    CHECK (t.isFlat());
    t.set (6.0f, 1000.0f, 0.0f);
    CHECK (! t.isFlat());
    CHECK_NEAR (t.magnitudeDb (1000.0), 0.0, 0.1);
    CHECK_NEAR (t.magnitudeDb (30.0), -3.0, 0.3);
    CHECK_NEAR (t.magnitudeDb (16000.0), 3.0, 0.3);
    CHECK_LT (t.magnitudeDb (200.0), -1.0);
    CHECK_GT (t.magnitudeDb (5000.0), 1.0);
    t.set (0.0f, 1000.0f, 0.0f);
    CHECK (t.isFlat());

    // The dip: a bell cut at its frequency, the rest left alone.
    t.set (0.0f, 2500.0f, -6.0f);
    CHECK_NEAR (t.magnitudeDb (2500.0), -6.0, 0.05);
    CHECK_GT (t.magnitudeDb (250.0), -0.5);
    CHECK_GT (t.magnitudeDb (15000.0), -0.5);
}

TEST ("mix: group tilts, the mix tilt and the dip change the sound where they should")
{
    const int n = 48000;
    const auto zero = std::vector<float> ((size_t) n, 0.0f);
    // Guitars (group 2) and vox (group 3) both play a low and a high tone; the main input a low and a high tone too.
    std::vector<float> both ((size_t) n);
    const auto lo = sine (150.0, sr, n, 0.1f), hi = sine (2500.0, sr, n, 0.1f);
    for (size_t i = 0; i < both.size(); ++i)
        both[i] = lo[i] + hi[i];

    const auto render = [&] (const MixBus::Settings& s, bool main, int group)
    {
        MixBus bus;
        bus.prepare (sr, 512);
        std::vector<std::vector<float>> groups (8, zero);
        if (group >= 0)
            groups[(size_t) (2 * group)] = groups[(size_t) (2 * group + 1)] = both;
        auto l = main ? both : zero, r = l;
        runBus (bus, l, r, groups, s);
        return std::pair { tone (l, 150.0, sr, 12000), tone (l, 2500.0, sr, 12000) };
    };
    MixBus::Settings flat;
    flat.ceilingDb = 0.0f;
    const auto [lo0, hi0] = render (flat, false, 2);
    CHECK_NEAR (lo0, 0.1, 0.003);
    CHECK_NEAR (hi0, 0.1, 0.003);

    // Guitars tilted down: darker, the vox untouched.
    auto s = flat;
    s.groupTiltDb[2] = -6.0f;
    const auto [loG, hiG] = render (s, false, 2);
    CHECK_GT (gainToDb ((float) loG), gainToDb (0.1f) + 1.0f);
    CHECK_LT (gainToDb ((float) hiG), gainToDb (0.1f) - 1.0f);
    const auto [loV, hiV] = render (s, false, 3);
    CHECK_NEAR (loV, 0.1, 0.003);
    CHECK_NEAR (hiV, 0.1, 0.003);

    // The dip on the guitars at 2.5 kHz: their high tone 6 dB down, the low one and the vox as they were.
    s = flat;
    s.dipGroup = 2;
    s.dipHz = 2500.0f;
    s.dipDb = -6.0f;
    const auto [loD, hiD] = render (s, false, 2);
    CHECK_NEAR (gainToDb ((float) hiD), gainToDb (0.1f) - 6.0f, 0.3);
    CHECK_NEAR (loD, 0.1, 0.003);
    const auto [loDv, hiDv] = render (s, false, 3);
    CHECK_NEAR (hiDv, 0.1, 0.003);

    // The mix tilt works on everything, the main input too.
    s = flat;
    s.tiltDb = 4.0f;
    const auto [loM, hiM] = render (s, true, -1);
    CHECK_LT (gainToDb ((float) loM), gainToDb (0.1f) - 0.7f);
    CHECK_GT (gainToDb ((float) hiM), gainToDb (0.1f) + 0.7f);
}

TEST ("mix: the dip goes to the group that should give way")
{
    constexpr int bands = 4;
    std::array<std::array<float, bands>, MixLanes::count> db {};
    for (auto& lane : db)
        lane.fill (-110.0f);
    db[0] = { -22, -110, -110, -110 }; // the rest, just under the drums in band 0
    db[1] = { -20, -110, -110, -110 };
    db[3] = { -110, -20, -110, -110 }; // guitars over the vox in band 1
    db[4] = { -110, -21, -110, -110 };
    const auto c = MixClashes<bands>::find (db, { true, true, false, true, true });
    CHECK (c.groupToDip (1) == 3); // the vox are the quieter: lane 4, group 3
    CHECK (c.groupToDip (0) == 0); // the quieter is the rest, which has no dip: the drums give way
    CHECK (c.groupToDip (-1) == -1);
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

TEST ("mix tags: tagged instances are listed per group and get their group's gain")
{
    InstanceRegistry registry { juce::File() };
    std::array<float, InstanceRegistry::bands> flat {};
    flat.fill (-40.0f);
    auto kick = registry.claim ("Diesl Comp", "Kick", InstanceRegistry::drums);
    auto snare = registry.claim ("Diesl EQ", "Snare", InstanceRegistry::drums);
    auto vox = registry.claim ("VoxStack", "Lead vox", InstanceRegistry::vox);
    auto loose = registry.claim ("Diesl Delay", "Throw", InstanceRegistry::none);
    auto otherMix = registry.claim ("Diesl Mix", "Master", InstanceRegistry::bass);
    for (auto* h : { kick.get(), snare.get(), vox.get(), loose.get(), otherMix.get() })
        h->publish (-20.0f, flat.data());

    MixTags tags (registry);
    tags.update ({ -6.0f, 0.0f, 0.0f, 2.0f }, true);
    CHECK (tags.trackCount() == 3);
    CHECK (tags.lane (0).tracks.size() == 2);
    CHECK (tags.lane (0).tracks[0].name == "Kick");
    CHECK (tags.lane (1).tracks.empty()); // another Diesl Mix is never a track
    CHECK (tags.lane (3).tracks.size() == 1 && tags.lane (3).tracks[0].plugin == "VoxStack");
    // Two tracks at -20 dB are a group at -17 dB, their spectra summed the same way.
    CHECK_NEAR (tags.lane (0).levelDb, -20.0f + 10.0f * std::log10 (2.0f), 0.01);
    CHECK_NEAR (tags.lane (0).spectrumDb[5], -40.0f + 10.0f * std::log10 (2.0f), 0.01);
    CHECK_NEAR (tags.lane (3).levelDb, -20.0f, 0.01);
    CHECK_LT (tags.lane (2).levelDb, -90.0f);

    InstanceRegistry::Posted c;
    CHECK (kick->takeCommand (c) && c.type == InstanceRegistry::Command::gainDb);
    CHECK_NEAR (c.value, -6.0f, 1.0e-6);
    CHECK (snare->takeCommand (c) && c.value == -6.0f);
    CHECK (vox->takeCommand (c) && c.value == 2.0f);
    CHECK (! loose->takeCommand (c));
    CHECK (! otherMix->takeCommand (c));

    // Nothing new while nothing changes; a changed gain goes out at once.
    tags.update ({ -6.0f, 0.0f, 0.0f, 2.0f }, true);
    CHECK (! kick->takeCommand (c));
    tags.update ({ -3.0f, 0.0f, 0.0f, 2.0f }, true);
    CHECK (kick->takeCommand (c) && c.value == -3.0f);
    CHECK (! vox->takeCommand (c));

    // A track moved out of the group gets 0 dB back and leaves the list.
    snare->takeCommand (c);
    snare->setGroup (InstanceRegistry::none);
    tags.update ({ -3.0f, 0.0f, 0.0f, 2.0f }, true);
    CHECK (tags.lane (0).tracks.size() == 1);
    CHECK (snare->takeCommand (c) && c.value == 0.0f);

    // The gains are posted again now and then (a new instance may have taken over a slot).
    bool resent = false;
    for (int t = 0; t < MixTags::resendTicks && ! resent; ++t)
    {
        tags.update ({ -3.0f, 0.0f, 0.0f, 2.0f }, true);
        resent = kick->takeCommand (c) && c.value == -3.0f;
    }
    CHECK (resent);

    // Steering off (the buses again, or the plugin off): every steered track back at 0 dB, still listed.
    tags.update ({ -3.0f, 0.0f, 0.0f, 2.0f }, false);
    CHECK (kick->takeCommand (c) && c.value == 0.0f);
    CHECK (vox->takeCommand (c) && c.value == 0.0f);
    CHECK (tags.trackCount() == 2);

    // And when the Mix goes away.
    tags.update ({ -3.0f, 0.0f, 0.0f, 2.0f }, true);
    kick->takeCommand (c);
    tags.release();
    CHECK (kick->takeCommand (c) && c.value == 0.0f);
}

TEST ("mix tags: the registry's bands spread over the page's points")
{
    std::array<float, InstanceRegistry::bands> in {};
    for (int b = 0; b < InstanceRegistry::bands; ++b)
        in[(size_t) b] = -10.0f * (float) b;
    std::array<float, 48> out {};
    MixTags::resample (in, out);
    CHECK_NEAR (out[1], in[0], 1.0e-4);   // point 1 is the middle of band 0
    CHECK_NEAR (out[4], in[1], 1.0e-4);
    CHECK_NEAR (out[46], in[15], 1.0e-4);
    CHECK_NEAR (out[0], in[0], 1.0e-4);   // clamped at the ends
    CHECK_NEAR (out[47], in[15], 1.0e-4);
    CHECK_NEAR (out[2], -10.0f / 3.0f, 1.0e-4);
}

TEST ("mix plugin: with tagged tracks the group gains go to the tracks, not the buses")
{
    InstanceRegistry registry { juce::File() };
    auto bass = registry.claim ("BassStack", "Bass DI", InstanceRegistry::bass);
    bass->publish (-18.0f);

    ModuleProcessor p (std::make_unique<MixModule> (registry));
    auto& mix = dynamic_cast<MixModule&> (p.getModule());
    auto layout = p.getBusesLayout();
    layout.inputBuses.getReference (1) = juce::AudioChannelSet::discreteChannels (8);
    CHECK (p.setBusesLayout (layout));
    setParam (p.getState(), MixModule::ids::ceiling, 0.0f);
    setParam (p.getState(), MixModule::ids::bass, -6.0f);
    setParam (p.getState(), MixModule::ids::bassTilt, -6.0f);

    // From the buses (the default): the tag is listed but gets nothing.
    InstanceRegistry::Posted c;
    mix.tick();
    CHECK (! mix.usesTags());
    CHECK (mix.getTags().lane (1).tracks.size() == 1);
    CHECK (! bass->takeCommand (c));

    setParam (p.getState(), MixModule::ids::source, 1.0f);
    mix.tick();
    CHECK (mix.usesTags());
    CHECK (bass->takeCommand (c) && c.type == InstanceRegistry::Command::gainDb);
    CHECK_NEAR (c.value, -6.0f, 1.0e-4); // as the knob snaps it

    // Something still on 5/6 is summed as it is: no gain, no tilt twice.
    p.prepareToPlay (sr, 512);
    juce::AudioBuffer<float> buffer (10, 512);
    juce::MidiBuffer midi;
    const auto low = sine (110.0, sr, 512 * 40, 0.2f);
    std::vector<float> out;
    for (int k = 0; k < 40; ++k)
    {
        buffer.clear();
        for (int ch : { 4, 5 })
            buffer.copyFrom (ch, 0, low.data() + k * 512, 512);
        p.processBlock (buffer, midi);
        out.insert (out.end(), buffer.getReadPointer (0), buffer.getReadPointer (0) + 512);
    }
    CHECK_NEAR (tone (out, 110.0, sr, 10240), 0.2, 0.004);

    // The plugin off: the track gets 0 dB back.
    setParam (p.getState(), MixModule::ids::on, 0.0f);
    mix.tick();
    CHECK (bass->takeCommand (c) && c.value == 0.0f);
}

TEST ("mix plugin: with tagged tracks the page lists them per group")
{
    InstanceRegistry registry { juce::File() };
    // A rough spectrum per track: a bump at `hz`, `width` octaves wide, `top` dB high.
    const auto shape = [] (double hz, double width, float top) {
        std::array<float, InstanceRegistry::bands> db {};
        for (int b = 0; b < InstanceRegistry::bands; ++b)
        {
            const double fc = 20.0 * std::pow (1000.0, (b + 0.5) / InstanceRegistry::bands);
            db[(size_t) b] = top - (float) (6.0 * std::pow (std::log2 (fc / hz) / width, 2));
        }
        return db;
    };
    struct Row { const char* plugin; const char* name; int group; float level; std::array<float, InstanceRegistry::bands> db; };
    const std::vector<Row> rows {
        { "Diesl Drum Bus", "Kick", InstanceRegistry::drums, -16.0f, shape (60.0, 0.6, -30.0f) },
        { "Diesl Comp", "Snare", InstanceRegistry::drums, -19.0f, shape (6000.0, 0.8, -40.0f) },
        { "BassStack", "Bass DI", InstanceRegistry::bass, -18.0f, shape (120.0, 0.6, -34.0f) },
        { "Diesl EQ", "Gtr L", InstanceRegistry::guitars, -21.0f, shape (700.0, 0.8, -38.0f) },
        { "Diesl EQ", "Gtr R", InstanceRegistry::guitars, -21.0f, shape (800.0, 0.8, -38.0f) },
        { "VoxStack", "Lead vox", InstanceRegistry::vox, -17.0f, shape (2000.0, 0.7, -35.0f) },
    };
    std::vector<std::unique_ptr<InstanceRegistry::Handle>> handles;
    for (auto& row : rows)
    {
        handles.push_back (registry.claim (row.plugin, row.name, row.group));
        handles.back()->publish (row.level, row.db.data());
    }

    ModuleProcessor p (std::make_unique<MixModule> (registry));
    setParam (p.getState(), MixModule::ids::source, 1.0f);
    setParam (p.getState(), MixModule::ids::guitars, -2.0f);
    p.prepareToPlay (sr, 512);
    std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
    juce::MessageManager::getInstance()->runDispatchLoopUntil (600);
    auto& mix = dynamic_cast<MixModule&> (p.getModule());
    CHECK (mix.getTags().trackCount() == 6);
    CHECK (mix.getTags().lane (2).tracks.size() == 2);
    auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
    CHECK (image.isValid());
    if (const auto shotDir = juce::SystemStats::getEnvironmentVariable ("AMPSTACK_SCREENSHOT", {}); shotDir.isNotEmpty())
    {
        const auto file = juce::File (shotDir).getChildFile ("Diesl-Mix-tagged.png");
        file.deleteFile();
        juce::FileOutputStream stream (file);
        juce::PNGImageFormat().writeImageToStream (image, stream);
    }
}
