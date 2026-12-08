#include "SynthKits.h"

#include "shared/core/Biquad.h"

#include <cmath>

namespace diesl::drums
{

const char* kitChoiceName (KitChoice k)
{
    static const char* names[numKitChoices] { "Acoustic (DRSKit)", "House (built in)", "Synthwave", "Ambient earthy", "Lo-fi",
                                              "80s pop A", "80s pop B", "80s pop C", "80s pop D", "80s gated",
                                              "Ambient space", "House TR-8", "Techno Airbase" };
    return names[juce::jlimit (0, numKitChoices - 1, (int) k)];
}

const char* kitChoiceDescription (KitChoice k)
{
    static const char* text[numKitChoices] {
        "a real acoustic kit, recorded with 13 mics (a 2.6 GB download, about 1.8 GB on disk)",
        "a 909-style machine: punchy kick, clap on the rim pad, crisp hats (built in)",
        "an 80s machine: tight kick, snare in a big gated room, Simmons toms (built in)",
        "earthy, soft and deep for slow songs: round kick, brushed snare, woody rim, swelling cymbals (built in)",
        "dusty and crushed, like a sampled record: soft boomy kick, boxy snare, dark hats (built in)",
        "80s Pop Drums kit A: punchy drum machine with a deep tom drop (a free 58 MB download)",
        "80s Pop Drums kit B: a snappier machine, sidestick and cymbal (a free 58 MB download)",
        "80s Pop Drums kit C: bright and roomy, two crashes (a free 58 MB download)",
        "80s Pop Drums kit D: the full kit, crash and ride (a free 58 MB download)",
        "the synthwave kit: a big gated snare from a real 80s reverb, kit D around it (a free 58 MB download)",
        "the ambient kit far out: every hit floats in a huge, bright space (built in)",
        "Roland TR-8, the 808 and 909 remade: deep kick, 909 clap and hats, cowbell (a free 252 MB download)",
        "Jomox Airbase 99, a 909-style techno machine: hard kick, snappy snare, metallic hats (the same download)",
    };
    return text[juce::jlimit (0, numKitChoices - 1, (int) k)];
}

namespace
{
    constexpr double twoPi = juce::MathConstants<double>::twoPi;
    using Signal = std::vector<float>;

    // The kit's own space, rendered into the room stems: a small Freeverb-style reverb (eight damped combs, four
    // allpasses, a stereo spread), optionally gated like an 80s snare.
    struct Room
    {
        double seconds = 0.8;  // RT60
        double damping = 6000; // Hz, the tail darkens above it
        double gate = 0.0;     // seconds the room stays open, 0: not gated
    };

    // What one hit sounds like: the dry signal (mono, or a stereo pair for cymbals) and how much of it goes to the
    // overheads (width) and to the room.
    struct Recipe
    {
        Signal left, right; // right empty: mono, the close mic; else a stereo cymbal with no close mic
        float overheads = 0.3f;
        float room = 0.25f;
    };

    float expEnv (double t, double tau) { return (float) std::exp (-t / tau); }
    // A short linear rise, so soft sounds do not click.
    float attack (double t, double seconds) { return seconds <= 0.0 ? 1.0f : (float) juce::jmin (1.0, t / seconds); }

    void filter (Signal& x, Biquad::Type type, double sr, double freq, double q = 0.707)
    {
        Biquad b;
        b.set (type, sr, freq, q);
        b.process (x.data(), (int) x.size());
    }

    Signal noise (int n, juce::Random& rng)
    {
        Signal x ((size_t) n);
        for (auto& v : x)
            v = rng.nextFloat() * 2.0f - 1.0f;
        return x;
    }

    // Six detuned square waves, the 808 / 909 cymbal source (frequencies scaled by spread).
    Signal metal (int n, double sr, double spread, juce::Random& rng)
    {
        static const double base[] { 205.3, 304.4, 369.6, 522.7, 540.0, 800.0 };
        Signal x ((size_t) n, 0.0f);
        for (double f : base)
        {
            const double inc = f * spread / sr;
            double phase = rng.nextDouble();
            for (int i = 0; i < n; ++i)
            {
                x[(size_t) i] += phase < 0.5 ? 1.0f / 6.0f : -1.0f / 6.0f;
                phase += inc;
                phase -= std::floor (phase);
            }
        }
        return x;
    }

