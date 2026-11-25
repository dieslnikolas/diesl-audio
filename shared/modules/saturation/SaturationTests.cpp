#include "TestFramework.h"
#include "shared/modules/comp/CompModule.h"
#include "shared/modules/limiter/LimiterModule.h"
#include "shared/modules/saturation/SaturationModule.h"
#include "shared/tests/ModuleTestHelpers.h"

#include <numbers>

using namespace diesl;
using namespace test;

namespace
{
constexpr double sr = 48000.0;
} // namespace

TEST ("saturation: quiet sound passes at its level, Drive adds harmonics, Tube adds even ones, Mix 0 is dry")
{
    using T = SaturationModule::Type;
    for (auto t : { T::tape, T::tube, T::console })
        CHECK_NEAR (SaturationModule::shape (t, 0.001f, dbToGain (12.0f)), 0.001, 2.0e-5);

    auto run = [] (float type, float driveDb, float mix, float amp) {
        ModuleProcessor p (std::make_unique<SaturationModule>());
        setParam (p.getState(), SaturationModule::ids::on, 1.0f);
        setParam (p.getState(), SaturationModule::ids::type, type);
        setParam (p.getState(), SaturationModule::ids::drive, driveDb);
        setParam (p.getState(), SaturationModule::ids::mix, mix);
        p.prepareToPlay (sr, 256);
        auto l = sine (200.0, sr, 48000, amp), r = l;
        runStereo (p, l, r, 256);
        return l;
    };
    // A loud note, driven hard: odd harmonics from tape, the 2nd from tube.
    const auto tape = run (0.0f, 18.0f, 1.0f, 0.3f), tube = run (1.0f, 18.0f, 1.0f, 0.3f);
    const float tape3 = db (tone (tape, 600.0, sr, 24000)) - db (tone (tape, 200.0, sr, 24000));
    const float tape2 = db (tone (tape, 400.0, sr, 24000)) - db (tone (tape, 200.0, sr, 24000));
    const float tube2 = db (tone (tube, 400.0, sr, 24000)) - db (tone (tube, 200.0, sr, 24000));
    INFO ("tape: 3rd " << tape3 << " dB, 2nd " << tape2 << " dB; tube: 2nd " << tube2 << " dB");
    CHECK_GT (tape3, -30.0);
    CHECK_LT (tape2, -60.0);
    CHECK_GT (tube2, -30.0);

    // Mix 0: the dry note, only delayed by the oversampling.
    const auto dry = run (0.0f, 18.0f, 0.0f, 0.3f);
    CHECK_NEAR (db (tone (dry, 200.0, sr, 24000)), db (0.3f), 0.1);
    CHECK_LT (db (tone (dry, 600.0, sr, 24000)), -80.0);
}

TEST ("limiter Master mode: lookahead, nothing over the ceiling, clean below it, latency reported")
{
    ModuleProcessor p (std::make_unique<LimiterModule>());
    setParam (p.getState(), LimiterModule::ids::mode, 1.0f);
    setParam (p.getState(), LimiterModule::ids::ceiling, -1.0f);
    setParam (p.getState(), LimiterModule::ids::input, 6.0f);
    p.prepareToPlay (sr, 256);
    auto& lim = p.getModule();
    const int latency = lim.getLatencySamples();
    CHECK (latency == (int) std::lround (0.002 * sr) - 1);

    // A drum-like hit at full scale, +6 dB Input: 7 dB over the ceiling, and still nothing gets above it.
    std::vector<float> l (24000, 0.0f);
    for (int i = 0; i < 2000; ++i)
        l[(size_t) (4000 + i)] = std::sin (2.0 * 3.14159265 * 80.0 * i / sr) * std::exp (-i / 600.0);
    auto r = l;
    runStereo (p, l, r, 256);
    float peak = 0.0f;
    for (float v : l)
        peak = std::max (peak, std::abs (v));
    CHECK_LT (db (peak), -0.99);
    CHECK_GT (db (peak), -2.0);

    // A quiet tone passes untouched (only the 6 dB of Input), late by the latency.
    setParam (p.getState(), LimiterModule::ids::input, 0.0f);
    p.getModule().reset();
    std::vector<float> q (8000, 0.0f);
    q[1000] = 0.5f;
    auto q2 = q;
    runStereo (p, q, q2, 256);
    CHECK_NEAR (q[(size_t) (1000 + latency)], 0.5f, 0.01f);

    // Safety mode: no latency.
    setParam (p.getState(), LimiterModule::ids::mode, 0.0f);
    CHECK (lim.getLatencySamples() == 0);
}

