#include <cstdlib>
#include "TestFramework.h"

#include "dsp/CabVoicing.h"
#include "shared/modules/doubler/DoublerDsp.h"
#include "shared/core/Limiter.h"
#include "shared/core/Biquad.h"
#include "dsp/NamAmp.h"
#include "shared/core/PitchDetector.h"
#include "shared/modules/pitch/PitchShifter.h"
#include "shared/modules/reverb/SpaceReverb.h"
#include "shared/modules/delay/DelayDsp.h"
#include "shared/modules/reverb/ReverbDsp.h"

#include <chrono>

#include <juce_core/juce_core.h>


// A CPU budget in % of one core. Shared CI runners (CI is set) are slower and noisy: on GitHub's ubuntu-24.04 the
// pitch shifter measured 2.3 % against 2 % and the 6 s space 5.05 % against 5 %, so they get twice the budget; this
// PC keeps the real one.
static double cpuBudget (double percent) { return std::getenv ("CI") != nullptr ? 2.0 * percent : percent; }
using namespace ampstack;
using namespace diesl;
using namespace test;

namespace
{
constexpr double sr = 48000.0;

// Frequency from rising zero crossings over the second half; exact for a clean single tone.
double measuredFrequency (const std::vector<float>& y)
{
    int first = -1, last = -1, count = 0;
    for (size_t i = y.size() / 2 + 1; i < y.size(); ++i)
        if (y[i - 1] < 0.0f && y[i] >= 0.0f)
        {
            if (first < 0)
                first = (int) i;
            last = (int) i;
            ++count;
        }
    return count > 1 ? (count - 1) * sr / (last - first) : 0.0;
}

// A sustained guitar-like note: harmonics at 1/k up to 6 kHz with fixed random phases.
std::vector<float> harmonicNote (double f0, int n, float amp, int seed = 1, int maxHarmonic = 24)
{
    std::vector<float> v ((size_t) n, 0.0f);
    juce::Random rng (seed);
    for (int k = 1; k <= maxHarmonic && k * f0 < 6000.0; ++k)
    {
        const double phase = rng.nextDouble() * 2.0 * std::numbers::pi, a = amp / k;
        for (int i = 0; i < n; ++i)
            v[(size_t) i] += (float) (a * std::sin (2.0 * std::numbers::pi * k * f0 * i / sr + phase));
    }
    return v;
}

// Level spread (max - min, dB) of the RMS in 30 ms windows from sample `from` on.
double levelSpread (const std::vector<float>& y, int from)
{
    const int w = (int) (0.03 * sr);
    double lo = 1e9, hi = -1e9;
    for (int i = from; i + w <= (int) y.size(); i += w / 2)
    {
        const double l = db (rms (y.data() + i, w));
        lo = std::min (lo, l);
        hi = std::max (hi, l);
    }
    return hi - lo;
}

void shiftInBlocks (std::vector<float>& x, float semitones, int block = 256)
{
    PitchShifter p;
    p.prepare (sr, block);
    processInBlocks (x, block, [&] (float* d, int n) { p.process (d, n, semitones, 1.0f); });
}
} // namespace

TEST ("pitch shifter: in tune across the neck, any interval")
{
    double worst = 0.0;
    for (float st : { -12.0f, -7.0f, -5.0f, -2.0f, -1.0f, 3.0f, 7.0f, 12.0f })
        for (double f : { 82.4, 110.0, 146.8, 196.0, 246.9, 329.6, 440.0, 659.3, 987.8 })
        {
            PitchShifter p;
            p.prepare (sr, 512);
            auto x = sine (f, sr, 48000, 0.3f);
            processInBlocks (x, 512, [&] (float* d, int n) { p.process (d, n, st, 1.0f); });
            const double target = f * std::pow (2.0, st / 12.0);
            const double cents = 1200.0 * std::log2 (measuredFrequency (x) / target);
            const double level = db (rms (x, 24000) / (0.3f / std::sqrt (2.0f)));
            worst = std::max (worst, std::abs (cents));
            if (std::abs (cents) > 1.0 || std::abs (level) > 3.0)
                INFO (st << " st on " << f << " Hz: " << cents << " cents, " << level << " dB");
            CHECK_LT (std::abs (cents), 1.0);
            CHECK_NEAR (level, 0.0, 3.0);
        }
    INFO ("worst tuning error " << worst << " cents");
}

TEST ("pitch shifter: drop tuning keeps a chord")
{
    // E power chord down a whole tone: E2 B2 E3 -> D2 A2 D3.
    auto chord = sine (82.41, sr, 48000, 0.2f);
    for (double f : { 123.47, 164.81 })
    {
        const auto s2 = sine (f, sr, 48000, 0.2f);
        for (size_t i = 0; i < chord.size(); ++i)
            chord[i] += s2[i];
    }
    PitchShifter p;
    p.prepare (sr, 512);
    processInBlocks (chord, 512, [&] (float* d, int n) { p.process (d, n, -2.0f, 1.0f); });
    for (double f : { 73.42, 110.0, 146.83 })
    {
        const float a = tone (chord, f, sr, 9600);
        INFO (f << " Hz: " << db (a / 0.2f) << " dB");
        CHECK_GT (db (a / 0.2f), -6.0);
    }
    for (double f : { 82.41, 123.47, 164.81 })
        CHECK_LT (db (tone (chord, f, sr, 9600) / 0.2f), -24.0);
}