    // A sine whose pitch falls from f0 * (1 + drop) towards f0 with the time constant pitchTau.
    Signal sweep (int n, double sr, double f0, double drop, double pitchTau, double ampTau, double attackSeconds = 0.0005)
    {
        Signal x ((size_t) n);
        double phase = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const double t = i / sr;
            x[(size_t) i] = (float) std::sin (phase) * expEnv (t, ampTau) * attack (t, attackSeconds);
            phase += twoPi * f0 * (1.0 + drop * std::exp (-t / pitchTau)) / sr;
        }
        return x;
    }

    void addScaled (Signal& to, const Signal& x, float gain)
    {
        for (size_t i = 0; i < std::min (to.size(), x.size()); ++i)
            to[i] += gain * x[i];
    }

    void shape (Signal& x, double tau, double attackSeconds, double sr, double delaySeconds = 0.0)
    {
        for (size_t i = 0; i < x.size(); ++i)
        {
            const double t = (double) i / sr - delaySeconds;
            x[i] *= t < 0.0 ? 0.0f : expEnv (t, tau) * attack (t, attackSeconds);
        }
    }

    void drive (Signal& x, float amount)
    {
        const float norm = 1.0f / std::tanh (amount);
        for (auto& v : x)
            v = std::tanh (v * amount) * norm;
    }

    void scaleTo (Signal& x, float peakWanted)
    {
        float p = 0.0f;
        for (auto v : x)
            p = std::max (p, std::abs (v));
        if (p > 0.0f)
            for (auto& v : x)
                v *= peakWanted / p;
    }

    int samples (double seconds, double sr) { return (int) (seconds * sr); }

    // The sampler-and-record treatment: fewer bits, a lower sample rate (held, so it aliases a little), the top
    // rolled off and a little saturation.
    void crush (Signal& x, double sr, int bits, double holdRate, double topHz)
    {
        if (x.empty())
            return;
        filter (x, Biquad::Type::lowPass, sr, topHz);
        const float steps = (float) (1 << (bits - 1));
        const double step = holdRate / sr;
        double phase = 1.0;
        float held = 0.0f;
        float p = 0.0f;
        for (auto v : x)
            p = std::max (p, std::abs (v));
        const float norm = p > 0.0f ? 1.0f / p : 1.0f;
        for (auto& v : x)
        {
            phase += step;
            if (phase >= 1.0)
            {
                phase -= 1.0;
                held = std::round (v * norm * steps) / steps / norm;
            }
            v = held;
        }
        filter (x, Biquad::Type::lowPass, sr, topHz * 1.2);
        drive (x, 1.4f);
    }

    // --- The pieces, per kit --------------------------------------------------------------------------
    // v: the layer's velocity (0..1): harder hits are louder, brighter and have more attack.

    Recipe kick (KitChoice k, float v, double sr, juce::Random& rng)
    {
        Recipe r;
        if (k == KitChoice::lofi)
        {
            // Soft and boomy, the click rounded off.
            r.left = sweep (samples (0.6, sr), sr, 52.0, 1.0 + 0.4 * v, 0.025, 0.2 + 0.05 * v, 0.001);
            auto thump = noise (samples (0.02, sr), rng);
            filter (thump, Biquad::Type::lowPass, sr, 1500);
            shape (thump, 0.004, 0.0, sr);
            addScaled (r.left, thump, 0.2f + 0.2f * v);
            drive (r.left, 1.6f);
            r.overheads = 0.1f;
            r.room = 0.15f;
            return r;
        }
        if (k == KitChoice::ambient)
        {
            // Round and deep: a slow start, a low sweep, no click.
            r.left = sweep (samples (1.4, sr), sr, 44.0, 0.8 + 0.3 * v, 0.06, 0.45 + 0.1 * v, 0.004);
            auto thump = noise (samples (0.05, sr), rng);
            filter (thump, Biquad::Type::lowPass, sr, 700);
            shape (thump, 0.012, 0.002, sr);
            addScaled (r.left, thump, 0.15f * v);
            filter (r.left, Biquad::Type::lowPass, sr, 500 + 300 * v);
            r.overheads = 0.15f;
            r.room = 0.3f;
            return r;
        }
        const bool house = k == KitChoice::house;
        r.left = sweep (samples (house ? 0.9 : 0.7, sr), sr, house ? 48.0 : 54.0, house ? 2.6 : 1.9, house ? 0.025 : 0.02,
                        (house ? 0.26 : 0.2) + 0.06 * v);
        auto click = noise (samples (0.01, sr), rng);
        filter (click, Biquad::Type::highPass, sr, 1500);
        shape (click, 0.0025, 0.0, sr);
        addScaled (r.left, click, 0.25f + 0.35f * v);
        drive (r.left, 1.2f + 0.8f * v);
        r.overheads = 0.12f;
        r.room = house ? 0.12f : 0.2f;
        return r;
    }