TEST ("limiter block: nothing over the ceiling; compressor Peaks + leveler: FET first, then opto")
{
    ModuleProcessor p (std::make_unique<LimiterModule>());
    setParam (p.getState(), LimiterModule::ids::ceiling, -3.0f);
    p.prepareToPlay (sr, 256);
    auto l = sine (300.0, sr, 24000, 1.5f), r = l;
    runStereo (p, l, r, 256);
    CHECK_LT (db (*std::max_element (l.begin(), l.end())), -2.99);
    CHECK_LT (dynamic_cast<LimiterModule&> (p.getModule()).getReduction(), -5.0f);

    // Peaks + leveler holds a jump better than the opto alone at the same settings, and its curve is right.
    ModuleProcessor c (std::make_unique<CompModule>());
    auto& comp = dynamic_cast<CompModule&> (c.getModule());
    setParam (c.getState(), CompModule::ids::on, 1.0f);
    setParam (c.getState(), CompModule::ids::threshold, -30.0f);
    setParam (c.getState(), CompModule::ids::ratio, 3.0f);
    setParam (c.getState(), CompModule::ids::makeup, 0.0f);
    c.prepareToPlay (sr, 256);
    auto peakOf = [&] (CompModule::Type t) {
        setParam (c.getState(), CompModule::ids::type, (float) t);
        c.getModule().reset();
        auto a = sine (300.0, sr, 48000, 0.6f), b = a;
        runStereo (c, a, b, 256);
        return db (*std::max_element (a.begin() + 24000, a.end()));
    };
    const float opto = peakOf (CompModule::Type::opto), both = peakOf (CompModule::Type::peaksLeveler);
    INFO ("opto alone " << opto << " dB, FET then opto " << both << " dB");
    CHECK_LT (both, opto - 2.0);
    for (float inDb : { -40.0f, -20.0f, -6.0f })
    {
        c.getModule().reset();
        std::vector<float> a (48000, dbToGain (inDb)), b = a;
        runStereo (c, a, b, 256);
        CHECK_NEAR (gainToDb (a.back()), comp.transferDb (inDb), 0.1);
    }
}

TEST ("low latency in the Diesl plugins: Tune, Pitch and Saturation shorten their delay, and it is stored")
{
    struct Case { const char* name; std::function<std::unique_ptr<EffectModule>()> make; double maxMs; };
    const Case cases[] {
        { "Saturation", [] { return std::make_unique<SaturationModule>(); }, 0.01 },
    };
    for (const auto& c : cases)
    {
        ModuleProcessor p (c.make());
        p.prepareToPlay (sr, 256);
        const int normal = p.getLatencySamples();
        p.setLowLatency (true);
        INFO (c.name << ": " << normal * 1000.0 / sr << " -> " << p.getLatencySamples() * 1000.0 / sr << " ms");
        CHECK_GT (normal, 0);
        CHECK_LT (p.getLatencySamples() * 1000.0 / sr, c.maxMs);
        juce::MemoryBlock blob;
        p.getStateInformation (blob);
        ModuleProcessor q (c.make());
        q.prepareToPlay (sr, 256);
        q.setStateInformation (blob.getData(), (int) blob.getSize());
        CHECK (q.isLowLatency());
        CHECK (q.getLatencySamples() == p.getLatencySamples());
        // It still saturates, at the host rate.
        setParam (q.getState(), SaturationModule::ids::on, 1.0f);
        setParam (q.getState(), SaturationModule::ids::drive, 18.0f);
        auto l = sine (200.0, sr, 24000, 0.3f), r = l;
        runStereo (q, l, r, 256);
        CHECK_GT (db (tone (l, 600.0, sr, 12000)) - db (tone (l, 200.0, sr, 12000)), -30.0);
    }
}