TEST ("pitch shifter: steps snap to semitones, free mode glides to the exact position")
{
    for (bool steps : { true, false })
    {
        PitchShifter p;
        p.prepare (sr, 256);
        auto x = sine (220.0, sr, 48000, 0.3f);
        processInBlocks (x, 256, [&] (float* d, int n) { p.process (d, n, 3.4f, 1.0f, steps, 0.0f); });
        const double expected = 220.0 * std::pow (2.0, (steps ? 3.0 : 3.4) / 12.0);
        const double cents = 1200.0 * std::log2 (measuredFrequency (x) / expected);
        INFO ((steps ? "steps" : "free") << ": " << cents << " cents from " << expected << " Hz");
        CHECK_LT (std::abs (cents), 1.0);
    }
}

TEST ("pitch shifter: glide reaches the target in the glide time")
{
    for (float glideMs : { 50.0f, 200.0f, 600.0f })
    {
        PitchShifter p;
        p.prepare (sr, 64);
        auto x = sine (196.0, sr, (int) sr * 2, 0.3f);
        int i = 0;
        const int start = (int) (0.2 * sr), glideSamples = (int) (glideMs * sr / 1000.0);
        float halfway = 0.0f, atEnd = 0.0f;
        for (; i < (int) x.size(); i += 64)
        {
            const float st = i < start ? 0.0f : 12.0f;
            p.process (x.data() + i, 64, st, 1.0f, true, glideMs);
            if (i + 64 - start <= glideSamples / 2)
                halfway = p.currentSemitones();
            if (i + 64 - start <= glideSamples)
                atEnd = p.currentSemitones();
        }
        INFO (glideMs << " ms glide: " << halfway << " st halfway, " << atEnd << " st at the end");
        CHECK_NEAR (halfway, 6.0, 0.5);
        CHECK_NEAR (atEnd, 12.0, 0.3);
        // And it lands in tune.
        CHECK_LT (std::abs (1200.0 * std::log2 (measuredFrequency (x) / 392.0)), 1.0);
    }
}

TEST ("pitch shifter: no warble on a sustained note")
{
    // Every harmonic of a held note comes out at its shifted frequency with a steady level: the energy
    // outside the shifted harmonics is the splice artefact.
    double worstResidue = -200.0, worstSpread = 0.0;
    for (float st : { -12.0f, -5.0f, -2.0f, 7.0f, 12.0f })
        for (double f0 : { 82.4, 196.0, 440.0 })
        {
            auto x = harmonicNote (f0, 72000, 0.3f);
            shiftInBlocks (x, st);
            const double ratio = std::pow (2.0, st / 12.0);
            const auto ideal = harmonicNote (f0 * ratio, 72000, 0.3f);
            // Harmonic amplitudes over the last second (Hann window keeps neighbours apart).
            double explained = 0.0;
            for (int k = 1; k <= 24 && k * f0 < 6000.0; ++k)
                explained += std::pow (tone (x, k * f0 * ratio, sr, 24000), 2.0) / 2.0;
            const double total = std::pow (rms (x, 24000), 2.0);
            // The Hann-windowed amplitude reads a steady sine exactly; what is left over is noise.
            const double residue = 10.0 * std::log10 (std::max (1.0e-12, 1.0 - explained / total));
            const double spread = levelSpread (x, 24000) - levelSpread (ideal, 24000);
            worstResidue = std::max (worstResidue, residue);
            worstSpread = std::max (worstSpread, spread);
            if (residue > -25.0 || spread > 0.5)
                INFO (st << " st on " << f0 << " Hz: residue " << residue << " dB, level spread +" << spread << " dB");
            // A low E an octave down jumps two of its periods at a time (the shortest jump is 13 ms), which
            // leaves about -24 dB; on a real DI those longer jumps halve the pitch wobble (issue #17).
            CHECK_LT (residue, st == -12.0f && f0 < 90.0 ? -23.0 : -25.0);
            CHECK_LT (spread, 0.5);
        }
    INFO ("worst residue " << worstResidue << " dB, worst extra level spread " << worstSpread << " dB");
}

TEST ("pitch shifter: a chord stays stable")
{
    // E power chord with harmonics; each shifted chord tone keeps its level from one 100 ms window to the next.
    for (float st : { -2.0f, -5.0f, 7.0f })
    {
        std::vector<float> chord (96000, 0.0f);
        int seed = 2;
        for (double f : { 82.41, 123.47, 164.81 })
        {
            const auto note = harmonicNote (f, 96000, 0.2f, seed++, 8);
            for (size_t i = 0; i < chord.size(); ++i)
                chord[i] += note[i];
        }
        shiftInBlocks (chord, st);
        const double ratio = std::pow (2.0, st / 12.0);
        for (double f : { 82.41, 123.47, 164.81 })
        {
            double lo = 1e9, hi = -1e9;
            for (int w = 0; w < 10; ++w)
            {
                const double level = db (tone (chord.data() + 48000 + w * 4800, 4800, f * ratio, sr) / 0.2f);
                lo = std::min (lo, level);
                hi = std::max (hi, level);
            }
            INFO (st << " st, " << f * ratio << " Hz: " << lo << " .. " << hi << " dB");
            CHECK_GT (lo, -6.0);
            CHECK_LT (hi - lo, 3.0);
        }
    }
}