    Recipe snare (KitChoice k, float v, double sr, juce::Random& rng)
    {
        Recipe r;
        if (k == KitChoice::lofi)
        {
            // Boxy: more body than wires, the wires dark.
            const int n = samples (0.45, sr);
            r.left = sweep (n, sr, 190.0, 0.2, 0.015, 0.07);
            auto wires = noise (n, rng);
            filter (wires, Biquad::Type::highPass, sr, 600);
            filter (wires, Biquad::Type::lowPass, sr, 3500 + 1500 * v);
            shape (wires, 0.12, 0.0, sr);
            addScaled (r.left, wires, 0.6f + 0.3f * v);
            drive (r.left, 1.8f);
            r.overheads = 0.25f;
            r.room = 0.3f;
            return r;
        }
        if (k == KitChoice::ambient)
        {
            // A brushed snare: soft noise, a little body, a slow start.
            auto brush = noise (samples (0.9, sr), rng);
            filter (brush, Biquad::Type::highPass, sr, 450);
            filter (brush, Biquad::Type::lowPass, sr, 3500 + 2500 * v);
            shape (brush, 0.16 + 0.08 * v, 0.006, sr);
            r.left = sweep (samples (0.9, sr), sr, 165.0, 0.2, 0.02, 0.08, 0.003);
            for (auto& s : r.left)
                s *= 0.35f;
            addScaled (r.left, brush, 0.9f);
            r.overheads = 0.35f;
            r.room = 0.55f;
            return r;
        }
        const bool house = k == KitChoice::house;
        const int n = samples (house ? 0.5 : 0.6, sr);
        r.left = sweep (n, sr, house ? 185.0 : 200.0, 0.25, 0.015, 0.06);
        addScaled (r.left, sweep (n, sr, 330.0, 0.15, 0.01, 0.045), 0.6f);
        auto snares = noise (n, rng);
        filter (snares, Biquad::Type::highPass, sr, house ? 1200 : 800);
        filter (snares, Biquad::Type::lowPass, sr, 7000 + 3000 * v);
        shape (snares, house ? 0.11 : 0.16, 0.0, sr);
        addScaled (r.left, snares, 0.7f + 0.4f * v);
        drive (r.left, 1.3f);
        r.overheads = 0.3f;
        // The 80s snare lives in its gated room.
        r.room = house ? 0.3f : 1.0f;
        return r;
    }

