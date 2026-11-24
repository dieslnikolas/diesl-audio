#include "TestFramework.h"
#include "shared/modules/deesser/DeesserModule.h"
#include "shared/tests/ModuleTestHelpers.h"

#include <numbers>

using namespace diesl;
using namespace test;

namespace
{
constexpr double sr = 48000.0;
} // namespace

TEST ("de-esser: an S above the threshold is turned down by about Range, the voice below it is not (#12)")
{
    Deesser d;
    d.prepare (sr);
    // Voice: 220 Hz with harmonics up to 2 kHz; S: 8 kHz, loud.
    auto run = [&] (float sAmp) {
        std::vector<float> x (48000);
        for (int i = 0; i < 48000; ++i)
        {
            const double t = i / sr;
            float v = 0.0f;
            for (int h = 1; h <= 8; ++h)
                v += (float) (0.15 / h * std::sin (2.0 * std::numbers::pi * 220.0 * h * t));
            x[(size_t) i] = v + sAmp * (float) std::sin (2.0 * std::numbers::pi * 8000.0 * t);
        }
        const auto in = x;
        d.reset();
        processInBlocks (x, 256, [&] (float* p, int n) { float* c[] { p }; d.process (c, 1, n, 6500.0f, -30.0f, 8.0f); });
        return std::pair { in, x };
    };
    const auto [in, out] = run (0.3f);
    const float sCut = db (tone (in, 8000.0, sr, 24000)) - db (tone (out, 8000.0, sr, 24000));
    const float voiceCut = db (tone (in, 220.0, sr, 24000)) - db (tone (out, 220.0, sr, 24000));
    INFO ("S down " << sCut << " dB, voice " << voiceCut << " dB");
    CHECK_NEAR (sCut, 8.0, 1.0);
    CHECK_LT (std::abs (voiceCut), 0.3);

    // Without an S nothing changes (the bands add back to the input).
    const auto [in2, out2] = run (0.0f);
    float maxDiff = 0.0f;
    for (size_t i = 0; i < in2.size(); ++i)
        maxDiff = std::max (maxDiff, std::abs (in2[i] - out2[i]));
    INFO ("largest change without an S: " << maxDiff);
    CHECK_LT (maxDiff, 1.0e-5f);
}