TEST ("pitch shifter: a pick attack is not smeared")
{
    // A note picked out of silence: the shifted attack arrives after the reported latency and rises about
    // as fast as the original.
    const auto envelope = [] (const std::vector<float>& v)
    {
        std::vector<float> e (v.size());
        const float fall = std::exp (-1.0f / (0.001f * (float) sr));
        float s = 0.0f;
        for (size_t i = 0; i < v.size(); ++i)
            e[i] = s = std::max (std::abs (v[i]), s * fall);
        return e;
    };
    const auto crossing = [] (const std::vector<float>& e, float fraction, int from)
    {
        const float level = fraction * *std::max_element (e.begin(), e.end());
        for (int i = from; i < (int) e.size(); ++i)
            if (e[(size_t) i] >= level)
                return (i - from) * 1000.0 / sr;
        return 1.0e9;
    };
    const int onset = 9600;
    for (bool fast : { false, true })
    for (float st : { -12.0f, -5.0f, -2.0f, 7.0f, 12.0f })
    {
        auto note = harmonicNote (110.0, 28800, 0.4f, 7);
        std::vector<float> x (note.size(), 0.0f);
        for (int i = onset; i < (int) x.size(); ++i)
        {
            const double t = (i - onset) / sr;
            x[(size_t) i] = note[(size_t) i] * (float) (std::min (1.0, t / 0.0005) * std::exp (-t / 0.3));
        }
        auto y = x;
        PitchShifter shifter;
        shifter.prepare (sr, 256);
        shifter.setFast (fast);
        processInBlocks (y, 256, [&] (float* d, int n) { shifter.process (d, n, st, 1.0f); });
        const auto ex = envelope (x), ey = envelope (y);
        const double delay = crossing (ey, 0.5f, onset) - crossing (ex, 0.5f, onset);
        const double riseIn = crossing (ex, 0.9f, onset) - crossing (ex, 0.1f, onset);
        const double riseOut = crossing (ey, 0.9f, onset) - crossing (ey, 0.1f, onset);
        INFO ((fast ? "fast, " : "") << st << " st: attack " << delay << " ms later, rise " << riseOut << " ms (input " << riseIn << " ms)");
        CHECK_NEAR (delay, shifter.latencySamples() * 1000.0 / sr, fast ? 1.5 : 3.0); // on time with what the host is told
        CHECK_LT (riseOut, riseIn + 10.0);
    }
}

TEST ("pitch shifter: an octave down on plucked notes has the right fundamental and a steady level")
{
    // Low E to the 12th fret of the G string, picked and decaying: the bass line case. The output's
    // fundamental is half the note's, and its level follows the string's decay without pumping.
    PitchDetector detector;
    for (double f0 : { 82.4, 98.0, 110.0, 146.8, 196.0 })
    {
        const int n = (int) (1.5 * sr);
        auto note = harmonicNote (f0, n, 0.4f, 3);
        for (int i = 0; i < n; ++i)
            note[(size_t) i] *= (float) (std::min (1.0, i / 24.0) * std::exp (-i / (0.8 * sr)));
        auto y = note;
        shiftInBlocks (y, -12.0f);
        double worstCents = 0.0, lo = 1e9, hi = -1e9;
        for (double t : { 0.25, 0.55, 0.85, 1.15 })
        {
            const double f = detector.detect (y.data() + (int) (t * sr), 4800, sr);
            worstCents = std::max (worstCents, f > 0.0 ? std::abs (1200.0 * std::log2 (f / (0.5 * f0))) : 1200.0);
        }
        for (int i = (int) (0.15 * sr); i + 2400 < n; i += 2400)
        {
            const double d = db (rms (y.data() + i, 2400)) - db (rms (note.data() + i, 2400));
            lo = std::min (lo, d);
            hi = std::max (hi, d);
        }
        INFO (f0 << " Hz: fundamental off by " << worstCents << " cents, level against the input " << lo << " .. " << hi << " dB");
        CHECK_LT (worstCents, 10.0);
        CHECK_LT (hi - lo, 1.5);
    }
}

TEST ("pitch shifter: Tone darkens only the shifted sound, Dry / Wet blends")
{
    const auto note = harmonicNote (110.0, 48000, 0.3f, 5);
    auto run = [&note] (float semitones, float mix, float toneHz)
    {
        PitchShifter p;
        p.prepare (sr, 256);
        auto x = note;
        processInBlocks (x, 256, [&] (float* d, int n) { p.process (d, n, semitones, mix, true, 0.0f, toneHz); });
        return x;
    };
    // Shifted only: Tone at 500 Hz takes the upper harmonics of the octave down and keeps its fundamental.
    const auto open = run (-12.0f, 1.0f, 20000.0f), dark = run (-12.0f, 1.0f, 500.0f);
    CHECK_NEAR (db (tone (dark, 55.0, sr, 24000)), db (tone (open, 55.0, sr, 24000)), 1.0);
    CHECK_LT (db (tone (dark, 1100.0, sr, 24000)), db (tone (open, 1100.0, sr, 24000)) - 20.0);
    // Dry only: Tone does nothing to the guitar.
    const auto dry = run (-12.0f, 0.0f, 500.0f);
    CHECK_NEAR (db (tone (dry, 1650.0, sr, 24000)), db (tone (note, 1650.0, sr, 24000)), 0.1);
    // Half and half: both the guitar's note and the octave below.
    const auto half = run (-12.0f, 0.5f, 20000.0f);
    // (the octave down has a partial at 110 Hz too, so a little more than half the note's level)
    CHECK_NEAR (db (tone (half, 110.0, sr, 24000)), db (tone (note, 110.0, sr, 24000)) - 6.0, 3.0);
    CHECK_GT (db (tone (half, 55.0, sr, 24000)), db (tone (note, 110.0, sr, 24000)) - 12.0);
}

