// Tune and Vocoder (the VoxStack voice effects).
#include "TestFramework.h"
#include "shared/core/PitchDetector.h"
#include "shared/modules/tune/TuneModule.h"
#include "shared/modules/vocoder/VocoderModule.h"
#include "shared/tests/ModuleTestHelpers.h"

#include <numbers>

using namespace diesl;
using namespace test;

namespace
{
constexpr double sr = 48000.0;

// A sung note with harmonics (falling 1/h), optionally off pitch by some cents.
std::vector<float> voiceNote (double hz, int n, float amp = 0.3f)
{
    std::vector<float> v ((size_t) n, 0.0f);
    for (int h = 1; h <= 12; ++h)
        for (int i = 0; i < n; ++i)
            v[(size_t) i] += (float) (amp / h * std::sin (2.0 * std::numbers::pi * hz * h * i / sr + h));
    return v;
}

double centsOff (const std::vector<float>& y, double targetHz)
{
    PitchDetector d;
    const double f = d.detect (y.data() + y.size() - 4800, 4800, sr);
    return f > 0.0 ? 1200.0 * std::log2 (f / targetHz) : 1.0e9;
}

void setOn (ModuleProcessor& p, const char* id) { setParam (p.getState(), id, 1.0f); }
} // namespace

TEST ("tune: the nearest note of the key and scale")
{
    CHECK (TuneModule::nearestNote (61.4, 0, 0) == 61); // chromatic: C#
    CHECK (TuneModule::nearestNote (61.4, 0, 1) == 62); // C major: no C#, D is closer
    CHECK (TuneModule::nearestNote (61.6, 0, 1) == 62);
    CHECK (TuneModule::nearestNote (63.2, 9, 2) == 64); // A minor: D# is not in it, E is
    CHECK (TuneModule::nearestNote (66.4, 9, 4) == 67); // A minor pentatonic: A C D E G
}

TEST ("tune: a sharp note lands on pitch, Amount takes part of the way, latency is reported (#12)")
{
    for (auto [amount, expected] : { std::pair { 1.0f, 0.0 }, std::pair { 0.5f, 20.0 } })
    {
        ModuleProcessor p (std::make_unique<TuneModule>());
        setOn (p, TuneModule::ids::on);
        setParam (p.getState(), TuneModule::ids::speed, 0.0f);
        setParam (p.getState(), TuneModule::ids::amount, amount);
        p.prepareToPlay (sr, 256);
        CHECK_NEAR (p.getLatencySamples() * 1000.0 / sr, 18.3, 0.5); // the analysis (15 ms) and the fast shifter (3.3 ms)
        // A3 sung 40 cents sharp.
        auto l = voiceNote (220.0 * std::pow (2.0, 40.0 / 1200.0), 48000), r = l;
        runStereo (p, l, r, 256);
        const double off = centsOff (l, 220.0);
        INFO ("amount " << amount << ": " << off << " cents off A3 after the correction (sung +40)");
        CHECK_NEAR (off, 40.0 - (40.0 - expected) , 6.0);
        CHECK_NEAR (centsOff (r, 220.0), off, 2.0);
    }
}

TEST ("tune: Speed lets a slow vibrato through, the hard snap flattens it")
{
    auto vibrato = [] (float speedMs) {
        ModuleProcessor p (std::make_unique<TuneModule>());
        setOn (p, TuneModule::ids::on);
        setParam (p.getState(), TuneModule::ids::speed, speedMs);
        p.prepareToPlay (sr, 256);
        // 220 Hz with a 5 Hz vibrato of +-30 cents.
        std::vector<float> x (72000);
        double phase = 0.0;
        for (size_t i = 0; i < x.size(); ++i)
        {
            const double f = 220.0 * std::pow (2.0, 0.3 / 12.0 * std::sin (2.0 * std::numbers::pi * 5.0 * i / sr));
            phase += 2.0 * std::numbers::pi * f / sr;
            x[i] = 0.0f;
            for (int h = 1; h <= 8; ++h)
                x[i] += (float) (0.3 / h * std::sin (h * phase));
        }
        auto r = x;
        runStereo (p, x, r, 256);
        // The pitch swing over the last second, in cents.
        PitchDetector d;
        double lo = 1e9, hi = -1e9;
        for (int at = 24000; at + 2400 < (int) x.size(); at += 480)
            if (const double f = d.detect (x.data() + at, 2400, sr); f > 0.0)
            {
                lo = std::min (lo, 1200.0 * std::log2 (f / 220.0));
                hi = std::max (hi, 1200.0 * std::log2 (f / 220.0));
            }
        return hi - lo;
    };
    const double slow = vibrato (300.0f), hard = vibrato (0.0f);
    INFO ("vibrato swing: speed 300 ms " << slow << " cents, hard snap " << hard << " cents (sung 60)");
    CHECK_GT (slow, 35.0);
    CHECK_LT (hard, slow * 0.5);
}

TEST ("vocoder: the robot plays the words on the sung note, silence stays silent (#35)")
{
    ModuleProcessor p (std::make_unique<VocoderModule>());
    setOn (p, VocoderModule::ids::on);
    p.prepareToPlay (sr, 256);
    auto l = voiceNote (196.0, 48000), r = l;
    const float inLevel = db (rms (l, 24000));
    runStereo (p, l, r, 256);
    const double off = centsOff (l, 196.0);
    const float outLevel = db (rms (l, 24000));
    INFO ("robot on G3: " << off << " cents, level " << outLevel - inLevel << " dB against the voice");
    CHECK_LT (std::abs (off), 15.0);
    CHECK_NEAR (outLevel, inLevel, 8.0);
    CHECK (finite (l.data(), (int) l.size()));

    std::vector<float> quiet (24000, 0.0f), quietR = quiet;
    runStereo (p, quiet, quietR, 256);
    CHECK_LT (db (rms (quiet, 12000)), -80.0);
}

TEST ("vocoder: a synth on the sidechain plays the words (Diesl Vocoder) (#35)")
{
    ModuleProcessor p (std::make_unique<VocoderModule>());
    auto layout = p.getBusesLayout();
    layout.inputBuses.getReference (1) = juce::AudioChannelSet::stereo();
    CHECK (p.setBusesLayout (layout));
    setOn (p, VocoderModule::ids::on);
    setParam (p.getState(), VocoderModule::ids::carrier, 3.0f);
    setParam (p.getState(), VocoderModule::ids::sibilance, 0.0f);
    p.prepareToPlay (sr, 512);

    // Voice: G3; synth: a saw-ish chord on E4 (330 Hz) - the output carries the synth's pitch, not the voice's.
    const auto voice = voiceNote (196.0, 48000), synth = voiceNote (330.0, 48000, 0.2f);
    juce::AudioBuffer<float> buffer (4, 512);
    juce::MidiBuffer midi;
    std::vector<float> out;
    for (int start = 0; start + 512 <= 48000; start += 512)
    {
        for (int c = 0; c < 2; ++c)
        {
            buffer.copyFrom (c, 0, voice.data() + start, 512);
            buffer.copyFrom (c + 2, 0, synth.data() + start, 512);
        }
        p.processBlock (buffer, midi);
        out.insert (out.end(), buffer.getReadPointer (0), buffer.getReadPointer (0) + 512);
    }
    const double off = centsOff (out, 330.0);
    INFO ("with the synth on the sidechain the output sits " << off << " cents from E4");
    CHECK_LT (std::abs (off), 15.0);
    CHECK_GT (db (rms (out, 24000)), -40.0);
}
