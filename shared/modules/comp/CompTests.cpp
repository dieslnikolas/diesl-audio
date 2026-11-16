#include "TestFramework.h"
#include "shared/modules/comp/CompModule.h"
#include "shared/tests/ModuleTestHelpers.h"

using namespace diesl;
using namespace test;

namespace
{
constexpr double sr = 48000.0;
} // namespace

TEST ("compressor follows threshold and ratio")
{
    Compressor c;
    c.prepare (sr);
    c.setParameters (-20.0f, 4.0f, 1.0f, 50.0f, 0.0f);

    // A sine at -6 dB peak is 14 dB over the threshold: expect about 14 * 0.75 = 10.5 dB of reduction.
    auto s = sine (440.0, sr, 48000, 0.5f);
    const float before = rms (s, 24000);
    processInBlocks (s, 256, [&] (float* d, int n) { c.process (d, n); });
    const float reduction = db (before) - db (rms (s, 24000));
    INFO ("reduction " << reduction << " dB");
    CHECK_GT (reduction, 7.0);
    CHECK_LT (reduction, 12.0);
    CHECK_LT (c.reduction.load(), -7.0f);

    // Below the threshold nothing changes.
    auto quiet = sine (440.0, sr, 24000, 0.01f);
    const float quietBefore = rms (quiet, 12000);
    c.reset();
    processInBlocks (quiet, 256, [&] (float* d, int n) { c.process (d, n); });
    CHECK_NEAR (db (rms (quiet, 12000)), db (quietBefore), 0.2);
}

TEST ("compressor module: the graph's curve is what the compressor really does")
{
    ModuleProcessor p (std::make_unique<CompModule>());
    auto& comp = dynamic_cast<CompModule&> (p.getModule());
    setParam (p.getState(), CompModule::ids::on, 1.0f);
    setParam (p.getState(), CompModule::ids::threshold, -30.0f);
    setParam (p.getState(), CompModule::ids::ratio, 6.0f);
    setParam (p.getState(), CompModule::ids::makeup, 3.0f);
    p.prepareToPlay (sr, 512);

    // A steady level (DC) settles exactly on the static curve.
    for (float inDb : { -40.0f, -30.0f, -20.0f, -6.0f })
    {
        std::vector<float> l (24000, dbToGain (inDb)), r = l;
        runStereo (p, l, r, 512);
        INFO (inDb << " dB in: " << gainToDb (l.back()) << " dB out, curve says " << comp.transferDb (inDb));
        CHECK_NEAR (gainToDb (l.back()), comp.transferDb (inDb), 0.05);
        CHECK_NEAR (r.back(), l.back(), 1.0e-6);
    }
}

TEST ("compressor module: stereo is linked, the quiet side gets the same gain")
{
    ModuleProcessor p (std::make_unique<CompModule>());
    setParam (p.getState(), CompModule::ids::on, 1.0f);
    setParam (p.getState(), CompModule::ids::threshold, -20.0f);
    setParam (p.getState(), CompModule::ids::makeup, 0.0f);
    p.prepareToPlay (sr, 512);

    auto left = sine (440.0, sr, 48000, 0.5f), right = sine (440.0, sr, 48000, 0.01f);
    const float rightBefore = rms (right, 24000), leftBefore = rms (left, 24000);
    runStereo (p, left, right, 512);
    const float leftCut = db (leftBefore) - db (rms (left, 24000)), rightCut = db (rightBefore) - db (rms (right, 24000));
    INFO ("left " << leftCut << " dB, right " << rightCut << " dB");
    CHECK_GT (leftCut, 7.0);
    CHECK_NEAR (rightCut, leftCut, 0.1);
}