TEST ("pitch shifter: fast (Low latency mode) roughly halves the delay and stays clean (#28)")
{
    // A held note's delay, normal against fast, at the intervals players use; and the splice residue.
    for (float st : { -12.0f, -5.0f, -2.0f, 12.0f })
        for (double f0 : { 82.4, 110.0, 196.0, 440.0 })
        {
            double average[2] {}, residue = 0.0;
            for (bool fast : { false, true })
            {
                auto x = harmonicNote (f0, 72000, 0.3f);
                PitchShifter p;
                p.prepare (sr, 64);
                p.setFast (fast);
                double sum = 0.0;
                int count = 0;
                for (int i = 0; i < (int) x.size(); i += 64)
                {
                    p.process (x.data() + i, std::min (64, (int) x.size() - i), st, 1.0f);
                    if (i >= 24000)
                    {
                        sum += 0.5 * (p.heldMinMs() + p.heldMaxMs());
                        ++count;
                    }
                }
                average[fast ? 1 : 0] = sum / count;
                if (fast)
                {
                    const double ratio = std::pow (2.0, st / 12.0);
                    double explained = 0.0;
                    for (int k = 1; k <= 24 && k * f0 < 6000.0; ++k)
                        explained += std::pow (tone (x, k * f0 * ratio, sr, 24000), 2.0) / 2.0;
                    residue = 10.0 * std::log10 (std::max (1.0e-12, 1.0 - explained / std::pow (rms (x, 24000), 2.0)));
                }
            }
            INFO (st << " st on " << f0 << " Hz: held delay " << average[0] << " -> " << average[1] << " ms, fast residue " << residue << " dB");
            CHECK_LT (average[1], 0.7 * average[0]);
            CHECK_LT (residue, -25.0);
        }

    PitchShifter p;
    p.prepare (sr, 256);
    const int normal = p.latencySamples();
    p.setFast (true);
    CHECK_LT (p.latencySamples() * 1000.0 / sr, 3.5);
    p.setFast (false);
    CHECK (p.latencySamples() == normal);
}

TEST ("pitch shifter: cheap enough")
{
    auto x = harmonicNote (110.0, (int) sr * 10, 0.3f);
    for (float st : { -5.0f, 12.0f })
    {
        auto y = x;
        const auto t0 = std::chrono::steady_clock::now();
        shiftInBlocks (y, st);
        const double seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        INFO (st << " st: " << seconds * 10.0 << " % of one core");
        CHECK_LT (seconds * 10.0, cpuBudget (2.0));
    }
}

TEST ("cab voicing: Mic, Distance and Resonance do what the picture shows (#29)")
{
    using S = CabVoicing::Settings;
    CHECK (S {}.neutral());
    for (double f : { 80.0, 1000.0, 8000.0 })
        CHECK_NEAR (CabVoicing::responseDb (S {}, sr, f), 0.0, 1.0e-3);

    // Centre brighter, edge darker, both by about 6 dB up top and nothing in the low mids.
    CHECK_NEAR (CabVoicing::responseDb ({ 0.0f, 0.0f, 0.0f }, sr, 10000.0), 6.0, 0.7);
    CHECK_NEAR (CabVoicing::responseDb ({ 1.0f, 0.0f, 0.0f }, sr, 10000.0), -6.0, 0.7);
    CHECK_NEAR (CabVoicing::responseDb ({ 1.0f, 0.0f, 0.0f }, sr, 300.0), 0.0, 0.5);
    // Backed off: less low end. Resonance: the bump at 110 Hz.
    CHECK_LT (CabVoicing::responseDb ({ 0.5f, 1.0f, 0.0f }, sr, 60.0), -5.0);
    CHECK_NEAR (CabVoicing::responseDb ({ 0.5f, 0.0f, 6.0f }, sr, 110.0), 6.0, 0.3);

    // Running it agrees with the curve.
    const S s { 0.2f, 0.6f, -3.0f };
    for (double f : { 70.0, 110.0, 440.0, 3000.0, 9000.0 })
    {
        CabVoicing v;
        v.prepare (sr);
        auto x = sine (f, sr, 48000, 0.1f);
        processInBlocks (x, 256, [&] (float* d, int n) { v.process (d, n, s); });
        const double measured = db (tone (x, f, sr, 24000)) - db (0.1f);
        INFO (f << " Hz: " << measured << " dB, curve " << CabVoicing::responseDb (s, sr, f));
        CHECK_NEAR (measured, CabVoicing::responseDb (s, sr, f), 0.3);
    }
}

