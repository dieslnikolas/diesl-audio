#include "TestFramework.h"
#include "shared/modules/eq/EqModule.h"
#include "shared/tests/ModuleTestHelpers.h"

using namespace diesl;
using namespace test;

namespace
{
constexpr double sr = 48000.0;
} // namespace

TEST ("eq shelves and cuts land where they should")
{
    Equalizer::Settings s;
    s.lowCut = 20; s.highCut = 20000; s.low = 6; s.high = -6;
    CHECK_NEAR (Equalizer::responseDb (s, sr, 40.0), 6.0, 0.8);
    CHECK_NEAR (Equalizer::responseDb (s, sr, 1000.0), 0.0, 1.0);
    CHECK_NEAR (Equalizer::responseDb (s, sr, 15000.0), -6.0, 1.0);

    Equalizer::Settings cut;
    cut.lowCut = 200;
    CHECK_LT (Equalizer::responseDb (cut, sr, 50.0), -20.0);

    // Running it agrees with the analytic curve.
    Equalizer eq;
    eq.prepare (sr);
    eq.setSettings (s);
    auto x = sine (40.0, sr, 48000, 0.1f);
    eq.process (x.data(), (int) x.size());
    CHECK_NEAR (db (tone (x, 40.0, sr, 24000)), db (0.1f) + 6.0, 1.0);
}

TEST ("eq module: both channels get the EQ, delta and compare work in stereo")
{
    ModuleProcessor p (std::make_unique<EqModule>());
    auto& eq = dynamic_cast<EqModule&> (p.getModule());
    setParam (p.getState(), EqModule::ids::lowCut, 20.0f);
    setParam (p.getState(), EqModule::ids::low, 6.0f);
    p.prepareToPlay (sr, 512);

    auto measure = [&] {
        auto l = sine (40.0, sr, 48000, 0.1f), r = sine (40.0, sr, 48000, 0.05f);
        runStereo (p, l, r, 480); // not a power of two on purpose
        return std::pair { db (tone (l, 40.0, sr, 24000)) - db (0.1f), db (tone (r, 40.0, sr, 24000)) - db (0.05f) };
    };
    const auto [l, r] = measure();
    INFO ("40 Hz +6 dB shelf: left " << l << " dB, right " << r << " dB");
    CHECK_NEAR (l, 6.0, 1.0);
    CHECK_NEAR (r, l, 0.05);

    eq.compare = true;
    const auto [lc, rc] = measure();
    CHECK_NEAR (lc, 0.0, 0.1);
    CHECK_NEAR (rc, 0.0, 0.1);
    eq.compare = false;

    // Delta plays what the EQ takes away: a 400 Hz low cut removes nearly all of a 60 Hz tone.
    setParam (p.getState(), EqModule::ids::low, 0.0f);
    setParam (p.getState(), EqModule::ids::lowCut, 400.0f);
    eq.delta = true;
    auto dl = sine (60.0, sr, 48000, 0.1f), dr = dl;
    runStereo (p, dl, dr, 512);
    INFO ("delta of a 400 Hz low cut at 60 Hz: " << db (tone (dl, 60.0, sr, 24000)) - db (0.1f) << " dB");
    CHECK_NEAR (db (tone (dl, 60.0, sr, 24000)), db (0.1f), 1.0);
    CHECK_NEAR (db (tone (dr, 60.0, sr, 24000)), db (0.1f), 1.0);
    eq.delta = false;
}
