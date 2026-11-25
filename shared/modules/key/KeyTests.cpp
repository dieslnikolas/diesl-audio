// Diesl Key, Diesl Tuner, and Tune's keyboard and Auto key.
#include "TestFramework.h"
#include "shared/modules/key/KeyModule.h"
#include "shared/modules/tune/TuneModule.h"
#include "shared/modules/tuner/TunerModule.h"
#include "shared/tests/ModuleTestHelpers.h"
#include "shared/ui/TunerDisplay.h"

#include <numbers>

using namespace diesl;
using namespace test;

namespace
{
constexpr double sr = 48000.0;

// A progression as sine chords with a few harmonics, a second each (MIDI notes).
std::vector<float> progression (const std::vector<std::vector<int>>& chords, double secondsEach = 1.0)
{
    const int each = (int) (sr * secondsEach);
    std::vector<float> v ((size_t) each * chords.size(), 0.0f);
    for (size_t c = 0; c < chords.size(); ++c)
        for (int note : chords[c])
        {
            const double f = 440.0 * std::pow (2.0, (note - 69) / 12.0);
            for (int i = 0; i < each; ++i)
                for (int h = 1; h <= 3; ++h)
                    v[c * (size_t) each + (size_t) i] += (float) (0.08 / h * std::sin (2.0 * std::numbers::pi * f * h * i / sr));
        }
    return v;
}
} // namespace

TEST ("key: a progression in A minor and one in E major are named, and the result is a parameter")
{
    struct Case
    {
        std::vector<std::vector<int>> chords;
        int expected;
    };
    const Case cases[] {
        { { { 57, 60, 64 }, { 53, 57, 60 }, { 48, 52, 55 }, { 55, 59, 62 }, { 57, 60, 64 }, { 52, 56, 59 }, { 57, 60, 64 } }, 21 }, // Am F C G Am E Am
        { { { 52, 56, 59 }, { 57, 61, 64 }, { 52, 56, 59 }, { 59, 63, 66 }, { 52, 56, 59 }, { 49, 52, 56 }, { 57, 61, 64 }, { 52, 56, 59 } }, 4 }, // E A E B E C#m A E
    };
    for (const auto& c : cases)
    {
        ModuleProcessor p (std::make_unique<KeyModule>());
        auto& key = dynamic_cast<KeyModule&> (p.getModule());
        p.prepareToPlay (sr, 512);
        auto l = progression (c.chords), r = l;
        const auto in = l;
        for (int pass = 0; pass < 2; ++pass)
        {
            l = in;
            r = in;
            runStereo (p, l, r, 512);
        }
        CHECK (l == in); // untouched
        INFO ("heard " << KeyFinder::name (key.key.load()) << " (" << key.confidence.load() * 100.0f << " %), expected " << KeyFinder::name (c.expected));
        CHECK (key.key.load() == c.expected);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (600);
        auto* param = p.getState().getParameter (KeyModule::ids::detected);
        CHECK (juce::roundToInt (param->convertFrom0to1 (param->getValue())) == c.expected);

        // Follow (on by default) has put the detected key into Song Key.
        auto* song = p.getState().getParameter (KeyModule::ids::song);
        auto* follow = p.getState().getParameter (KeyModule::ids::follow);
        CHECK (juce::roundToInt (song->convertFrom0to1 (song->getValue())) == c.expected);
        CHECK (follow->getValue() > 0.5f);

        // A key picked by hand stays, and Follow goes off.
        const int picked = (c.expected + 5) % 24;
        song->setValueNotifyingHost (song->convertTo0to1 ((float) picked));
        juce::MessageManager::getInstance()->runDispatchLoopUntil (600);
        CHECK (follow->getValue() < 0.5f);
        CHECK (juce::roundToInt (song->convertFrom0to1 (song->getValue())) == picked);
    }
}