TEST ("doubler widens a mono signal")
{
    Doubler d;
    d.prepare (sr);
    auto in = sine (220.0, sr, 48000, 0.3f);
    // Some movement in the source, so delayed copies differ from the dry signal.
    for (size_t i = 0; i < in.size(); ++i)
        in[i] *= 0.6f + 0.4f * (float) std::sin (i * 0.0007);
    std::vector<float> l (in.size()), r (in.size());
    for (size_t i = 0; i < in.size(); i += 256)
        d.process (in.data() + i, l.data() + i, r.data() + i, (int) std::min<size_t> (256, in.size() - i), 1.0f, 1.0f, 16.0f, 0.5f);

    double lr = 0, ll = 0, rr = 0;
    for (size_t i = 4800; i < l.size(); ++i)
    {
        lr += l[i] * r[i]; ll += l[i] * l[i]; rr += r[i] * r[i];
    }
    const double correlation = lr / std::sqrt (ll * rr);
    INFO ("L/R correlation " << correlation);
    CHECK_LT (correlation, 0.9);
    CHECK (finite (l.data(), (int) l.size()) && finite (r.data(), (int) r.size()));
    CHECK_NEAR (db (rms (l, 4800)), db (rms (in, 4800)), 6.0);
}

TEST ("NAM: A1 and A2 captures load and play, also resampled")
{
    for (const char* name : { "wavenet_a1_standard.nam", "A2.nam" })
    {
        for (double rate : { 48000.0, 44100.0, 96000.0 })
        {
            std::string error;
            const auto path = std::string (NAM_EXAMPLE_MODELS) + "/" + name;
            auto amp = NamAmp::load (path, rate, 512, error);
            CHECK (amp != nullptr);
            if (amp == nullptr)
            {
                INFO (name << ": " << error);
                continue;
            }
            auto x = sine (220.0, rate, (int) rate, 0.2f);
            const auto t0 = std::chrono::steady_clock::now();
            processInBlocks (x, 512, [&] (float* d, int n) { amp->process (d, n); });
            const double seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
            INFO (name << " @ " << rate << ": latency " << amp->getLatency() << ", level " << db (rms (x, (int) rate / 2))
                       << " dB, CPU " << seconds * 100.0 << " % of one core");
            CHECK (finite (x.data(), (int) x.size()));
            CHECK_GT (rms (x, (int) rate / 2), 1.0e-4f);
            CHECK_LT (seconds * 100.0, cpuBudget (40.0));
        }
    }
}

TEST ("NAM: broken file is reported, not crashed")
{
    std::string error;
    auto amp = NamAmp::load ("/nonexistent/model.nam", 48000.0, 512, error);
    CHECK (amp == nullptr);
    CHECK (! error.empty());
}

TEST ("tuner: accurate on every string, no octave errors on plucks")
{
    PitchDetector d;
    // Standard tuning plus drop C and a bass low E.
    for (double f : { 41.2, 65.41, 82.41, 110.0, 146.83, 196.0, 246.94, 329.63, 659.26 })
    {
        const auto x = sine (f, sr, 4096, 0.2f);
        const double cents = 1200.0 * std::log2 (d.detect (x.data(), 4096, sr) / f);
        if (std::abs (cents) > 0.5)
            INFO (f << " Hz sine: " << cents << " cents");
        CHECK_LT (std::abs (cents), 0.5);

        // Plucked string: strong harmonics, the fundamental not the loudest.
        std::vector<float> pluck (4096);
        for (int h = 1; h <= 8; ++h)
        {
            const auto partial = sine (f * h, sr, 4096, (h == 2 ? 0.3f : 0.15f) / (float) h);
            for (size_t i = 0; i < pluck.size(); ++i)
                pluck[i] += partial[i];
        }
        const double pluckCents = 1200.0 * std::log2 (d.detect (pluck.data(), 4096, sr) / f);
        if (std::abs (pluckCents) > 1.0)
            INFO (f << " Hz pluck: " << pluckCents << " cents");
        CHECK_LT (std::abs (pluckCents), 1.0);
    }

    const auto note = PitchDetector::noteFor (82.41 * std::pow (2.0, 7.0 / 1200.0));
    CHECK (std::string (PitchDetector::noteName (note.midi)) == "E");
    CHECK_NEAR (note.cents, 7.0, 0.2);

    std::vector<float> silence (4096, 0.0f);
    CHECK (d.detect (silence.data(), 4096, sr) == 0.0);
}

TEST ("delay: echo lands on time, feedback decays, ping-pong alternates")
{
    StereoDelay d;
    d.prepare (sr);
    const int len = (int) sr;
    std::vector<float> l ((size_t) len, 0.0f), r ((size_t) len, 0.0f);
    l[0] = r[0] = 1.0f;
    d.process (l.data(), r.data(), len, 250.0f, 0.5f, 1.0f, 16000.0f, false);

    auto peakNear = [&] (const std::vector<float>& v, int centre) {
        float m = 0.0f;
        for (int i = centre - 40; i <= centre + 40; ++i)
            m = std::max (m, std::abs (v[(size_t) i]));
        return m;
    };
    const int t = (int) (0.25 * sr);
    const float first = peakNear (l, t), second = peakNear (l, 2 * t);
    INFO ("echo 1 " << db (first) << " dB, echo 2 " << db (second) << " dB");
    CHECK_GT (first, 0.3f);
    CHECK_NEAR (db (second) - db (first), db (0.5f), 2.0);
    CHECK_LT (peakNear (l, t / 2), 0.01f); // nothing between echoes

    StereoDelay pp;
    pp.prepare (sr);
    std::vector<float> pl ((size_t) len, 0.0f), pr ((size_t) len, 0.0f);
    pl[0] = pr[0] = 1.0f;
    pp.process (pl.data(), pr.data(), len, 250.0f, 0.6f, 1.0f, 16000.0f, true);
    INFO ("ping-pong: L1 " << db (peakNear (pl, t)) << ", R1 " << db (peakNear (pr, t)) << ", R2 " << db (peakNear (pr, 2 * t)));
    CHECK_GT (peakNear (pl, t), 10.0f * peakNear (pr, t));
    CHECK_GT (peakNear (pr, 2 * t), 10.0f * peakNear (pl, 2 * t));
}

