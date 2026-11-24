#include "TestFramework.h"
#include "shared/modules/comp/CompModule.h"
#include "shared/tests/ModuleTestHelpers.h"

#include <numbers>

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

TEST ("compressor types: every character's graph is what it does, with and without parallel mix (#27)")
{
    ModuleProcessor p (std::make_unique<CompModule>());
    auto& comp = dynamic_cast<CompModule&> (p.getModule());
    setParam (p.getState(), CompModule::ids::on, 1.0f);
    setParam (p.getState(), CompModule::ids::threshold, -30.0f);
    setParam (p.getState(), CompModule::ids::ratio, 4.0f);
    setParam (p.getState(), CompModule::ids::makeup, 3.0f);
    p.prepareToPlay (sr, 512);
    for (int type = 0; type < CompModule::typeNames().size(); ++type)
        for (float mix : { 1.0f, 0.5f })
        {
            setParam (p.getState(), CompModule::ids::type, (float) type);
            setParam (p.getState(), CompModule::ids::mix, mix);
            for (float inDb : { -40.0f, -30.0f, -20.0f, -8.0f })
            {
                p.getModule().reset();
                std::vector<float> l (48000, dbToGain (inDb)), r = l;
                runStereo (p, l, r, 512);
                const float out = gainToDb (l.back());
                if (std::abs (out - comp.transferDb (inDb)) > 0.1f)
                    INFO (CompModule::typeNames()[type] << ", mix " << mix << ", " << inDb << " dB in: " << out << " out, curve " << comp.transferDb (inDb));
                CHECK_NEAR (out, comp.transferDb (inDb), 0.1);
            }
        }
}

TEST ("compressor types: FET grabs faster, opto lets go slower after a long squeeze, the limiter holds the line (#27)")
{
    auto run = [] (Compressor::Type t, std::vector<float> x, float attackMs, float releaseMs, float ratio = 4.0f) {
        Compressor c;
        c.prepare (sr);
        c.setType (t);
        c.setParameters (-30.0f, ratio, attackMs, releaseMs, 0.0f);
        processInBlocks (x, 256, [&] (float* d, int n) { c.process (d, n); });
        return x;
    };
    // A step from silence to -6 dB: how far down is it 2 ms in?
    std::vector<float> step (9600, 0.0f);
    for (int i = 4800; i < 9600; ++i)
        step[(size_t) i] = 0.5f * (float) std::sin (2.0 * std::numbers::pi * 1000.0 * i / sr);
    const auto clean = run (Compressor::Type::clean, step, 10.0f, 100.0f), fet = run (Compressor::Type::fet, step, 10.0f, 100.0f);
    const int at = 4800 + 96;
    const float cleanCut = db (0.5f) - db (rms (clean.data() + at, 48)), fetCut = db (0.5f) - db (rms (fet.data() + at, 48));
    INFO ("2 ms after the step: clean " << cleanCut << " dB down, FET " << fetCut << " dB down");
    CHECK_GT (fetCut, cleanCut + 3.0);

    // Opto: after two seconds of squeezing the release is slower than after a short burst.
    auto burstThenQuiet = [] (int burstMs) {
        std::vector<float> v ((size_t) (sr * (burstMs / 1000.0 + 1.0)), 0.0f);
        const int burst = (int) (sr * burstMs / 1000.0);
        for (int i = 0; i < (int) v.size(); ++i)
            v[(size_t) i] = (i < burst ? 0.5f : 0.02f) * (float) std::sin (2.0 * std::numbers::pi * 440.0 * i / sr);
        return std::pair { v, burst };
    };
    auto recovery = [&] (int burstMs) {
        auto [v, burst] = burstThenQuiet (burstMs);
        const auto out = run (Compressor::Type::opto, v, 10.0f, 100.0f);
        const int probe = burst + (int) (0.15 * sr);
        return db (0.02f) - db (rms (out.data() + probe, 480) * std::sqrt (2.0f)); // still held down, dB
    };
    const float afterShort = recovery (100), afterLong = recovery (2000);
    INFO ("opto 150 ms after the squeeze: " << afterShort << " dB still down after 0.1 s, " << afterLong << " dB after 2 s");
    CHECK_GT (afterLong, afterShort + 1.0);

    // Limiter: 20 dB over, the output stays within about a dB of the threshold whatever the ratio knob says.
    std::vector<float> loud (24000);
    for (int i = 0; i < 24000; ++i)
        loud[(size_t) i] = dbToGain (-10.0f) * (float) std::sin (2.0 * std::numbers::pi * 300.0 * i / sr);
    const auto limited = run (Compressor::Type::limiter, loud, 1.0f, 80.0f, 1.5f);
    const float peak = db (*std::max_element (limited.begin() + 12000, limited.end()));
    INFO ("limiter output peak " << peak << " dB (threshold -30)");
    CHECK_LT (peak, -28.0);
}