    // The rim pad: a woody click (the 808 rim shot, a little brighter, in the machine kits).
    Recipe rim (KitChoice k, float v, double sr, juce::Random& rng)
    {
        Recipe r;
        if (k == KitChoice::house || k == KitChoice::synthwave)
        {
            r.left = sweep (samples (0.15, sr), sr, 1700.0, 0.05, 0.003, 0.009, 0.0002);
            addScaled (r.left, sweep (samples (0.15, sr), sr, 470.0, 0.05, 0.003, 0.012, 0.0002), 0.6f);
            auto tick = noise (samples (0.01, sr), rng);
            filter (tick, Biquad::Type::highPass, sr, 4000);
            shape (tick, 0.002, 0.0, sr);
            addScaled (r.left, tick, 0.4f * v);
            r.overheads = 0.3f;
            r.room = k == KitChoice::house ? 0.2f : 0.5f;
            return r;
        }
        {
            r.left = sweep (samples (0.3, sr), sr, 1100.0, 0.1, 0.005, 0.014, 0.0003);
            addScaled (r.left, sweep (samples (0.3, sr), sr, 1900.0, 0.1, 0.004, 0.008, 0.0003), 0.5f);
            auto tick = noise (samples (0.02, sr), rng);
            filter (tick, Biquad::Type::bandPass, sr, 3000, 1.5);
            shape (tick, 0.003, 0.0, sr);
            addScaled (r.left, tick, 0.3f * v);
            r.overheads = 0.3f;
            r.room = 0.6f;
            return r;
        }
    }

    // The clap pad: three quick claps and a tail (softer and darker in the ambient and lo-fi kits).
    Recipe clap (KitChoice k, float v, double sr, juce::Random& rng)
    {
        Recipe r;
        const bool soft = k == KitChoice::ambient || k == KitChoice::ambientSpace || k == KitChoice::lofi;
        const int n = samples (0.6, sr);
        auto source = noise (n, rng);
        filter (source, Biquad::Type::bandPass, sr, (soft ? 850 : 1150) + 200 * v, 1.3);
        filter (source, Biquad::Type::highPass, sr, 600);
        r.left.assign ((size_t) n, 0.0f);
        // Three quick claps, then the tail.
        for (int c = 0; c < 4; ++c)
        {
            const double start = 0.0095 * c + rng.nextDouble() * 0.002;
            const double tau = c < 3 ? 0.0035 : (k == KitChoice::house ? 0.11 : 0.15);
            for (int i = 0; i < n; ++i)
            {
                const double t = i / sr - start;
                if (t >= 0.0)
                    r.left[(size_t) i] += source[(size_t) i] * expEnv (t, tau) * (c < 3 ? 1.0f : 0.8f);
            }
        }
        r.overheads = 0.4f;
        r.room = k == KitChoice::house ? 0.35f : 0.7f;
        return r;
    }

    // The perc pad: an 808 cowbell in the machine kits, a shaker in the soft ones.
    Recipe perc (KitChoice k, float v, double sr, juce::Random& rng)
    {
        Recipe r;
        if (k == KitChoice::house || k == KitChoice::synthwave)
        {
            const int n = samples (0.4, sr);
            r.left.assign ((size_t) n, 0.0f);
            for (double f : { 540.0, 800.0 })
            {
                double phase = 0.0;
                for (int i = 0; i < n; ++i)
                {
                    const double t = i / sr;
                    r.left[(size_t) i] += (phase < 0.5 ? 0.5f : -0.5f) * (0.75f * expEnv (t, 0.012) + 0.25f * expEnv (t, 0.09));
                    phase += f / sr;
                    phase -= std::floor (phase);
                }
            }
            filter (r.left, Biquad::Type::bandPass, sr, 2600, 0.9);
            r.overheads = 0.35f;
            r.room = 0.3f;
            return r;
        }
        const int n = samples (0.18, sr);
        r.left = noise (n, rng);
        filter (r.left, Biquad::Type::highPass, sr, 5000);
        filter (r.left, Biquad::Type::lowPass, sr, k == KitChoice::lofi ? 9000 : 12000);
        for (int i = 0; i < n; ++i)
        {
            const double t = i / sr;
            r.left[(size_t) i] *= attack (t, 0.02) * expEnv (t, 0.035) * (0.6f + 0.4f * v);
        }
        r.overheads = 0.5f;
        r.room = 0.5f;
        return r;
    }