TEST ("reverb: Decay sets the ring time, stereo, stable at the largest size")
{
    auto decayTime = [] (float decay) {
        Reverb rv;
        rv.prepare (sr);
        const int len = (int) (sr * 10);
        std::vector<float> l ((size_t) len, 0.0f), r ((size_t) len, 0.0f);
        l[0] = r[0] = 1.0f;
        for (int i = 0; i < len; i += 512)
            rv.process (l.data() + i, r.data() + i, std::min (512, len - i), 0.5f, decay, 0.0f, 8000.0f, 1.0f);
        // Time until the 50 ms RMS window falls 30 dB below its early level; doubled for an RT60 estimate.
        const int w = (int) (sr * 0.05);
        const float early = rms (l.data() + (int) (sr * 0.05), w);
        for (int i = (int) (sr * 0.05); i + w < len; i += w)
            if (rms (l.data() + i, w) < early * 0.0316f)
                return 2.0 * i / sr;
        return 99.0;
    };
    const double small = decayTime (0.6f), large = decayTime (4.0f);
    INFO ("RT60 estimate: decay 0.6 s -> " << small << " s, decay 4 s -> " << large << " s");
    CHECK_LT (small, 1.2);
    CHECK_GT (large, 2.0);
    CHECK_LT (large, 6.0);

    Reverb rv;
    rv.prepare (sr);
    auto l = sine (220.0, sr, 96000, 0.5f), r = l;
    for (int i = 0; i < 96000; i += 256)
        rv.process (l.data() + i, r.data() + i, 256, 1.0f, 10.0f, 40.0f, 16000.0f, 1.0f);
    double lr = 0, ll = 0, rr = 0;
    for (size_t i = 48000; i < l.size(); ++i)
    {
        lr += l[i] * r[i]; ll += l[i] * l[i]; rr += r[i] * r[i];
    }
    INFO ("L/R correlation " << lr / std::sqrt (ll * rr) << ", peak " << db (*std::max_element (l.begin(), l.end())) << " dB");
    CHECK (finite (l.data(), 96000) && finite (r.data(), 96000));
    CHECK_LT (*std::max_element (l.begin(), l.end()), 4.0f);
    CHECK_LT (lr / std::sqrt (ll * rr), 0.95);
}

TEST ("delay + reverb: cheap enough")
{
    StereoDelay d;
    Reverb rv;
    d.prepare (sr);
    rv.prepare (sr);
    auto l = sine (220.0, sr, (int) sr * 10, 0.3f), r = l;
    const auto t0 = std::chrono::steady_clock::now();
    for (size_t i = 0; i + 128 <= l.size(); i += 128)
    {
        d.process (l.data() + i, r.data() + i, 128, 380.0f, 0.4f, 0.3f, 4000.0f, true);
        rv.process (l.data() + i, r.data() + i, 128, 0.5f, 1.5f, 20.0f, 6000.0f, 0.3f);
    }
    const double seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    INFO (seconds * 10.0 << " % of one core");
    CHECK_LT (seconds * 10.0, cpuBudget (3.0));
}

TEST ("limiter: nothing above the ceiling, quiet signals untouched")
{
    Limiter lim;
    lim.prepare (sr);
    auto l = sine (110.0, sr, 48000, 2.0f), r = sine (110.0, sr, 48000, 1.5f);
    processInBlocks (l, 256, [] (float*, int) {});
    for (int i = 0; i < 48000; i += 256)
        lim.process (l.data() + i, r.data() + i, std::min (256, 48000 - i), -1.0f);
    float peak = 0.0f;
    for (size_t i = 0; i < l.size(); ++i)
        peak = std::max ({ peak, std::abs (l[i]), std::abs (r[i]) });
    INFO ("peak after limiter " << db (peak) << " dB");
    CHECK_LT (db (peak), -0.99);

    Limiter quiet;
    quiet.prepare (sr);
    auto a = sine (220.0, sr, 4800, 0.3f), b = a;
    const auto ref = a;
    quiet.process (a.data(), b.data(), 4800, -1.0f);
    CHECK_NEAR (rms (a), rms (ref), 1.0e-6);
}

// --- Reverb: real space (convolution) -----------------------------------------------------------