TEST ("tune: the keyboard's notes (Custom) decide where the voice lands; Auto key sets the key from the singing")
{
    ModuleProcessor p (std::make_unique<TuneModule>());
    auto& tune = dynamic_cast<TuneModule&> (p.getModule());
    // Custom with only C, E and G: a D sung 30 cents flat lands on... C or E, never D.
    setParam (p.getState(), TuneModule::ids::scale, (float) TuneModule::customScale);
    for (int pc = 0; pc < 12; ++pc)
        setParam (p.getState(), TuneModule::ids::notes[pc], pc == 0 || pc == 4 || pc == 7 ? 1.0f : 0.0f);
    CHECK (tune.allowedNotes() == ((1 << 0) | (1 << 4) | (1 << 7)));
    CHECK (TuneModule::nearestInMask (61.6, tune.allowedNotes()) == 60);
    CHECK (TuneModule::nearestInMask (62.4, tune.allowedNotes()) == 64);
    // A minor's notes from the scale, as pitch classes.
    CHECK (TuneModule::absoluteMask (9, 2) == ((1 << 9) | (1 << 11) | (1 << 0) | (1 << 2) | (1 << 4) | (1 << 5) | (1 << 7)));

    // Auto key: a melody in D major (D E F# G A B C# ...) sets Key = D, Scale = Major.
    ModuleProcessor q (std::make_unique<TuneModule>());
    setParam (q.getState(), TuneModule::ids::on, 1.0f);
    setParam (q.getState(), TuneModule::ids::autoKey, 1.0f);
    q.prepareToPlay (sr, 512);
    const int melody[] { 62, 66, 69, 66, 64, 62, 61, 62, 67, 66, 64, 62, 69, 71, 69, 66, 62, 64, 66, 62 };
    std::vector<float> v;
    for (int note : melody)
    {
        const double f = 440.0 * std::pow (2.0, (note - 69) / 12.0);
        for (int i = 0; i < 24000; ++i)
        {
            float s = 0.0f;
            for (int h = 1; h <= 6; ++h)
                s += (float) (0.2 / h * std::sin (2.0 * std::numbers::pi * f * h * i / sr));
            v.push_back (s);
        }
    }
    auto r = v;
    runStereo (q, v, r, 512);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (1200);
    auto& tune2 = dynamic_cast<TuneModule&> (q.getModule());
    INFO ("heard " << KeyFinder::name (tune2.heardKey.load()) << " " << tune2.heardConfidence.load());
    CHECK (tune2.heardKey.load() == 2);
    CHECK (juce::roundToInt (q.getState().getRawParameterValue (TuneModule::ids::key)->load()) == 2);
    CHECK (juce::roundToInt (q.getState().getRawParameterValue (TuneModule::ids::scale)->load()) == 1);
}

TEST ("tuner: the shared face reads a string in tune and 20 cents flat; Mute silences the plugin")
{
    ModuleProcessor p (std::make_unique<TunerModule>());
    auto& tuner = dynamic_cast<TunerModule&> (p.getModule());
    p.prepareToPlay (sr, 512);
    TunerDisplay face ([&tuner] (float* d, int n) { tuner.input.read (d, n); }, [] { return sr; }, [&tuner] { return tuner.getA4(); });
    for (double cents : { 0.0, -20.0 })
    {
        const double f = 110.0 * std::pow (2.0, cents / 1200.0); // A2
        auto l = sine (f, sr, 9600, 0.3f), r = l;
        runStereo (p, l, r, 512);
        for (int i = 0; i < 20; ++i)
            face.tick();
        INFO ("A2 " << cents << " cents: shows " << face.getShown());
        CHECK_NEAR (face.getShown(), 45.0 + cents / 100.0, 0.02);
    }
    setParam (p.getState(), TunerModule::ids::mute, 1.0f);
    auto l = sine (110.0, sr, 4800, 0.3f), r = l;
    runStereo (p, l, r, 512);
    CHECK (rms (l) == 0.0f);
}