TEST ("compressor: Leveler + peaks catches what the leveler lets through; Mix 0 is the dry sound (#27)")
{
    ModuleProcessor p (std::make_unique<CompModule>());
    setParam (p.getState(), CompModule::ids::on, 1.0f);
    setParam (p.getState(), CompModule::ids::threshold, -30.0f);
    setParam (p.getState(), CompModule::ids::ratio, 2.0f);
    setParam (p.getState(), CompModule::ids::makeup, 0.0f);
    p.prepareToPlay (sr, 512);
    auto peakOut = [&] (float type) {
        setParam (p.getState(), CompModule::ids::type, type);
        p.getModule().reset();
        auto l = sine (300.0, sr, 48000, 0.5f), r = l;
        runStereo (p, l, r, 512);
        return db (*std::max_element (l.begin() + 24000, l.end()));
    };
    const float opto = peakOut ((float) CompModule::Type::opto), both = peakOut ((float) CompModule::Type::levelerPeaks);
    INFO ("2:1 leveler alone " << opto << " dB, with the peak stage " << both << " dB (catches above -24)");
    CHECK_LT (both, opto - 3.0);
    CHECK_LT (both, -21.0);

    setParam (p.getState(), CompModule::ids::type, 0.0f);
    setParam (p.getState(), CompModule::ids::mix, 0.0f);
    auto l = sine (300.0, sr, 4800, 0.5f), r = l;
    const auto l0 = l;
    runStereo (p, l, r, 512);
    CHECK (l == l0);
}

TEST ("compressor: ducking follows the sidechain input of the Diesl Comp (#27)")
{
    ModuleProcessor p (std::make_unique<CompModule>());
    CHECK (p.getBusCount (true) == 2);
    auto layout = p.getBusesLayout();
    layout.inputBuses.getReference (1) = juce::AudioChannelSet::stereo();
    CHECK (p.setBusesLayout (layout));
    setParam (p.getState(), CompModule::ids::on, 1.0f);
    setParam (p.getState(), CompModule::ids::sidechain, 1.0f);
    setParam (p.getState(), CompModule::ids::threshold, -30.0f);
    setParam (p.getState(), CompModule::ids::ratio, 8.0f);
    setParam (p.getState(), CompModule::ids::makeup, 0.0f);
    p.prepareToPlay (sr, 512);

    // Main: a quiet guitar under the threshold; sidechain: a loud vocal, then silence.
    auto level = [&] (float keyAmp) {
        p.getModule().reset();
        juce::AudioBuffer<float> buffer (4, 512);
        juce::MidiBuffer midi;
        float last = 0.0f;
        for (int block = 0; block < 60; ++block)
        {
            for (int i = 0; i < 512; ++i)
            {
                const double t = (block * 512 + i) / sr;
                const float main = 0.02f * (float) std::sin (2.0 * std::numbers::pi * 220.0 * t);
                const float key = keyAmp * (float) std::sin (2.0 * std::numbers::pi * 330.0 * t);
                buffer.setSample (0, i, main);
                buffer.setSample (1, i, main);
                buffer.setSample (2, i, key);
                buffer.setSample (3, i, key);
            }
            p.processBlock (buffer, midi);
            last = buffer.getRMSLevel (0, 0, 512);
        }
        return db (last) - db (0.02f / std::sqrt (2.0f));
    };
    const float ducked = level (0.5f), free = level (0.0f);
    INFO ("guitar with the vocal playing: " << ducked << " dB, without: " << free << " dB");
    CHECK_LT (ducked, -10.0);
    CHECK_NEAR (free, 0.0, 0.3);
}