namespace
{
// A synthetic space: stereo decaying noise with a given RT60.
SpaceIr syntheticSpace (float rt60, double rate = sr, float seconds = 3.0f)
{
    SpaceIr ir;
    ir.rate = rate;
    ir.buffer.setSize (2, (int) (rate * seconds));
    juce::Random rng (11);
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < ir.buffer.getNumSamples(); ++i)
            ir.buffer.setSample (ch, i, (rng.nextFloat() * 2.0f - 1.0f) * std::pow (10.0f, -3.0f * (float) (i / rate) / rt60));
    ir.rt60 = SpaceReverb::measureRt60 (ir.buffer, rate);
    return ir;
}

// Runs silence through until the convolution plays the IR of `length` samples (its background thread prepares it,
// slower on a busy machine; a fixed sleep was not always enough), then past the crossfade.
void settle (SpaceReverb& rv, int length)
{
    std::vector<float> l (128, 0.0f), r (128, 0.0f);
    const auto deadline = juce::Time::getMillisecondCounter() + 20000;
    while (rv.getPlayingLength() != length && juce::Time::getMillisecondCounter() < deadline)
    {
        rv.process (l.data(), r.data(), 128, 0.0f, 1.0f);
        juce::Thread::sleep (2);
    }
    if (rv.getPlayingLength() != length)
        INFO ("plays " << rv.getPlayingLength() << " samples, loaded " << length);
    CHECK (rv.getPlayingLength() == length);
    for (int k = 0; k < 60; ++k)
        rv.process (l.data(), r.data(), 128, 0.0f, 1.0f);
    rv.reset();
}

// RT60 of a recorded response from its Schroeder decay (both channels).
float responseRt60 (const std::vector<float>& l, const std::vector<float>& r, int from)
{
    juce::AudioBuffer<float> b (2, (int) l.size() - from);
    b.copyFrom (0, 0, l.data() + from, b.getNumSamples());
    b.copyFrom (1, 0, r.data() + from, b.getNumSamples());
    return SpaceReverb::measureRt60 (b, sr);
}
} // namespace

TEST ("space reverb: shaping keeps the decay, Decay shortens it, Size stretches it")
{
    const auto ir = syntheticSpace (1.5f);
    CHECK_NEAR (ir.rt60, 1.5, 0.15);

    const auto natural = SpaceReverb::shape (ir, sr, 0.5f, 10.0f, 16000.0f);
    CHECK_NEAR (natural.naturalRt60, ir.rt60, 1.0e-3);
    CHECK_NEAR (SpaceReverb::measureRt60 (natural.buffer, sr), ir.rt60, 0.2);

    const auto shorter = SpaceReverb::shape (ir, sr, 0.5f, 0.5f, 16000.0f);
    CHECK_NEAR (SpaceReverb::measureRt60 (shorter.buffer, sr), 0.5, 0.08);
    CHECK_LT (shorter.seconds, natural.seconds);

    const auto bigger = SpaceReverb::shape (ir, sr, 1.0f, 10.0f, 16000.0f);
    INFO ("natural " << natural.seconds << " s, bigger " << bigger.seconds << " s");
    CHECK_NEAR (bigger.naturalRt60, ir.rt60 * SpaceReverb::stretchFor (1.0f), 1.0e-3);
    CHECK_NEAR (SpaceReverb::measureRt60 (bigger.buffer, sr), ir.rt60 * SpaceReverb::stretchFor (1.0f), 0.35);
    const auto smaller = SpaceReverb::shape (ir, sr, 0.0f, 10.0f, 16000.0f);
    CHECK_LT (SpaceReverb::measureRt60 (smaller.buffer, sr), 0.8f * ir.rt60);

    // A file at another rate plays the same decay.
    const auto at96 = SpaceReverb::shape (syntheticSpace (1.5f, 96000.0), sr, 0.5f, 10.0f, 16000.0f);
    CHECK_NEAR (SpaceReverb::measureRt60 (at96.buffer, sr), 1.5, 0.2);

    // Tone darkens the tail only: the first milliseconds keep their highs.
    const auto dark = SpaceReverb::shape (ir, sr, 0.5f, 10.0f, 1500.0f);
    auto hfRatio = [] (const juce::AudioBuffer<float>& b, int from, int n) {
        double hf = 0.0, all = 0.0;
        for (int i = from + 1; i < from + n; ++i)
        {
            const double d = b.getSample (0, i) - b.getSample (0, i - 1);
            hf += d * d;
            all += (double) b.getSample (0, i) * b.getSample (0, i);
        }
        return hf / std::max (all, 1.0e-12);
    };
    CHECK_LT (hfRatio (dark.buffer, 24000, 4800), 0.5 * hfRatio (natural.buffer, 24000, 4800));
    CHECK_GT (hfRatio (dark.buffer, 0, 120), 0.6 * hfRatio (natural.buffer, 0, 120));

    // Envelope for the picture: starts near the peak, ends far below.
    CHECK ((int) natural.envelopeDb.size() == SpaceReverb::envelopePoints);
    CHECK_GT (natural.envelopeDb.front(), -12.0f);
    CHECK_LT (natural.envelopeDb.back(), -40.0f);
}

