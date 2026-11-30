// Diesl Drum Bus: the transient shaper, the parallel smash, the clipper and the Punch macro.
#include "TestFramework.h"
#include "shared/modules/drumbus/DrumBusModule.h"
#include "shared/tests/ModuleTestHelpers.h"

using namespace diesl;
using namespace test;
using Ids = DrumBusModule::ids;

namespace
{
constexpr double sr = 48000.0;
constexpr int onset = 2400; // 50 ms of silence before the hit

// A drum-like hit: a 150 Hz tone that starts at once and dies away (60 ms), then silence.
std::vector<float> hit (float amp)
{
    std::vector<float> v (24000, 0.0f);
    for (int i = onset; i < (int) v.size(); ++i)
    {
        const double t = (i - onset) / sr;
        v[(size_t) i] = amp * (float) (std::exp (-t / 0.06) * std::sin (2.0 * 3.14159265358979 * 150.0 * t));
    }
    return v;
}

// Every stage at rest: what comes out is the input (only the 30 Hz tightening high-pass stays).
void neutral (ModuleProcessor& p)
{
    auto& s = p.getState();
    for (auto [id, value] : { std::pair { Ids::punch, 0.0f }, { Ids::attack, 0.0f }, { Ids::sustain, 0.0f }, { Ids::smash, 0.5f },
                              { Ids::mix, 0.0f }, { Ids::low, 0.0f }, { Ids::sub, 0.0f }, { Ids::warmth, 0.0f }, { Ids::drive, 0.0f },
                              { Ids::clip, 0.0f }, { Ids::output, 0.0f } })
        setParam (s, id, value);
}

std::vector<float> run (ModuleProcessor& p, std::vector<float> in)
{
    p.getModule().reset();
    auto r = in;
    runStereo (p, in, r, 256);
    return in;
}

float windowDb (const std::vector<float>& v, int from, int to) { return db (rms (v.data() + from, to - from)); }

struct Rig
{
    ModuleProcessor p { std::make_unique<DrumBusModule>() };
    Rig()
    {
        neutral (p);
        p.prepareToPlay (sr, 256);
    }
};
} // namespace

TEST ("drum bus: at rest the hit passes unchanged")
{
    Rig rig;
    const auto in = hit (0.5f);
    const auto out = run (rig.p, in);
    CHECK_NEAR (windowDb (out, onset, onset + 12000), windowDb (in, onset, onset + 12000), 0.2);
}

TEST ("drum bus: Attack lifts or softens the start of a hit, Sustain its tail")
{
    Rig rig;
    const auto in = hit (0.5f);
    const auto ref = run (rig.p, in);
    const int earlyEnd = onset + 240, tailFrom = onset + 2880, tailTo = onset + 12000; // first 5 ms; 60-250 ms
    const float refEarly = windowDb (ref, onset, earlyEnd), refTail = windowDb (ref, tailFrom, tailTo);

    for (float a : { 1.0f, -1.0f })
    {
        setParam (rig.p.getState(), Ids::attack, a);
        const auto out = run (rig.p, in);
        const float change = windowDb (out, onset, earlyEnd) - refEarly;
        INFO ("Attack " << a << ": start " << change << " dB");
        CHECK (a > 0.0f ? change > 2.0f : change < -2.0f);
    }
    setParam (rig.p.getState(), Ids::attack, 0.0f);

    for (float s : { 1.0f, -1.0f })
    {
        setParam (rig.p.getState(), Ids::sustain, s);
        const auto out = run (rig.p, in);
        const float tail = windowDb (out, tailFrom, tailTo) - refTail, start = windowDb (out, onset, earlyEnd) - refEarly;
        INFO ("Sustain " << s << ": tail " << tail << " dB, start " << start << " dB");
        CHECK (s > 0.0f ? tail > 2.0f : tail < -2.0f);
        CHECK_LT (std::abs (start), 1.0f); // the start of the hit stays as it was
    }
}

TEST ("drum bus: the shaper follows the shape, not the level - a quiet hit gets the same")
{
    Rig rig;
    setParam (rig.p.getState(), Ids::attack, 0.8f);
    setParam (rig.p.getState(), Ids::sustain, 0.5f);
    const auto loud = run (rig.p, hit (0.5f)), quiet = run (rig.p, hit (0.05f));
    float worst = 0.0f;
    for (size_t i = 0; i < loud.size(); ++i)
        worst = std::max (worst, std::abs (loud[i] - 10.0f * quiet[i]));
    INFO ("largest difference after scaling the quiet hit up by 20 dB: " << worst);
    CHECK_LT (worst, 0.01f);
}

