// Diesl Chorus, Bitcrush and Tape (#38): what each does on its own.
#include "TestFramework.h"
#include "shared/modules/bitcrush/BitcrushModule.h"
#include "shared/modules/chorus/ChorusModule.h"
#include "shared/modules/tape/TapeModule.h"
#include "shared/tests/ModuleTestHelpers.h"

using namespace diesl;
using namespace test;

namespace
{
constexpr double sr = 48000.0;

std::vector<float> tone (double hz, int n, float amp)
{
    std::vector<float> v ((size_t) n);
    for (int i = 0; i < n; ++i)
        v[(size_t) i] = amp * (float) std::sin (2.0 * 3.14159265358979 * hz * i / sr);
    return v;
}

float rmsDb (const std::vector<float>& v, int from)
{
    double s = 0.0;
    for (size_t i = (size_t) from; i < v.size(); ++i)
        s += v[i] * v[i];
    return (float) (10.0 * std::log10 (s / (double) (v.size() - (size_t) from) + 1.0e-20));
}
} // namespace

TEST ("chorus: Mix 0 passes the sound untouched; with Mix the sides move against each other")
{
    ModuleProcessor p (std::make_unique<ChorusModule>());
    setParam (p.getState(), ChorusModule::ids::mix, 0.0f);
    p.prepareToPlay (sr, 256);
    auto l = tone (440.0, 24000, 0.5f), r = l;
    const auto in = l;
    runStereo (p, l, r, 256);
    float maxDiff = 0.0f;
    for (size_t i = 0; i < l.size(); ++i)
        maxDiff = std::max (maxDiff, std::abs (l[i] - in[i]));
    CHECK_LT (maxDiff, 1.0e-6f);

    setParam (p.getState(), ChorusModule::ids::mix, 0.5f);
    setParam (p.getState(), ChorusModule::ids::rate, 2.0f);
    p.getModule().reset();
    l = in;
    r = in;
    runStereo (p, l, r, 256);
    float sideDiff = 0.0f;
    for (size_t i = 4800; i < l.size(); ++i)
        sideDiff = std::max (sideDiff, std::abs (l[i] - r[i]));
    INFO ("largest left / right difference " << sideDiff);
    CHECK_GT (sideDiff, 0.05f);
}

TEST ("bitcrush: Bits gives that many steps, Rate holds the samples")
{
    ModuleProcessor p (std::make_unique<BitcrushModule>());
    setParam (p.getState(), BitcrushModule::ids::bits, 4.0f);
    setParam (p.getState(), BitcrushModule::ids::rate, 48000.0f);
    setParam (p.getState(), BitcrushModule::ids::tone, 20000.0f);
    setParam (p.getState(), BitcrushModule::ids::mix, 1.0f);
    p.prepareToPlay (sr, 256);
    auto l = tone (220.0, 9600, 0.9f), r = l;
    runStereo (p, l, r, 256);
    std::set<int> levels;
    for (float v : l)
    {
        CHECK_NEAR (v * 8.0f, std::round (v * 8.0f), 1.0e-4f); // 4 bit: steps of 1/8
        levels.insert ((int) std::round (v * 8.0f));
    }
    CHECK (levels.size() <= 17);

    setParam (p.getState(), BitcrushModule::ids::bits, 16.0f);
    setParam (p.getState(), BitcrushModule::ids::rate, 4000.0f);
    p.getModule().reset();
    l = tone (220.0, 9600, 0.9f);
    r = l;
    runStereo (p, l, r, 256);
    int changes = 0;
    for (size_t i = 1; i < l.size(); ++i)
        changes += l[i] != l[i - 1] ? 1 : 0;
    INFO ("value changes at 4 kHz: " << changes << " (one per 12 samples is 800)");
    CHECK_LT (changes, 820);
    CHECK_GT (changes, 780);
}