    Recipe hihat (KitChoice k, Hit hit, float v, double sr, juce::Random& rng)
    {
        Recipe r;
        const bool open = hit == Hit::hatOpen, pedal = hit == Hit::hatPedal;
        const double length = open ? (k == KitChoice::ambient ? 1.6 : 1.2) : 0.3;
        const int n = samples (length, sr);
        if (k == KitChoice::lofi)
        {
            r.left = noise (n, rng);
            filter (r.left, Biquad::Type::bandPass, sr, 6000, 0.8);
            filter (r.left, Biquad::Type::lowPass, sr, 8000);
            shape (r.left, open ? 0.3 : (pedal ? 0.025 : 0.035 + 0.01 * v), 0.001, sr);
        }
        else if (k == KitChoice::ambient)
        {
            r.left = noise (n, rng);
            filter (r.left, Biquad::Type::bandPass, sr, 7500, 0.6);
            filter (r.left, Biquad::Type::lowPass, sr, 10000);
            shape (r.left, open ? 0.5 : (pedal ? 0.03 : 0.045), 0.002, sr);
        }
        else
        {
            r.left = metal (n, sr, k == KitChoice::house ? 1.0 : 1.3, rng);
            addScaled (r.left, noise (n, rng), k == KitChoice::house ? 0.35f : 0.8f);
            filter (r.left, Biquad::Type::bandPass, sr, 9000, 0.8);
            filter (r.left, Biquad::Type::highPass, sr, pedal ? 4500 : 6500);
            shape (r.left, open ? 0.32 : (pedal ? 0.02 : 0.03 + 0.012 * v), 0.0, sr);
        }
        scaleTo (r.left, pedal ? 0.35f : 0.5f);
        r.overheads = 0.5f;
        r.room = k == KitChoice::house ? 0.15f : 0.3f;
        return r;
    }

    Recipe tom (KitChoice k, int which, float v, double sr, juce::Random& rng)
    {
        Recipe r;
        static const double house[] { 190.0, 135.0, 95.0 }, synthwave[] { 240.0, 170.0, 120.0 }, ambient[] { 150.0, 110.0, 80.0 },
                            lofi[] { 170.0, 125.0, 90.0 };
        if (k == KitChoice::synthwave)
        {
            // Simmons: a long pitch dive and a burst of noise.
            const double f = synthwave[which];
            r.left = sweep (samples (1.0, sr), sr, f * 0.55, 0.9, 0.12, 0.3 + 0.05 * v);
            auto hit = noise (samples (0.1, sr), rng);
            filter (hit, Biquad::Type::lowPass, sr, 4000);
            shape (hit, 0.03, 0.0, sr);
            addScaled (r.left, hit, 0.35f * v);
            r.overheads = 0.3f;
            r.room = 0.6f;
            return r;
        }
        const bool soft = k == KitChoice::ambient;
        const double f = soft ? ambient[which] : (k == KitChoice::lofi ? lofi[which] : house[which]);
        r.left = sweep (samples (soft ? 1.8 : 0.9, sr), sr, f, soft ? 0.12 : 0.5, soft ? 0.05 : 0.04, soft ? 0.5 : 0.24, soft ? 0.003 : 0.0005);
        auto skin = noise (samples (0.08, sr), rng);
        filter (skin, Biquad::Type::lowPass, sr, soft ? 1500 : 3000);
        shape (skin, soft ? 0.02 : 0.025, soft ? 0.002 : 0.0, sr);
        addScaled (r.left, skin, (soft ? 0.12f : 0.2f) * v);
        r.overheads = 0.25f;
        r.room = soft ? 0.5f : 0.25f;
        return r;
    }

