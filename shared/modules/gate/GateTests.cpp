#include "TestFramework.h"
#include "shared/modules/gate/GateModule.h"
#include "shared/tests/ModuleTestHelpers.h"

using namespace diesl;
using namespace test;

namespace
{
constexpr double sr = 48000.0;
} // namespace

TEST ("gate closes on noise and opens on playing")
{
    NoiseGate g;
    g.prepare (sr);
    g.setParameters (-50.0f, 50.0f);

    auto noise = sine (3000.0, sr, 24000, 0.0005f); // about -66 dBFS
    processInBlocks (noise, 512, [&] (float* d, int n) { g.process (d, n); });
    CHECK_LT (rms (noise, 12000), 0.00005f);

    auto note = sine (220.0, sr, 24000, 0.3f);
    processInBlocks (note, 512, [&] (float* d, int n) { g.process (d, n); });
    CHECK_NEAR (rms (note, 2400), rms (sine (220.0, sr, 24000, 0.3f), 2400), 0.01);
}

TEST ("gate: one channel through the multi-channel path is the plain mono gate")
{
    NoiseGate a, b;
    for (auto* g : { &a, &b })
    {
        g->prepare (sr);
        g->setParameters (-40.0f, 30.0f, 2.0f);
    }
    auto x = sine (220.0, sr, 24000, 0.2f);
    for (int i = 12000; i < 24000; ++i)
        x[(size_t) i] *= 0.001f; // the note stops, the gate closes
    auto y = x;
    processInBlocks (x, 256, [&] (float* d, int n) { a.process (d, n); });
    processInBlocks (y, 256, [&] (float* d, int n) { float* ch[] { d }; b.process (ch, 1, n); });
    CHECK (x == y);
}

TEST ("gate module: stereo is linked, the loud side opens both")
{
    ModuleProcessor p (std::make_unique<GateModule>());
    setParam (p.getState(), GateModule::ids::threshold, -50.0f);
    p.prepareToPlay (sr, 512);

    // Left plays a note, right only has quiet noise: linked, the right side opens with the left.
    auto left = sine (220.0, sr, 24000, 0.3f);
    auto right = sine (3000.0, sr, 24000, 0.0005f);
    const float rightBefore = rms (right, 12000);
    runStereo (p, left, right, 512);
    CHECK_NEAR (db (rms (right, 12000)), db (rightBefore), 0.5);
    CHECK_NEAR (db (rms (left, 12000)), db (rms (sine (220.0, sr, 24000, 0.3f), 12000)), 0.5);

    // Both quiet: both closed.
    auto l2 = sine (3000.0, sr, 24000, 0.0005f), r2 = l2;
    runStereo (p, l2, r2, 512);
    CHECK_LT (rms (l2, 12000), 0.00005f);
    CHECK_LT (rms (r2, 12000), 0.00005f);
}

TEST ("gate: once shut it gives true silence, not a faint remainder (the EQ's spectrum showed it)")
{
    NoiseGate g;
    g.prepare (48000.0);
    g.setParameters (-40.0f, 60.0f, 1.0f);
    auto x = sine (220.0, 48000.0, 96000, 0.3f);
    for (int i = 24000; i < 96000; ++i)
        x[(size_t) i] *= 0.001f; // -70 dB: under the threshold
    processInBlocks (x, 256, [&] (float* d, int n) { float* c[] { d }; g.process (c, 1, n); });
    // A 60 ms release takes about 0.7 s to fall 100 dB; after that it is exactly zero.
    float tail = 0.0f;
    for (int i = 84000; i < 96000; ++i)
        tail = std::max (tail, std::abs (x[(size_t) i]));
    CHECK (tail == 0.0f);
}