TEST ("drum bus: no level jumps on a steady sound, whatever Attack and Sustain do")
{
    Rig rig;
    const auto tone = sine (110.0, sr, 48000, 0.3f);
    const auto ref = run (rig.p, tone);
    for (auto [a, s] : { std::pair { 1.0f, 1.0f }, { -1.0f, -1.0f }, { 1.0f, -1.0f } })
    {
        setParam (rig.p.getState(), Ids::attack, a);
        setParam (rig.p.getState(), Ids::sustain, s);
        const auto out = run (rig.p, tone);
        float worst = 0.0f;
        for (int from = 9600; from + 960 <= (int) out.size(); from += 960) // 20 ms windows after the first 200 ms
            worst = std::max (worst, std::abs (windowDb (out, from, from + 960) - windowDb (ref, from, from + 960)));
        INFO ("Attack " << a << ", Sustain " << s << ": largest level change " << worst << " dB");
        CHECK_LT (worst, 0.5f);
    }
}

TEST ("drum bus: Mix blends the smashed drums under the untouched ones")
{
    Rig rig;
    setParam (rig.p.getState(), Ids::smash, 1.0f);
    const auto in = hit (0.5f);
    const auto dry = run (rig.p, in);
    setParam (rig.p.getState(), Ids::mix, 1.0f);
    const auto wet = run (rig.p, in);
    setParam (rig.p.getState(), Ids::mix, 0.5f);
    const auto half = run (rig.p, in);

    // The smash is really there: the tail comes up against the start (squashed, then made up).
    const float dryShape = windowDb (dry, onset + 4800, onset + 9600) - windowDb (dry, onset, onset + 480);
    const float wetShape = windowDb (wet, onset + 4800, onset + 9600) - windowDb (wet, onset, onset + 480);
    INFO ("tail against start: dry " << dryShape << " dB, smashed " << wetShape << " dB");
    CHECK_GT (wetShape - dryShape, 4.0f);

    float worst = 0.0f;
    for (size_t i = 0; i < in.size(); ++i)
        worst = std::max (worst, std::abs (half[i] - 0.5f * (dry[i] + wet[i])));
    CHECK_LT (worst, 1.0e-4f);
}

TEST ("drum bus: the clipper shaves only the peaks above -Clip dBFS")
{
    Rig rig;
    const auto loud = sine (200.0, sr, 12000, 0.9f), quiet = sine (200.0, sr, 12000, 0.1f);
    const auto quietRef = run (rig.p, quiet);
    setParam (rig.p.getState(), Ids::clip, 6.0f);
    const auto loudOut = run (rig.p, loud);
    const float shaved = dynamic_cast<DrumBusModule&> (rig.p.getModule()).clipDb.load();
    const auto quietOut = run (rig.p, quiet);

    const float ceiling = dbToGain (-6.0f);
    float peak = 0.0f, quietDiff = 0.0f;
    for (size_t i = 0; i < loudOut.size(); ++i)
    {
        peak = std::max (peak, std::abs (loudOut[i]));
        quietDiff = std::max (quietDiff, std::abs (quietOut[i] - quietRef[i]));
    }
    INFO ("peak " << peak << " against a ceiling of " << ceiling);
    CHECK_LT (peak, ceiling + 1.0e-5f);
    CHECK_GT (peak, 0.9f * ceiling);
    CHECK_LT (quietDiff, 1.0e-6f); // under 80 % of the ceiling nothing happens
    CHECK_LT (shaved, -3.0f); // the meter shows the shave
}

TEST ("drum bus: Punch adds attack and smash on top of the knobs")
{
    Rig rig;
    const auto in = hit (0.3f);
    const auto ref = run (rig.p, in);
    setParam (rig.p.getState(), Ids::punch, 1.0f);
    const auto out = run (rig.p, in);
    const float start = windowDb (out, onset, onset + 240) - windowDb (ref, onset, onset + 240);
    INFO ("start of the hit " << start << " dB");
    CHECK_GT (start, 1.5f);
    CHECK (finite (out.data(), (int) out.size()));
}