    // Cymbals are stereo with no close mic: the overheads are their sound.
    Recipe cymbal (KitChoice k, Hit hit, float v, double sr, juce::Random& rng)
    {
        Recipe r;
        const bool ambientKit = k == KitChoice::ambient || k == KitChoice::lofi;
        const bool ride = hit == Hit::ride || hit == Hit::rideBell;
        const double tau = ride ? (ambientKit ? 1.5 : (k == KitChoice::synthwave ? 1.1 : 0.8))
                                : (ambientKit ? 1.9 : (k == KitChoice::synthwave ? 1.2 : 0.6)) * (hit == Hit::crash2 ? 1.2 : 1.0);
        const double length = std::min (6.0, tau * 4.0);
        const int n = samples (length, sr);
        for (auto* side : { &r.left, &r.right })
        {
            auto& x = *side;
            x = metal (n, sr, ride ? 2.3 : (hit == Hit::crash2 ? 1.9 : 1.6), rng);
            addScaled (x, noise (n, rng), ride ? 0.3f : 1.0f);
            filter (x, Biquad::Type::highPass, sr, ride ? 3500 : (ambientKit ? 2000 : 4500));
            filter (x, Biquad::Type::lowPass, sr, ambientKit ? 9000 : 15000);
            // The ambient cymbals swell in, like a soft mallet.
            shape (x, tau, ambientKit ? 0.04 : 0.001, sr);
            if (hit == Hit::rideBell)
            {
                Signal bell ((size_t) n, 0.0f);
                for (double f : { 780.0, 1170.0, 1640.0, 2340.0 })
                    addScaled (bell, sweep (n, sr, f * (ambientKit ? 0.9 : 1.0), 0.0, 1.0, ambientKit ? 1.0 : 0.6), 0.25f);
                addScaled (x, bell, 2.0f);
            }
            scaleTo (x, ride ? 0.4f + 0.1f * v : 0.55f);
        }
        r.overheads = 1.0f;
        r.room = ambientKit ? 0.4f : 0.25f;
        return r;
    }

    Recipe pieceRecipe (KitChoice k, Hit hit, float v, double sr, juce::Random& rng);

    Recipe recipe (KitChoice k, Hit hit, float v, double sr, juce::Random& rng)
    {
        // The space kit is the ambient one in a bigger, brighter universe: more of every hit in the overheads and the room.
        auto r = pieceRecipe (k == KitChoice::ambientSpace ? KitChoice::ambient : k, hit, v, sr, rng);
        if (k == KitChoice::ambientSpace)
        {
            r.overheads = std::min (1.0f, r.overheads * 1.6f);
            r.room = std::min (1.5f, r.room * 1.8f + 0.2f);
        }
        if (k == KitChoice::lofi)
            for (auto* x : { &r.left, &r.right })
                crush (*x, sr, 10, 18000.0, 9000.0);
        return r;
    }

    Recipe pieceRecipe (KitChoice k, Hit hit, float v, double sr, juce::Random& rng)
    {
        switch (hit)
        {
            case Hit::kick: return kick (k, v, sr, rng);
            case Hit::snare: return snare (k, v, sr, rng);
            case Hit::sideStick: return rim (k, v, sr, rng);
            case Hit::clap: return clap (k, v, sr, rng);
            case Hit::perc: return perc (k, v, sr, rng);
            case Hit::hatClosed:
            case Hit::hatPedal:
            case Hit::hatOpen: return hihat (k, hit, v, sr, rng);
            case Hit::tom1: return tom (k, 0, v, sr, rng);
            case Hit::tom2: return tom (k, 1, v, sr, rng);
            case Hit::tom3: return tom (k, 2, v, sr, rng);
            case Hit::crash1:
            case Hit::crash2:
            case Hit::ride:
            case Hit::rideBell:
            case Hit::count: break;
        }
        return cymbal (k, hit, v, sr, rng);
    }

    Room roomOf (KitChoice k)
    {
        switch (k)
        {
            default: break;
            case KitChoice::house: return { 0.6, 6000.0, 0.0 };
            case KitChoice::synthwave: return { 2.2, 7000.0, 0.34 };
            case KitChoice::ambient: return { 1.9, 3500.0, 0.0 };
            case KitChoice::ambientSpace: return { 4.5, 11000.0, 0.0 };
            case KitChoice::lofi: return { 0.5, 3000.0, 0.0 };
            case KitChoice::acoustic: break;
        }
        return {};
    }

