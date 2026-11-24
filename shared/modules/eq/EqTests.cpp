#include "TestFramework.h"
#include "shared/modules/eq/EqModule.h"
#include "shared/tests/ModuleTestHelpers.h"
#include "shared/core/Spectrum.h"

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

TEST ("eq steep cuts: 24 dB/oct, and the spectrum shows what the EQ does (#32)")
{
    Equalizer::Settings gentle, steep;
    gentle.lowCut = steep.lowCut = 100;
    gentle.highCut = steep.highCut = 4000;
    steep.steep = true;
    // Both are Butterworth: -3 dB at the corner; an octave past it -12 vs -24 dB (a bit more near Nyquist).
    CHECK_NEAR (Equalizer::responseDb (steep, sr, 4000.0), -3.0, 0.3);
    CHECK_NEAR (Equalizer::responseDb (steep, sr, 100.0), -3.0, 0.3);
    CHECK_NEAR (Equalizer::responseDb (gentle, sr, 50.0), -12.3, 0.5);
    CHECK_NEAR (Equalizer::responseDb (steep, sr, 50.0), -24.1, 0.5);
    CHECK_LT (Equalizer::responseDb (steep, sr, 8000.0), -25.0);
    CHECK_GT (Equalizer::responseDb (steep, sr, 1000.0), -0.1);

    // The after spectrum minus the before spectrum is the drawn curve: noise through the EQ, averaged.
    juce::Random rng (7);
    constexpr int P = 240, N = SpectrumAnalyser<P>::size, runs = 40;
    for (const auto& s : { gentle, steep })
    {
        Equalizer eq;
        eq.prepare (sr);
        eq.setSettings (s);
        SpectrumAnalyser<P> an;
        std::array<float, P> in {}, out {}, a {}, b {};
        std::vector<float> x ((size_t) N);
        for (int k = 0; k < runs; ++k)
        {
            for (auto& v : x)
                v = rng.nextFloat() * 0.5f - 0.25f;
            auto y = x;
            eq.process (y.data(), N);
            an.analyse (x.data(), sr, a, 0.0f);
            an.analyse (y.data(), sr, b, 0.0f);
            for (int i = 0; i < P; ++i)
            {
                in[(size_t) i] += a[(size_t) i] / runs;
                out[(size_t) i] += b[(size_t) i] / runs;
            }
        }
        for (double f : { 200.0, 2000.0, 5000.0, 8000.0, 12000.0 })
        {
            const int i = (int) std::floor (P * std::log (f / 20.0) / std::log (1000.0));
            const double fc = 20.0 * std::pow (1000.0, (i + 0.5) / P);
            CHECK_NEAR (out[(size_t) i] - in[(size_t) i], Equalizer::responseDb (s, sr, fc), 1.0);
        }
    }
}

TEST ("eq steep cuts: new instances have them, states from before them load without")
{
    ModuleProcessor fresh (std::make_unique<EqModule>());
    CHECK (fresh.getState().getRawParameterValue (EqModule::ids::steep)->load() > 0.5f);

    juce::MemoryBlock blob;
    fresh.getStateInformation (blob);
    auto xml = juce::AudioProcessor::getXmlFromBinary (blob.getData(), (int) blob.getSize());
    if (auto* child = xml->getChildByAttribute ("id", EqModule::ids::steep))
        xml->removeChildElement (child, true);
    juce::MemoryBlock old;
    juce::AudioProcessor::copyXmlToBinary (*xml, old);
    ModuleProcessor loaded (std::make_unique<EqModule>());
    loaded.setStateInformation (old.getData(), (int) old.getSize());
    CHECK (loaded.getState().getRawParameterValue (EqModule::ids::steep)->load() < 0.5f);
}

TEST ("eq dynamic bands: a band cuts only while that part of the sound is over its threshold")
{
    ModuleProcessor p (std::make_unique<EqModule>());
    auto& eq = dynamic_cast<EqModule&> (p.getModule());
    setParam (p.getState(), EqModule::ids::lowCut, 20.0f);
    setParam (p.getState(), EqModule::ids::highCut, 20000.0f);
    setParam (p.getState(), EqModule::ids::mid2, -9.0f);
    setParam (p.getState(), EqModule::ids::mid2Freq, 3000.0f);
    setParam (p.getState(), EqModule::ids::dyn[2], 1.0f);
    setParam (p.getState(), EqModule::ids::threshold[2], -30.0f);
    p.prepareToPlay (sr, 512);
    auto cutAt = [&] (float amp) {
        auto l = sine (3000.0, sr, 48000, amp), r = l;
        runStereo (p, l, r, 512);
        return db (tone (l, 3000.0, sr, 24000)) - db (amp);
    };
    // Quiet (-50 dBFS, under the threshold): untouched. Loud (-10 dBFS, 20 dB over): the full -9 dB.
    const float quiet = cutAt (0.003f), loud = cutAt (0.3f);
    INFO ("3 kHz band: quiet " << quiet << " dB, loud " << loud << " dB, live amount " << eq.dynamicAmount[2].load());
    CHECK_NEAR (quiet, 0.0, 0.3);
    CHECK_NEAR (loud, -9.0, 0.8);
    // Static (Dynamic off) cuts at any level.
    setParam (p.getState(), EqModule::ids::dyn[2], 0.0f);
    CHECK_NEAR (cutAt (0.003f), -9.0, 0.8);
}