TEST ("tape: at rest a delayed copy, Hiss plays in silence, Wow moves the pitch, Warmth lifts the lows, Crackle clicks")
{
    ModuleProcessor p (std::make_unique<TapeModule>());
    auto& s = p.getState();
    for (auto id : { TapeModule::ids::drive, TapeModule::ids::wow, TapeModule::ids::flutter, TapeModule::ids::hiss, TapeModule::ids::age,
                     TapeModule::ids::warmth, TapeModule::ids::crackle })
        setParam (s, id, 0.0f);
    p.prepareToPlay (sr, 256);
    const int latency = p.getModule().getLatencySamples();
    CHECK (latency == p.getLatencySamples());
    auto l = tone (1000.0, 24000, 0.5f), r = l;
    const auto in = l;
    runStereo (p, l, r, 256);
    float maxErr = 0.0f;
    for (size_t i = 4800; i < l.size(); ++i)
        maxErr = std::max (maxErr, std::abs (l[i] - in[i - (size_t) latency]));
    INFO ("largest difference from the input " << latency << " samples late: " << maxErr);
    CHECK_LT (maxErr, 0.03f);

    // Hiss in silence: audible but quiet.
    setParam (s, TapeModule::ids::hiss, 0.5f);
    p.getModule().reset();
    std::vector<float> q (24000, 0.0f), q2 = q;
    runStereo (p, q, q2, 256);
    const float hissDb = rmsDb (q, 4800);
    INFO ("hiss " << hissDb << " dB RMS");
    CHECK_GT (hissDb, -80.0f);
    CHECK_LT (hissDb, -45.0f);

    // Wow: the spacing of zero crossings of a steady tone varies.
    setParam (s, TapeModule::ids::hiss, 0.0f);
    auto spread = [&] (float wow) {
        setParam (s, TapeModule::ids::wow, wow);
        p.getModule().reset();
        auto a = tone (500.0, 96000, 0.5f), b = a;
        runStereo (p, a, b, 256);
        float lo = 1.0e9f, hi = 0.0f, last = -1.0f;
        for (size_t i = 4800; i + 1 < a.size(); ++i)
            if (a[i] <= 0.0f && a[i + 1] > 0.0f)
            {
                const float at = (float) i + a[i] / (a[i] - a[i + 1]);
                if (last >= 0.0f)
                {
                    lo = std::min (lo, at - last);
                    hi = std::max (hi, at - last);
                }
                last = at;
            }
        return hi - lo;
    };
    const float still = spread (0.0f), moving = spread (1.0f);
    INFO ("period spread without wow " << still << " samples, with wow " << moving);
    CHECK_LT (still, 0.05f);
    CHECK_GT (moving, 0.5f);
    setParam (s, TapeModule::ids::wow, 0.0f);

    // Warmth: 100 Hz comes up against 1 kHz by about the head bump (a quiet tone, so the squeeze stays out).
    auto levelAt = [&] (double hz, float warm) {
        setParam (s, TapeModule::ids::warmth, warm);
        p.getModule().reset();
        auto a = tone (hz, 48000, 0.05f), b = a;
        runStereo (p, a, b, 256);
        return rmsDb (a, 24000);
    };
    const float lift = (levelAt (100.0, 1.0f) - levelAt (1000.0, 1.0f)) - (levelAt (100.0, 0.0f) - levelAt (1000.0, 0.0f));
    INFO ("warmth lifts 100 Hz against 1 kHz by " << lift << " dB");
    CHECK_GT (lift, 3.0f);
    CHECK_LT (lift, 7.0f);

    // Crackle in silence: clicks well above the surface noise.
    setParam (s, TapeModule::ids::warmth, 0.0f);
    setParam (s, TapeModule::ids::crackle, 0.8f);
    p.getModule().reset();
    std::vector<float> c (96000, 0.0f), c2 = c;
    runStereo (p, c, c2, 256);
    float peak = 0.0f;
    for (float v : c)
        peak = std::max (peak, std::abs (v));
    const float floorDb = rmsDb (c, 4800);
    INFO ("crackle peak " << 20.0f * std::log10 (peak) << " dB, overall " << floorDb << " dB RMS");
    CHECK_GT (20.0f * std::log10 (peak), floorDb + 15.0f);
    CHECK_GT (peak, 0.005f);
}