TEST ("space reverb: plays the IR's decay, pre-delay on time, mix 0 is dry, cheap")
{
    const auto ir = syntheticSpace (1.2f);
    SpaceReverb rv;
    rv.prepare (sr, 128);
    auto shaped = SpaceReverb::shape (ir, sr, 0.5f, 10.0f, 16000.0f);
    const int irLength = shaped.buffer.getNumSamples();
    rv.load (std::move (shaped.buffer), sr);
    settle (rv, irLength);

    // An impulse with 40 ms pre-delay: nothing before, the space's decay after.
    const int len = (int) sr * 3;
    std::vector<float> l ((size_t) len, 0.0f), r ((size_t) len, 0.0f);
    l[0] = r[0] = 1.0f;
    for (int i = 0; i < len; i += 128)
        rv.process (l.data() + i, r.data() + i, std::min (128, len - i), 40.0f, 1.0f);
    int onset = -1;
    for (int i = 1; i < len && onset < 0; ++i)
        if (std::abs (l[(size_t) i]) > 1.0e-3f || std::abs (r[(size_t) i]) > 1.0e-3f)
            onset = i;
    INFO ("onset " << onset / sr * 1000.0 << " ms");
    CHECK_NEAR (onset / sr * 1000.0, 40.0, 1.5);
    CHECK_NEAR (responseRt60 (l, r, std::max (onset, 1)), 1.2, 0.15);
    // Stereo: the two sides are different reflections.
    double corr = 0.0, el = 0.0, er = 0.0;
    for (int i = std::max (onset, 1); i < std::max (onset, 1) + 24000; ++i)
    {
        corr += (double) l[(size_t) i] * r[(size_t) i];
        el += (double) l[(size_t) i] * l[(size_t) i];
        er += (double) r[(size_t) i] * r[(size_t) i];
    }
    CHECK_LT (std::abs (corr) / std::sqrt (el * er + 1.0e-20), 0.3);

    // Mix 0: exactly the input.
    auto a = sine (220.0, sr, 4800, 0.3f), b = a;
    const auto ref = a;
    rv.process (a.data(), b.data(), 4800, 20.0f, 0.0f);
    float maxDiff = 0.0f;
    for (size_t i = 0; i < a.size(); ++i)
        maxDiff = std::max ({ maxDiff, std::abs (a[i] - ref[i]), std::abs (b[i] - ref[i]) });
    CHECK_LT (maxDiff, 1.0e-7f);

    // CPU at the longest IR (6 s) in 128-sample blocks.
    SpaceReverb big;
    big.prepare (sr, 128);
    auto longest = SpaceReverb::shape (syntheticSpace (5.0f, sr, 8.0f), sr, 0.5f, 20.0f, 16000.0f);
    CHECK_NEAR (longest.seconds, SpaceReverb::maxSeconds, 0.01);
    const int longestLength = longest.buffer.getNumSamples();
    big.load (std::move (longest.buffer), sr);
    settle (big, longestLength);
    auto x = sine (220.0, sr, (int) sr * 10, 0.3f), y = x;
    const auto t0 = std::chrono::steady_clock::now();
    for (size_t i = 0; i + 128 <= x.size(); i += 128)
        big.process (x.data() + i, y.data() + i, 128, 20.0f, 0.3f);
    const double seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    INFO (seconds * 10.0 << " % of one core for a 6 s space");
    CHECK_LT (seconds * 10.0, cpuBudget (5.0));
    CHECK (finite (x.data(), (int) x.size()) && finite (y.data(), (int) y.size()));
}

TEST ("space reverb: wet level sits next to the algorithmic reverb at the same Mix")
{
    // Noise bursts through both at Mix 1 with a similar decay: the tails should be within a few dB.
    const auto ir = syntheticSpace (1.5f);
    SpaceReverb rv;
    rv.prepare (sr, 128);
    auto shaped = SpaceReverb::shape (ir, sr, 0.5f, 10.0f, 16000.0f);
    const int irLength = shaped.buffer.getNumSamples();
    rv.load (std::move (shaped.buffer), sr);
    settle (rv, irLength);
    Reverb algo;
    algo.prepare (sr);

    juce::Random rng (3);
    const int len = (int) sr * 2;
    std::vector<float> l1 ((size_t) len, 0.0f);
    for (int i = 0; i < (int) sr / 2; ++i)
        l1[(size_t) i] = 0.2f * (rng.nextFloat() * 2.0f - 1.0f);
    auto r1 = l1, l2 = l1, r2 = l1;
    for (int i = 0; i < len; i += 128)
    {
        rv.process (l1.data() + i, r1.data() + i, 128, 0.0f, 1.0f);
        algo.process (l2.data() + i, r2.data() + i, 128, 0.5f, 1.5f, 0.0f, 16000.0f, 1.0f);
    }
    const float space = rms (l1, (int) sr / 2), synthetic = rms (l2, (int) sr / 2);
    INFO ("tail: space " << db (space) << " dB, algorithmic " << db (synthetic) << " dB");
    CHECK_NEAR (db (space), db (synthetic), 3.0);
}

TEST ("delay line: a read just past the wrap stays inside the buffer")
{
    // 960 samples written, a delay a hair over 960: the position is a tiny bit below zero, and adding the
    // size rounds it up to the size itself. That is sample 0, not the float after the buffer.
    DelayLine d;
    d.resize (9608);
    for (int i = 0; i < 960; ++i)
        d.push ((float) (i + 1));
    CHECK_NEAR (d.read (std::nextafter (960.0f, 1000.0f)), 1.0f, 1.0e-3);
}