    // The room of a dry signal, scaled so its peak is level times the dry peak.
    void renderRoom (const Signal& dryL, const Signal& dryR, Signal& outL, Signal& outR, const Room& room, double sr, float level)
    {
        const int n = (int) outL.size();
        const double scale = sr / 44100.0;
        static const int combs[] { 1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617 };
        static const int allpasses[] { 556, 441, 341, 225 };
        const float damp = (float) std::exp (-twoPi * room.damping / sr);
        const int predelay = (int) (0.008 * sr);
        for (int side = 0; side < 2; ++side)
        {
            const auto& dry = side == 0 || dryR.empty() ? dryL : dryR;
            auto& out = side == 0 ? outL : outR;
            std::fill (out.begin(), out.end(), 0.0f);
            for (int c : combs)
            {
                const int d = std::max (1, (int) ((c + side * 23) * scale));
                const float g = (float) std::pow (10.0, -3.0 * d / (room.seconds * sr));
                std::vector<float> line ((size_t) d, 0.0f);
                float store = 0.0f;
                int pos = 0;
                for (int i = 0; i < n; ++i)
                {
                    const int j = i - predelay;
                    const float in = j >= 0 && j < (int) dry.size() ? dry[(size_t) j] : 0.0f;
                    const float y = line[(size_t) pos];
                    store = y * (1.0f - damp) + store * damp;
                    line[(size_t) pos] = in + store * g;
                    pos = (pos + 1) % d;
                    out[(size_t) i] += y;
                }
            }
            for (int a : allpasses)
            {
                const int d = std::max (1, (int) ((a + side * 23) * scale));
                std::vector<float> line ((size_t) d, 0.0f);
                int pos = 0;
                for (int i = 0; i < n; ++i)
                {
                    const float buffered = line[(size_t) pos];
                    const float x = out[(size_t) i];
                    out[(size_t) i] = buffered - x;
                    line[(size_t) pos] = x + buffered * 0.5f;
                    pos = (pos + 1) % d;
                }
            }
            if (room.gate > 0.0)
                for (int i = 0; i < n; ++i)
                {
                    const double t = i / sr - room.gate;
                    if (t > 0.0)
                        out[(size_t) i] *= (float) std::max (0.0, 1.0 - t / 0.012);
                }
        }
        float dryPeak = 0.0f, wetPeak = 0.0f;
        for (const auto* x : { &dryL, &dryR })
            for (auto v : *x)
                dryPeak = std::max (dryPeak, std::abs (v));
        for (const auto* x : { &outL, &outR })
            for (auto v : *x)
                wetPeak = std::max (wetPeak, std::abs (v));
        if (wetPeak > 0.0f)
            for (auto* x : { &outL, &outR })
                for (auto& v : *x)
                    v *= level * dryPeak / wetPeak;
    }

    // One hit as the engine plays it: close, overheads and room, normalised to 16 bit.
    Sample render (const Recipe& r, float strength, const Room& room, double sr)
    {
        const bool stereo = ! r.right.empty();
        const double tail = room.gate > 0.0 ? room.gate + 0.02 : std::min (room.seconds, 2.5);
        const int dryLength = (int) std::max (r.left.size(), r.right.size());
        const int n = dryLength + (int) ((tail + 0.01) * sr);

        Signal close ((size_t) n, 0.0f), ohL ((size_t) n, 0.0f), ohR ((size_t) n, 0.0f), roomL ((size_t) n), roomR ((size_t) n);
        if (stereo)
        {
            for (size_t i = 0; i < r.left.size(); ++i)
                ohL[i] = r.left[i] * r.overheads;
            for (size_t i = 0; i < r.right.size(); ++i)
                ohR[i] = r.right[i] * r.overheads;
        }
        else
        {
            std::copy (r.left.begin(), r.left.end(), close.begin());
            // The overheads: the hit a little further away, slightly apart left and right (width), without the low end.
            Signal far = r.left;
            filter (far, Biquad::Type::highPass, sr, 250);
            const int dl = (int) (0.0003 * sr), dr = (int) (0.0009 * sr);
            for (size_t i = 0; i < far.size(); ++i)
            {
                if (i + (size_t) dl < (size_t) n)
                    ohL[i + (size_t) dl] = far[i] * r.overheads;
                if (i + (size_t) dr < (size_t) n)
                    ohR[i + (size_t) dr] = far[i] * r.overheads * 0.9f;
            }
        }
        renderRoom (r.left, r.right, roomL, roomR, room, sr, r.room);

        // Trim the silent end.
        int frames = n;
        const float floor = 1.0e-4f;
        while (frames > 1)
        {
            const size_t i = (size_t) frames - 1;
            if (std::abs (close[i]) > floor || std::abs (ohL[i]) > floor || std::abs (ohR[i]) > floor
                || std::abs (roomL[i]) > floor || std::abs (roomR[i]) > floor)
                break;
            --frames;
        }
        float peak = 0.0f;
        for (const auto* x : { &close, &ohL, &ohR, &roomL, &roomR })
            for (int i = 0; i < frames; ++i)
                peak = std::max (peak, std::abs ((*x)[(size_t) i]));

        Sample s;
        s.frames = frames;
        s.strength = strength;
        s.gain = peak > 0.0f ? peak / 32767.0f : 1.0f;
        s.data.resize ((size_t) frames * Sample::stems);
        const float toInt = peak > 0.0f ? 32767.0f / peak : 0.0f;
        for (int i = 0; i < frames; ++i)
        {
            const float values[Sample::stems] { close[(size_t) i], ohL[(size_t) i], ohR[(size_t) i], roomL[(size_t) i], roomR[(size_t) i] };
            for (int stem = 0; stem < Sample::stems; ++stem)
                s.data[(size_t) i * Sample::stems + (size_t) stem] = (int16_t) juce::roundToInt (juce::jlimit (-32767.0f, 32767.0f, values[stem] * toInt));
        }
        return s;
    }
} // namespace

void renderKitRoom (const std::vector<float>& dryL, const std::vector<float>& dryR, std::vector<float>& outL, std::vector<float>& outR,
                    double seconds, double damping, double gate, double sampleRate, float level)
{
    renderRoom (dryL, dryR, outL, outR, Room { seconds, damping, gate }, sampleRate, level);
}

std::unique_ptr<Kit> makeSynthKit (KitChoice choice, double sr, const std::function<bool()>& shouldStop)
{
    if (! isSynthKitChoice (choice))
        return nullptr;
    // The ambient kit is dark (nothing above 10 kHz) and rings long: made at 32 kHz it takes a third less memory.
    if (choice == KitChoice::ambient || choice == KitChoice::ambientSpace || choice == KitChoice::lofi)
        sr = std::min (sr, 32000.0);
    auto kit = std::make_unique<Kit>();
    kit->name = kitChoiceName (choice);
    kit->sampleRate = sr;
    // Levelled against the acoustic kit: each kit's presets play the test groove at about -26 dB RMS.
    kit->gain = juce::Decibels::decibelsToGain (choice == KitChoice::house ? -19.0f : choice == KitChoice::synthwave ? -18.5f
                                                    : choice == KitChoice::lofi ? -18.0f : -10.0f);
    const auto room = roomOf (choice);
    juce::Random rng (0xd1e5 + (int) choice); // the same kit every time
    for (int h = 0; h < numHits; ++h)
    {
        if (shouldStop != nullptr && shouldStop())
            return nullptr;
        const auto hit = (Hit) h;
        const bool cymbal = pieceOf (hit) == Piece::crash1 || pieceOf (hit) == Piece::crash2 || pieceOf (hit) == Piece::ride;
        auto& articulation = kit->hits[(size_t) h];
        articulation.hasClose = ! cymbal;
        // Softest first, each layer with a round-robin twin (cymbals ring long: fewer layers).
        const std::vector<float> layers = cymbal ? std::vector<float> { 0.45f, 1.0f } : std::vector<float> { 0.3f, 0.65f, 1.0f };
        for (const float v : layers)
            for (int twin = 0; twin < 2; ++twin)
            {
                auto r = recipe (choice, hit, v, sr, rng);
                // Louder with velocity; a twin is a touch different in level.
                const float amp = (0.22f + 0.78f * std::pow (v, 1.3f)) * (twin == 0 ? 1.0f : 0.96f);
                for (auto* x : { &r.left, &r.right })
                    for (auto& s : *x)
                        s *= amp;
                articulation.samples.push_back (render (r, amp, room, sr));
            }
    }
    return kit;
}

} // namespace diesl::drums
