#include "TestFramework.h"
#include "shared/core/PitchDetector.h"
#include "shared/modules/synth/SynthModule.h"
#include "shared/presets/BlockPresetBar.h"
#include "shared/ui/LookAndFeel.h"
#include "shared/tests/AllocationCounter.h"
#include "shared/tests/ModuleTestHelpers.h"

using namespace diesl;
using namespace diesl::synth;
using namespace test;

namespace
{
constexpr double sr = 48000.0;

// A clean sine on oscillator 1 only, filter wide open: what the tuning and click tests listen to.
Settings pureSine()
{
    Settings s;
    s.osc[0].wave = Wave::sine;
    s.osc[0].level = 1.0f;
    s.osc[1].level = 0.0f;
    s.cutoff = 20000.0f;
    s.resonance = 0.0f;
    s.keyTrack = 0.0f;
    s.velocity = 0.0f;
    return s;
}

struct Render
{
    std::vector<float> left, right;
};

// Renders n samples in host-sized blocks; events are (sample, message).
Render render (Engine& e, const Settings& s, int n, std::vector<std::pair<int, juce::MidiMessage>> events = {}, int block = 256)
{
    Render r { std::vector<float> ((size_t) n, 0.0f), std::vector<float> ((size_t) n, 0.0f) };
    size_t next = 0;
    e.setMode (s.mode);
    for (int start = 0; start < n;)
    {
        while (next < events.size() && events[next].first <= start)
            e.handleMidi (events[next++].second);
        int end = std::min (n, start + block);
        if (next < events.size())
            end = std::min (end, events[next].first);
        e.render (r.left.data() + start, r.right.data() + start, end - start, s, 120.0);
        start = end;
    }
    return r;
}

// Frequency from the upward zero crossings (interpolated) between from and to: far finer than a cent.
double measureHz (const std::vector<float>& x, int from, int to)
{
    double first = -1.0, last = -1.0;
    int count = 0;
    for (int i = from + 1; i < to; ++i)
        if (x[(size_t) i - 1] < 0.0f && x[(size_t) i] >= 0.0f)
        {
            const double t = (i - 1) + x[(size_t) i - 1] / (double) (x[(size_t) i - 1] - x[(size_t) i]);
            if (first < 0.0)
                first = t;
            last = t;
            ++count;
        }
    return count > 1 ? (count - 1) * sr / (last - first) : 0.0;
}

double cents (double hz, double expected) { return 1200.0 * std::log2 (hz / expected); }

float maxStep (const std::vector<float>& x, int from, int to)
{
    float m = 0.0f;
    for (int i = std::max (1, from); i < to; ++i)
        m = std::max (m, std::abs (x[(size_t) i] - x[(size_t) i - 1]));
    return m;
}

float peak (const std::vector<float>& x, int from, int to)
{
    float m = 0.0f;
    for (int i = from; i < to; ++i)
        m = std::max (m, std::abs (x[(size_t) i]));
    return m;
}

juce::MidiMessage on (int note, float velocity = 0.8f) { return juce::MidiMessage::noteOn (1, note, velocity); }
juce::MidiMessage off (int note) { return juce::MidiMessage::noteOff (1, note); }

juce::File presetRoot()
{
    auto root = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("diesl-synth-presets-test");
    root.deleteRecursively();
    return root;
}

// Plays a block of MIDI through the plugin: n samples, events at their sample positions.
void play (ModuleProcessor& p, std::vector<float>& left, std::vector<float>& right, std::vector<std::pair<int, juce::MidiMessage>> events, int block = 512)
{
    for (int start = 0; start < (int) left.size(); start += block)
    {
        const int n = std::min (block, (int) left.size() - start);
        juce::MidiBuffer midi;
        for (auto& [at, m] : events)
            if (at >= start && at < start + n)
                midi.addEvent (m, at - start);
        float* chans[] { left.data() + start, right.data() + start };
        juce::AudioBuffer<float> buffer (chans, 2, n);
        p.processBlock (buffer, midi);
    }
}
} // namespace

TEST ("synth: notes are in tune within a cent, octave, fine tune and pitch bend too")
{
    for (int note : { 33, 45, 57, 69, 81, 93 })
    {
        Engine e;
        e.prepare (sr);
        const auto r = render (e, pureSine(), (int) sr, { { 0, on (note) } });
        const double expected = 440.0 * std::pow (2.0, (note - 69) / 12.0);
        INFO ("note " << note << ": " << measureHz (r.left, 4800, (int) sr) << " Hz, expected " << expected);
        CHECK_NEAR (cents (measureHz (r.left, 4800, (int) sr), expected), 0.0, 1.0);
        CHECK_NEAR (cents (measureHz (r.right, 4800, (int) sr), expected), 0.0, 1.0);
    }

    // Octave, semitones and fine on oscillator 2 alone.
    {
        auto s = pureSine();
        s.osc[0].level = 0.0f;
        s.osc[1] = { Wave::sine, 0, 0.0f, 1.0f, 7.0f, -25.0f, 1.0f };
        Engine e;
        e.prepare (sr);
        const auto r = render (e, s, (int) sr, { { 0, on (57) } });
        CHECK_NEAR (cents (measureHz (r.left, 4800, (int) sr), 220.0), 1900.0 - 25.0, 1.0);
    }

    // Pitch bend up all the way: two semitones.
    {
        Engine e;
        e.prepare (sr);
        const auto r = render (e, pureSine(), (int) sr, { { 0, on (69) }, { 0, juce::MidiMessage::pitchWheel (1, 16383) } });
        CHECK_NEAR (cents (measureHz (r.left, 9600, (int) sr), 440.0), 200.0, 1.5);
    }

    // The band-limited saw and a wavetable keep their fundamental where it belongs (the tuner's detector).
    for (auto wave : { Wave::saw, Wave::square, Wave::table })
    {
        auto s = pureSine();
        s.osc[0].wave = wave;
        s.cutoff = 3000.0f;
        Engine e;
        e.prepare (sr);
        const auto r = render (e, s, 16384, { { 0, on (57) } });
        PitchDetector detector;
        const double hz = detector.detect (r.left.data() + 8192, 8192, sr);
        INFO ("wave " << (int) wave << ": " << hz << " Hz");
        CHECK_NEAR (cents (hz, 220.0), 0.0, 3.0);
    }
}

TEST ("synth: unison detune spreads evenly around the note")
{
    for (int count = 1; count <= Engine::maxUnison; ++count)
    {
        float sum = 0.0f;
        for (int u = 0; u < count; ++u)
        {
            sum += Engine::unisonSpread (u, count);
            CHECK_NEAR (Engine::unisonSpread (u, count), -Engine::unisonSpread (count - 1 - u, count), 1.0e-6);
        }
        CHECK_NEAR (sum, 0.0, 1.0e-6);
    }

    // Two copies 20 cents either side of A440: two equal peaks, nothing left at the note itself.
    auto s = pureSine();
    s.osc[0].unison = 2;
    s.osc[0].detune = 20.0f;
    s.width = 0.0f;
    Engine e;
    e.prepare (sr);
    const auto r = render (e, s, (int) sr * 2, { { 0, on (69) } });
    const double lo = 440.0 * std::pow (2.0, -20.0 / 1200.0), hi = 440.0 * std::pow (2.0, 20.0 / 1200.0);
    const float a = tone (r.left, lo, sr, (int) sr), b = tone (r.left, hi, sr, (int) sr), mid = tone (r.left, 440.0, sr, (int) sr);
    INFO ("unison peaks " << db (a) << " / " << db (b) << " dB, at the note " << db (mid) << " dB");
    CHECK_NEAR (db (a), db (b), 0.5);
    CHECK_GT (db (a), db (mid) + 6.0f);

    // Width puts the copies apart: the low one leans left, the high one right.
    s.width = 1.0f;
    Engine w;
    w.prepare (sr);
    const auto wide = render (w, s, (int) sr * 2, { { 0, on (69) } });
    CHECK_GT (tone (wide.left, lo, sr, (int) sr), 1.5f * tone (wide.left, hi, sr, (int) sr));
    CHECK_GT (tone (wide.right, hi, sr, (int) sr), 1.5f * tone (wide.right, lo, sr, (int) sr));
}

TEST ("synth: each oscillator has its own switch and unison")
{
    // Osc 1 a clean sine at A440, Osc 2 a sine a fifth up in 3 copies 30 cents apart.
    auto s = pureSine();
    s.width = 0.0f;
    s.osc[1].wave = Wave::sine;
    s.osc[1].level = 1.0f;
    s.osc[1].semitones = 7.0f;
    s.osc[1].cents = 0.0f;
    s.osc[1].unison = 3;
    s.osc[1].detune = 30.0f;
    const double fifth = 440.0 * std::pow (2.0, 7.0 / 12.0);
    const double fifthLo = fifth * std::pow (2.0, -30.0 / 1200.0);
    {
        Engine e;
        e.prepare (sr);
        const auto r = render (e, s, (int) sr * 2, { { 0, on (69) } });
        const float note = tone (r.left, 440.0, sr, (int) sr), noteSide = tone (r.left, 440.0 * std::pow (2.0, -30.0 / 1200.0), sr, (int) sr);
        INFO ("osc 1 " << db (note) << " dB, 30 ct under it " << db (noteSide) << " dB; osc 2 low copy " << db (tone (r.left, fifthLo, sr, (int) sr)));
        CHECK_GT (db (note), db (noteSide) + 12.0f);                // Osc 1 has no unison
        CHECK_GT (db (tone (r.left, fifthLo, sr, (int) sr)), -40.0f); // Osc 2's copies are there
    }
    // Osc 2 off: only Osc 1 sounds, and switching it does not click (it fades).
    s.osc[1].on = false;
    Engine e;
    e.prepare (sr);
    const auto r = render (e, s, (int) sr * 2, { { 0, on (69) } });
    CHECK_LT (db (tone (r.left, fifth, sr, (int) sr)), db (tone (r.left, 440.0, sr, (int) sr)) - 40.0f);
    s.osc[0].on = false;
    const auto off = render (e, s, (int) sr);
    float last = 0.0f, jump = 0.0f;
    for (int i = 1; i < 2000; ++i)
        jump = std::max (jump, std::abs (off.left[(size_t) i] - off.left[(size_t) i - 1]));
    for (int i = (int) sr / 2; i < (int) sr; ++i)
        last = std::max (last, std::abs (off.left[(size_t) i]));
    CHECK_LT (jump, 0.05f);
    CHECK_LT (last, 1.0e-4f);
}

TEST ("synth: an own preset from before per-oscillator unison gives Osc 2 the old unison and detune")
{
    ModuleProcessor p (std::make_unique<SynthModule>());
    const auto spec = BlockPresetSpec::forModule (p.getModule());
    const auto root = presetRoot(); // presetRoot() starts empty each call: one root for the file and the presets
    const auto file = root.getChildFile (spec.folder).getChildFile ("User").getChildFile (juce::String ("Old supersaw") + BlockPresets::extension);
    file.getParentDirectory().createDirectory();
    file.replaceWithText ("<BlockPreset block=\"Synth\"><PARAM id=\"syn_unison\" value=\"5\"/><PARAM id=\"syn_detune\" value=\"18\"/></BlockPreset>");
    BlockPresets presets (p.getState(), spec, root);
    CHECK (presets.load ("Old supersaw"));
    CHECK_NEAR (p.getState().getRawParameterValue (SynthModule::ids::oscUnison[1])->load(), 5.0f, 1.0e-4);
    CHECK_NEAR (p.getState().getRawParameterValue (SynthModule::ids::oscDetune[1])->load(), 18.0f, 1.0e-3);
    file.deleteFile();
}

TEST ("synth: a state from before per-oscillator unison gives Osc 2 the old unison and detune")
{
    ModuleProcessor p (std::make_unique<SynthModule>());
    setParam (p.getState(), SynthModule::ids::oscUnison[0], 4.0f);
    setParam (p.getState(), SynthModule::ids::oscDetune[0], 22.0f);
    juce::MemoryBlock blob;
    p.getStateInformation (blob);
    auto xml = juce::AudioProcessor::getXmlFromBinary (blob.getData(), (int) blob.getSize());
    for (const char* id : { SynthModule::ids::oscUnison[1], SynthModule::ids::oscDetune[1], SynthModule::ids::oscOn[0], SynthModule::ids::oscOn[1] })
        if (auto* e = xml->getChildByAttribute ("id", id))
            xml->removeChildElement (e, true);
    juce::MemoryBlock old;
    juce::AudioProcessor::copyXmlToBinary (*xml, old);
    ModuleProcessor q (std::make_unique<SynthModule>());
    q.setStateInformation (old.getData(), (int) old.getSize());
    CHECK_NEAR (q.getState().getRawParameterValue (SynthModule::ids::oscUnison[1])->load(), 4.0f, 1.0e-4);
    CHECK_NEAR (q.getState().getRawParameterValue (SynthModule::ids::oscDetune[1])->load(), 22.0f, 1.0e-3);
    CHECK (q.getState().getRawParameterValue (SynthModule::ids::oscOn[1])->load() > 0.5f);
}

TEST ("synth: no clicks on note on, note off, retrigger and voice stealing")
{
    const double slope = 2.0 * std::numbers::pi / sr; // a sine's largest step per sample, per Hz and unit of amplitude

    // One note: in and out with short envelopes. Every step stays within what the sine and the envelope allow.
    {
        auto s = pureSine();
        s.amp = { 5.0f, 300.0f, 1.0f, 20.0f };
        Engine e;
        e.prepare (sr);
        const auto r = render (e, s, 24000, { { 1000, on (57) }, { 12000, off (57) } });
        const float p = peak (r.left, 0, 24000);
        CHECK_GT (p, 0.1f);
        const float allowed = p * (float) (slope * 220.0 + 1.0 / 240.0 + 6.9 / 960.0) * 1.2f;
        INFO ("note on / off: largest step " << maxStep (r.left, 0, 24000) / p << " of the peak, allowed " << allowed / p);
        CHECK_LT (maxStep (r.left, 0, 24000), allowed);
        CHECK (e.activeVoices() == 0);
    }

    // Eight held notes, then a ninth steals the oldest: it carries on from its level at the new pitch.
    {
        auto s = pureSine();
        s.amp = { 5.0f, 300.0f, 1.0f, 20.0f };
        const int notes[] { 45, 47, 48, 50, 52, 53, 55, 57 };
        std::vector<std::pair<int, juce::MidiMessage>> events;
        for (int i = 0; i < 8; ++i)
            events.push_back ({ 100 + 50 * i, on (notes[i]) });
        events.push_back ({ 20000, on (56) });
        events.push_back ({ 26000, on (54) }); // and once more
        Engine e;
        e.prepare (sr);
        const auto r = render (e, s, 32000, events);
        // A single voice's peak, from the note test's settings.
        Engine one;
        one.prepare (sr);
        const float voicePeak = peak (render (one, s, 4800, { { 0, on (57) } }).left, 2400, 4800);
        const float allowed = 8.0f * voicePeak * (float) (slope * 220.0 + 1.0 / 240.0) * 1.2f;
        INFO ("steal: largest step " << maxStep (r.left, 19000, 32000) << ", allowed " << allowed << " (one voice peaks at " << voicePeak << ")");
        CHECK_LT (maxStep (r.left, 19000, 32000), allowed);
        CHECK (e.activeVoices() == Engine::maxVoices);
    }

    // Mono: a new key retriggers from where the envelope is, without a jump.
    {
        auto s = pureSine();
        s.mode = VoiceMode::mono;
        s.amp = { 5.0f, 300.0f, 0.5f, 20.0f };
        Engine e;
        e.prepare (sr);
        const auto r = render (e, s, 24000, { { 100, on (57) }, { 9000, on (52) }, { 9500, off (57) }, { 16000, off (52) } });
        const float p = peak (r.left, 0, 24000);
        CHECK_LT (maxStep (r.left, 0, 24000), p * (float) (slope * 220.0 + 1.0 / 240.0 + 6.9 / 960.0) * 1.2f);
    }
}

TEST ("synth: legato slides and goes back to the held key; sustain pedal holds notes")
{
    auto s = pureSine();
    s.mode = VoiceMode::legato;
    s.glide = 50.0f;
    Engine e;
    e.prepare (sr);
    const auto r = render (e, s, 48000 * 2, { { 0, on (57) }, { 24000, on (64) }, { 72000, off (64) } });
    CHECK_NEAR (cents (measureHz (r.left, 12000, 24000), 220.0), 0.0, 1.0);
    CHECK_NEAR (cents (measureHz (r.left, 48000, 72000), 220.0 * std::pow (2.0, 7.0 / 12.0)), 0.0, 1.0);
    CHECK_NEAR (cents (measureHz (r.left, 84000, 96000), 220.0), 0.0, 1.0);
    CHECK (e.activeVoices() == 1);

    Engine p;
    p.prepare (sr);
    auto sustain = pureSine();
    sustain.amp.release = 20.0f;
    const auto held = render (p, sustain, 48000, { { 0, juce::MidiMessage::controllerEvent (1, 64, 127) }, { 100, on (60) }, { 2000, off (60) } });
    CHECK_GT (rms (held.left.data() + 40000, 8000), 0.1f);
    render (p, sustain, 4800, { { 0, juce::MidiMessage::controllerEvent (1, 64, 0) } });
    render (p, sustain, 4800);
    CHECK (p.activeVoices() == 0);
}

TEST ("synth: voices fall to true silence, no denormals, even with resonance and drive")
{
    // Deliberately without ScopedNoDenormals: the voices must get there on their own.
    Settings s;
    s.osc[0].unison = s.osc[1].unison = 8;
    s.resonance = 0.95f;
    s.drive = 0.5f;
    s.sub = 0.5f;
    s.noise = 0.3f;
    s.cutoff = 800.0f;
    s.envAmount = 24.0f;
    s.amp.release = 300.0f;
    s.osc[1].wave = Wave::table;
    s.osc[1].table = 2;
    Engine e;
    e.prepare (sr);
    const auto r = render (e, s, (int) sr * 3, { { 0, on (48) }, { 0, on (55) }, { 0, on (64) }, { 24000, off (48) }, { 24000, off (55) }, { 24000, off (64) } });
    CHECK (finite (r.left.data(), (int) r.left.size()));
    CHECK_GT (rms (r.left.data(), 24000), 0.01f);
    CHECK (e.activeVoices() == 0);
    int nonZero = 0, subnormal = 0;
    for (size_t i = (size_t) sr * 2; i < r.left.size(); ++i)
        for (float x : { r.left[i], r.right[i] })
        {
            nonZero += x != 0.0f ? 1 : 0;
            subnormal += std::fpclassify (x) == FP_SUBNORMAL ? 1 : 0;
        }
    CHECK (nonZero == 0);
    CHECK (subnormal == 0);

    // The plugin with its effects off: digital silence after the release too.
    ModuleProcessor p (std::make_unique<SynthModule>());
    setParam (p.getState(), ChorusModule::ids::on, 0.0f);
    p.prepareToPlay (sr, 512);
    std::vector<float> l ((size_t) sr * 2), rr ((size_t) sr * 2);
    play (p, l, rr, { { 0, on (60) }, { 12000, off (60) } });
    CHECK_GT (rms (l.data(), 12000), 0.01f);
    CHECK (peak (l, (int) sr, (int) sr * 2) == 0.0f);
}

TEST ("synth: wavetables are band-limited and start from a sine")
{
    // Every mipmap level keeps its top harmonic under Nyquist.
    for (double hz = 20.0; hz < 20000.0; hz *= 1.07)
    {
        const float dt = (float) (hz / sr);
        const int level = Wavetables::levelFor (dt);
        const int harmonics = (1024 >> level) - 1;
        CHECK (harmonics * dt < 0.5f || level == Wavetables::levels - 1);
    }
    // Analog at position 0 is a plain sine.
    const auto& t = Wavetables::get();
    float err = 0.0f;
    for (int i = 0; i < 64; ++i)
    {
        const float p = (float) i / 64.0f;
        err = std::max (err, std::abs (std::abs (t.sample (0, 0.0f, p, 0)) - std::abs (std::sin (twoPi * p))));
    }
    CHECK_LT (err, 0.01f);

    // A high wavetable note: what lands between the harmonics (aliasing) stays far down.
    auto s = pureSine();
    s.osc[0].wave = Wave::table;
    s.osc[0].table = 2;
    s.osc[0].shape = 1.0f;
    Engine e;
    e.prepare (sr);
    const auto r = render (e, s, (int) sr, { { 0, on (96) } }); // C7, 2093 Hz
    const double f0 = 440.0 * std::pow (2.0, (96 - 69) / 12.0);
    float worst = 0.0f;
    for (double hz = f0 * 1.5; hz < 22000.0; hz += f0)
        worst = std::max (worst, tone (r.left, hz, sr, 9600));
    INFO ("C7 wavetable: fundamental " << db (tone (r.left, f0, sr, 9600)) << " dB, worst between harmonics " << db (worst) << " dB");
    CHECK_GT (db (tone (r.left, f0, sr, 9600)) - db (worst), 50.0f);
}

TEST ("synth: every preset loads and plays at a sane level")
{
    ModuleProcessor p (std::make_unique<SynthModule>());
    BlockPresets presets (p.getState(), BlockPresetSpec::forModule (p.getModule()), presetRoot());
    CHECK (presets.getSpec().folder == "Synth");
    for (const char* name : { "Init", "Synthwave lead", "Synthwave bass", "Ambient pad", "Glass drift", "Indie keys", "Punk-friendly bass",
                              "Outrun bass", "Juno pad", "Warm pad", "Dark drone", "Dusty keys", "Soft bass" })
        CHECK (presets.getFactoryNames().contains (name));
    // At least ten ready-to-use sounds for each style the synth is for, every one filed under a category, the
    // categories in the same order in every style.
    const juce::StringArray categories { "Pads", "Keys", "Leads", "Plucks & arps", "Bass", "Textures & FX" };
    for (const char* source : { "Ambient", "Synthwave", "Lo-fi" })
    {
        INFO (source);
        CHECK_GT (presets.getFactoryNames (source).size(), 9);
        int last = -1;
        for (const auto& category : presets.getCategories (source))
        {
            INFO (category);
            CHECK_GT (categories.indexOf (category), last);
            last = categories.indexOf (category);
        }
        for (const auto& name : presets.getFactoryNames (source))
            CHECK (categories.contains (presets.categoryOf (name)));
    }
    // Every style has its full library (#39): about 50 presets, every category filled.
    for (const char* source : { "Ambient", "Synthwave", "Lo-fi" })
    {
        CHECK_GT (presets.getFactoryNames (source).size(), 44);
        for (const auto& category : categories)
        {
            INFO (source << " > " << category);
            CHECK_GT (presets.getFactoryNames (source, category).size(), 3);
        }
    }
    // The effects travel with the presets.
    CHECK (presets.getParameterIds().contains (ReverbModule::ids::on));
    CHECK (presets.getParameterIds().contains (DelayModule::ids::division));
    CHECK (! presets.getParameterIds().contains (SynthModule::ids::on));

    p.prepareToPlay (sr, 512);
    for (const auto& name : presets.getFactoryNames())
    {
        CHECK (presets.load (name));
        CHECK (presets.findMatch() == name);
        p.reset();
        p.prepareToPlay (sr, 512);
        const int n = (int) sr * 3;
        std::vector<float> l ((size_t) n), r ((size_t) n);
        // A chord, held for two and a half seconds (the pad needs its time to swell).
        play (p, l, r, { { 0, on (48) }, { 0, on (52) }, { 0, on (55) }, { 120000, off (48) }, { 120000, off (52) }, { 120000, off (55) } });
        // The loudest 400 ms: a pad's held chord, a pluck's first notes.
        float loudest = 0.0f;
        for (int i = 0; i + 19200 <= n; i += 4800)
            loudest = std::max (loudest, rms (l.data() + i, 19200));
        const float level = db (loudest), top = std::max (peak (l, 0, n), peak (r, 0, n));
        INFO (name << ": " << level << " dB RMS, peak " << db (top) << " dB");
        CHECK (finite (l.data(), n) && finite (r.data(), n));
        // Levelled: switching presets does not jump in loudness (Init is the raw starting point, not levelled).
        if (name != "Init")
        {
            CHECK_GT (level, -23.0f);
            CHECK_LT (level, -17.0f);
        }
        CHECK_LT (db (top), -1.0f);
    }
}

TEST ("synth: the preset menu is Style > Category > preset")
{
    ModuleProcessor p (std::make_unique<SynthModule>());
    BlockPresetBar bar (p.getState(), BlockPresetSpec::forModule (p.getModule()), juce::Colours::hotpink, presetRoot());
    bar.setSize (BlockPresetBar::preferredWidth, BlockPresetBar::preferredHeight);
    bar.getPresets().load ("Warm pad");
    auto menu = bar.createMenu();
    const auto& names = bar.getMenuFactoryNames();
    CHECK (names.size() == bar.getPresets().getFactoryNames().size());

    // The top level: Init and the other plugins' leftovers under headers, the three styles as submenus.
    juce::StringArray styles;
    const juce::PopupMenu* ambient = nullptr;
    for (juce::PopupMenu::MenuItemIterator it (menu); it.next();)
        if (auto* sub = it.getItem().subMenu.get())
        {
            styles.add (it.getItem().text);
            CHECK (it.getItem().isTicked == (it.getItem().text == "Ambient")); // the way to the current preset
            if (it.getItem().text == "Ambient")
                ambient = sub;
        }
    CHECK (styles == juce::StringArray ({ "Ambient", "Synthwave", "Lo-fi" }));
    CHECK (ambient != nullptr);
    if (ambient == nullptr)
        return;

    // Ambient > Pads > Warm pad, each item loading the preset its id points at.
    int categories = 0, presetsInStyle = 0;
    for (juce::PopupMenu::MenuItemIterator it (*ambient); it.next();)
    {
        auto* sub = it.getItem().subMenu.get();
        CHECK (sub != nullptr);
        if (sub == nullptr)
            continue;
        ++categories;
        CHECK (it.getItem().isTicked == it.getItem().text.startsWith ("Pads"));
        for (juce::PopupMenu::MenuItemIterator item (*sub); item.next();)
        {
            const auto& i = item.getItem();
            CHECK (i.subMenu == nullptr);
            CHECK (i.itemID >= 1 && i.itemID <= names.size() && names[i.itemID - 1] == i.text);
            CHECK (bar.getPresets().sourceOf (i.text) == "Ambient");
            CHECK (i.shortcutKeyDescription.isNotEmpty());
            CHECK (i.isTicked == (i.text == "Warm pad"));
            ++presetsInStyle;
        }
    }
    CHECK (categories == bar.getPresets().getCategories ("Ambient").size());
    CHECK (presetsInStyle == bar.getPresets().getFactoryNames ("Ambient").size());

    // AMPSTACK_SCREENSHOT=dir: the open menu (top level, Ambient, Ambient > Pads) drawn side by side.
    if (const auto shotDir = juce::SystemStats::getEnvironmentVariable ("AMPSTACK_SCREENSHOT", {}); shotDir.isNotEmpty())
    {
        DieslLookAndFeel lf;
        auto draw = [&lf] (const juce::PopupMenu& m, const juce::String& open) {
            const int width = 360;
            std::vector<std::pair<const juce::PopupMenu::Item*, int>> rows;
            int height = 8;
            for (juce::PopupMenu::MenuItemIterator it (m); it.next();)
            {
                int w = 0, h = 0;
                lf.getIdealPopupMenuItemSize (it.getItem().text, it.getItem().isSeparator, -1, w, h);
                rows.push_back ({ &it.getItem(), h });
                height += h;
            }
            juce::Image image (juce::Image::ARGB, width, height, true);
            juce::Graphics g (image);
            lf.drawPopupMenuBackground (g, width, height);
            int y = 4;
            for (auto [item, h] : rows)
            {
                const juce::Rectangle<int> area (0, y, width, h);
                if (item->isSectionHeader)
                    lf.drawPopupMenuSectionHeader (g, area, item->text);
                else
                    lf.drawPopupMenuItem (g, area, item->isSeparator, item->isEnabled, item->text == open, item->isTicked,
                                          item->subMenu != nullptr, item->text, item->shortcutKeyDescription, nullptr, nullptr);
                y += h;
            }
            return image;
        };
        const juce::PopupMenu* pads = nullptr;
        juce::String padsLabel;
        for (juce::PopupMenu::MenuItemIterator it (*ambient); it.next();)
            if (it.getItem().text.startsWith ("Pads"))
                pads = it.getItem().subMenu.get(), padsLabel = it.getItem().text;
        CHECK (pads != nullptr);
        if (pads == nullptr)
            return;
        const juce::Image columns[] { draw (menu, "Ambient"), draw (*ambient, padsLabel), draw (*pads, "Warm pad") };
        int width = 0, height = 0;
        for (const auto& c : columns)
            width += c.getWidth(), height = std::max (height, c.getHeight());
        juce::Image shot (juce::Image::ARGB, width, height, true);
        juce::Graphics g (shot);
        g.fillAll (palette::background);
        int x = 0, y = 0;
        for (const auto& c : columns)
        {
            g.drawImageAt (c, x, y);
            x += c.getWidth();
            y += 24; // each submenu opens next to its item, a little lower
        }
        const auto file = juce::File (shotDir).getChildFile ("Diesl-Synth-Menu.png");
        file.deleteFile();
        juce::FileOutputStream stream (file);
        juce::PNGImageFormat().writeImageToStream (shot, stream);
    }
}

TEST ("synth: playing does not allocate")
{
    ModuleProcessor p (std::make_unique<SynthModule>());
    BlockPresets presets (p.getState(), BlockPresetSpec::forModule (p.getModule()), presetRoot());
    presets.load ("Ambient pad"); // every effect on
    setParam (p.getState(), SynthModule::ids::oscUnison[0], 8.0f);
    setParam (p.getState(), SynthModule::ids::oscUnison[1], 8.0f);
    p.prepareToPlay (sr, 512);
    std::vector<float> l (512 * 40), r (512 * 40);
    play (p, l, r, { { 10, on (60) } }); // warm up
    std::vector<std::pair<int, juce::MidiMessage>> events;
    for (int i = 0; i < 12; ++i)
        events.push_back ({ 700 * i, on (48 + 3 * i) }); // more notes than voices: stealing too
    events.push_back ({ 9000, juce::MidiMessage::pitchWheel (1, 12000) });
    events.push_back ({ 12000, juce::MidiMessage::allNotesOff (1) });
    // The MIDI buffers are built before counting; only processBlock runs while it counts.
    std::vector<juce::MidiBuffer> blocks (40);
    for (auto& [at, m] : events)
        blocks[(size_t) at / 512].addEvent (m, at % 512);
    allocations = 0;
    countAllocations = true;
    for (int b = 0; b < 40; ++b)
    {
        float* chans[] { l.data() + 512 * b, r.data() + 512 * b };
        juce::AudioBuffer<float> buffer (chans, 2, 512);
        p.processBlock (buffer, blocks[(size_t) b]);
    }
    countAllocations = false;
    CHECK (allocations.load() == 0);
    CHECK (finite (l.data(), (int) l.size()));
}

TEST ("synth: the plugin is an instrument, mono out works, state round trip")
{
    ModuleProcessor p (std::make_unique<SynthModule>());
    CHECK (p.acceptsMidi());
    CHECK (p.getBusCount (true) == 0);
    juce::AudioProcessor::BusesLayout mono;
    mono.outputBuses.add (juce::AudioChannelSet::mono());
    CHECK (p.checkBusesLayoutSupported (mono));

    juce::Random rng (5);
    for (auto* param : p.getParameters())
        param->setValueNotifyingHost (rng.nextFloat());
    juce::MemoryBlock blob;
    p.getStateInformation (blob);
    ModuleProcessor q (std::make_unique<SynthModule>());
    q.setStateInformation (blob.getData(), (int) blob.getSize());
    // Compared as plain values: the state stores those, snapped to each parameter's step.
    auto plain = [] (juce::AudioProcessorParameter* param) {
        auto* r = dynamic_cast<juce::RangedAudioParameter*> (param);
        return r->convertFrom0to1 (r->getValue());
    };
    for (int i = 0; i < p.getParameters().size(); ++i)
        CHECK_NEAR (plain (q.getParameters()[i]), plain (p.getParameters()[i]), 1.0e-3 * std::max (1.0f, std::abs (plain (p.getParameters()[i]))));

    // Off: silence, whatever is played.
    ModuleProcessor s (std::make_unique<SynthModule>());
    setParam (s.getState(), SynthModule::ids::on, 0.0f);
    s.prepareToPlay (sr, 256);
    std::vector<float> l (4096, 0.3f), r (4096, 0.3f);
    play (s, l, r, { { 0, on (60) } }, 256);
    CHECK (peak (l, 0, 4096) == 0.0f && peak (r, 0, 4096) == 0.0f);
}

TEST ("synth: editor opens and renders")
{
    const auto shotDir = juce::SystemStats::getEnvironmentVariable ("AMPSTACK_SCREENSHOT", {});
    for (const char* preset : { "Outrun gallop arp", "Ambient pad" })
    {
        ModuleProcessor p (std::make_unique<SynthModule>());
        BlockPresets presets (p.getState(), BlockPresetSpec::forModule (p.getModule()), presetRoot());
        presets.load (preset);
        p.prepareToPlay (sr, 512);
        std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
        CHECK (editor != nullptr);
        CHECK (editor->getWidth() == p.getModule().getEditorSize().x);
        for (int k = 0; k < 60; ++k)
        {
            std::vector<float> l (512), r (512);
            play (p, l, r, k == 0 ? std::vector<std::pair<int, juce::MidiMessage>> { { 0, on (57) }, { 0, on (60) }, { 0, on (64) } }
                                  : std::vector<std::pair<int, juce::MidiMessage>> {});
            if (k % 4 == 0)
                juce::MessageManager::getInstance()->runDispatchLoopUntil (8);
        }
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
        CHECK (image.isValid());
        if (shotDir.isNotEmpty())
        {
            const auto file = juce::File (shotDir).getChildFile (juce::String ("Diesl-Synth") + (juce::String (preset) == "Ambient pad" ? "-Pad" : "") + ".png");
            file.deleteFile();
            juce::FileOutputStream stream (file);
            juce::PNGImageFormat().writeImageToStream (image, stream);
        }
    }
}

#ifdef DIESL_MODULES_BUILD_DIR
// The built plugin: a host sees an instrument, and it plays a note.
TEST ("vst3: Diesl Synth loads as an instrument and plays")
{
    const auto bundle = juce::File (DIESL_MODULES_BUILD_DIR).getChildFile ("DieslSynth_artefacts").getChildFile (DIESL_BUILD_CONFIG)
                            .getChildFile ("VST3").getChildFile ("Diesl Synth.vst3");
    CHECK (bundle.exists());
    if (! bundle.exists())
        return;
    juce::AudioPluginFormatManager formats;
    formats.addFormat (new juce::VST3PluginFormat());
    juce::OwnedArray<juce::PluginDescription> found;
    juce::VST3PluginFormat().findAllTypesForFile (found, bundle.getFullPathName());
    CHECK (found.size() == 1);
    if (found.isEmpty())
        return;
    CHECK (found[0]->isInstrument);
    juce::String error;
    auto plugin = formats.createPluginInstance (*found[0], sr, 512, error);
    CHECK (plugin != nullptr);
    if (plugin == nullptr)
        return;
    plugin->prepareToPlay (sr, 512);
    float level = 0.0f;
    for (int b = 0; b < 40; ++b)
    {
        juce::AudioBuffer<float> buffer (std::max (2, plugin->getTotalNumOutputChannels()), 512);
        buffer.clear();
        juce::MidiBuffer midi;
        if (b == 0)
            midi.addEvent (on (60), 0);
        plugin->processBlock (buffer, midi);
        level = std::max (level, buffer.getMagnitude (0, 0, 512));
    }
    CHECK_GT (level, 0.05f);
    plugin->releaseResources();
}
#endif

// --- Arpeggiator ---------------------------------------------------------------------------------------------------

namespace
{
struct ArpNote
{
    int at, note;
    bool on;
    float velocity = 0.0f;
};

// Runs the arp the way SynthModule does, n samples at a tempo, and lists what it plays. keys: (sample, note, down).
std::vector<ArpNote> runArp (Arp& a, int n, double bpm, std::vector<std::tuple<int, int, bool>> keys)
{
    std::vector<ArpNote> out;
    size_t k = 0;
    int done = 0;
    while (done < n)
    {
        while (k < keys.size() && std::get<0> (keys[k]) <= done)
        {
            const auto& [at, note, down] = keys[k++];
            down ? a.keyDown (note, 0.8f) : a.keyUp (note);
        }
        a.advance (0, bpm);
        int until = n - done;
        if (k < keys.size())
            until = std::min (until, std::get<0> (keys[k]) - done);
        int run = a.samplesUntilEvent (until);
        if (run == 0)
        {
            Arp::Event events[3];
            const int count = a.next (events);
            for (int i = 0; i < count; ++i)
                out.push_back ({ done, events[i].note, events[i].velocity > 0.0f, events[i].velocity });
            run = std::max (1, a.samplesUntilEvent (until));
        }
        a.advance (run, bpm);
        done += run;
    }
    return out;
}

std::vector<int> onsets (const std::vector<ArpNote>& notes, std::vector<int>* times = nullptr)
{
    std::vector<int> result;
    for (const auto& n : notes)
        if (n.on)
        {
            result.push_back (n.note);
            if (times != nullptr)
                times->push_back (n.at);
        }
    return result;
}
} // namespace

TEST ("synth arp: up, down, up-down, as played and octaves, in tempo to the sample")
{
    auto play = [] (Arp::Mode mode, int octaves, std::vector<std::tuple<int, int, bool>> keys, std::vector<int>* times = nullptr) {
        Arp a;
        a.prepare (sr);
        a.setSettings (mode, 3, octaves, 0.5f, false); // 1/16
        return onsets (runArp (a, (int) sr, 120.0, std::move (keys)), times);
    };
    const std::vector<std::tuple<int, int, bool>> chord { { 0, 64, true }, { 0, 60, true }, { 0, 67, true } };
    std::vector<int> times;
    auto up = play (Arp::Mode::up, 1, chord, &times);
    // 120 BPM, 1/16: a note every 6000 samples at 48 kHz, eight in a second.
    CHECK (up.size() == 8);
    CHECK ((std::vector<int> (up.begin(), up.begin() + 4) == std::vector<int> { 60, 64, 67, 60 }));
    for (size_t i = 0; i < times.size(); ++i)
        CHECK (times[i] == (int) i * 6000);
    auto down = play (Arp::Mode::down, 1, chord);
    CHECK ((std::vector<int> (down.begin(), down.begin() + 4) == std::vector<int> { 67, 64, 60, 67 }));
    auto bounce = play (Arp::Mode::upDown, 1, chord);
    CHECK ((std::vector<int> (bounce.begin(), bounce.begin() + 6) == std::vector<int> { 60, 64, 67, 64, 60, 64 }));
    auto octaves = play (Arp::Mode::up, 2, chord);
    CHECK ((std::vector<int> (octaves.begin(), octaves.begin() + 7) == std::vector<int> { 60, 64, 67, 72, 76, 79, 60 }));
    auto played = play (Arp::Mode::played, 1, { { 0, 67, true }, { 0, 60, true }, { 0, 64, true } });
    CHECK ((std::vector<int> (played.begin(), played.begin() + 4) == std::vector<int> { 67, 60, 64, 67 }));
    auto random = play (Arp::Mode::random, 2, chord);
    for (int n : random)
        CHECK (n == 60 || n == 64 || n == 67 || n == 72 || n == 76 || n == 79);
}

TEST ("synth arp: gate, release, hold, and every note that starts also stops")
{
    Arp a;
    a.prepare (sr);
    a.setSettings (Arp::Mode::up, 3, 1, 0.25f, false);
    // Keys down for half a second, then up: the pattern stops and its last note ends.
    auto notes = runArp (a, (int) sr, 120.0, { { 0, 60, true }, { 0, 64, true }, { 24000, 60, false }, { 24000, 64, false } });
    int sounding = 0, last = 0;
    for (const auto& n : notes)
    {
        sounding += n.on ? 1 : -1;
        CHECK (sounding >= 0 && sounding <= 1);
        last = n.at;
        // Gate 25%: every note stops 1500 samples after it starts.
        if (! n.on && n.at < 24000)
            CHECK (n.at % 6000 == 1500);
    }
    CHECK (sounding == 0);
    CHECK (last <= 24000);
    CHECK (onsets (notes).size() == 4);

    // Hold: the chord keeps playing after the keys are let go; a new key with none held starts a new set.
    Arp h;
    h.prepare (sr);
    h.setSettings (Arp::Mode::up, 3, 1, 0.5f, true);
    std::vector<int> times;
    auto held = onsets (runArp (h, (int) sr * 2, 120.0, { { 0, 60, true }, { 0, 64, true }, { 100, 60, false }, { 100, 64, false },
                                                          { 48000, 70, true }, { 48100, 70, false } }), &times);
    CHECK (held.size() == 16);
    for (size_t i = 0; i < held.size(); ++i)
        CHECK (times[i] < 48000 ? (held[i] == 60 || held[i] == 64) : held[i] == 70);

    // Gate 100%: the next note starts before the old one stops, so Legato can slide.
    Arp l;
    l.prepare (sr);
    l.setSettings (Arp::Mode::up, 3, 1, 1.0f, false);
    auto legato = runArp (l, 13000, 120.0, { { 0, 60, true }, { 0, 64, true } });
    CHECK (legato.size() >= 3);
    CHECK (legato[1].on && legato[1].note == 64 && legato[1].at == 6000);
    CHECK (! legato[2].on && legato[2].note == 60 && legato[2].at == 6000);
}

TEST ("synth arp: the step pattern rests, accents and loops; the note order waits on a rest")
{
    Arp a;
    a.prepare (sr);
    a.setSettings (Arp::Mode::up, 3, 1, 1.0f, false); // 1/16, gate full open: a rest still stops the note
    // Four steps: Note, Rest, Accent, Note.
    uint8_t pattern[Arp::maxSteps] { Arp::note, Arp::rest, Arp::accent, Arp::note };
    a.setPattern (pattern, 4);
    auto notes = runArp (a, 8 * 6000, 120.0, { { 0, 60, true }, { 0, 64, true }, { 0, 67, true } });
    std::vector<int> times;
    std::vector<float> velocities;
    for (const auto& n : notes)
        if (n.on)
            velocities.push_back (n.velocity);
    const auto played = onsets (notes, &times);
    // Eight steps = two loops of the pattern: six notes, the order goes on across the rests.
    CHECK ((played == std::vector<int> { 60, 64, 67, 60, 64, 67 }));
    CHECK ((times == std::vector<int> { 0, 12000, 18000, 24000, 36000, 42000 }));
    CHECK (velocities.size() == 6);
    CHECK_NEAR (velocities[0], 0.8f, 1.0e-6);
    CHECK_NEAR (velocities[1], std::min (1.0f, 0.8f + Arp::accentBoost), 1.0e-6);
    CHECK_NEAR (velocities[4], std::min (1.0f, 0.8f + Arp::accentBoost), 1.0e-6);
    // On the rest the sounding note stops, right at the step.
    bool stopped = false;
    for (const auto& n : notes)
        stopped = stopped || (! n.on && n.note == 60 && n.at == 6000);
    CHECK (stopped);
    int sounding = 0;
    for (const auto& n : notes)
    {
        sounding += n.on ? 1 : -1;
        CHECK (sounding >= 0 && sounding <= 2); // legato overlap: at most the old and the new note
    }

    // The default pattern (all Note, 16 steps) plays every step, as before the pattern existed.
    Arp b;
    b.prepare (sr);
    b.setSettings (Arp::Mode::up, 3, 1, 0.5f, false);
    CHECK (onsets (runArp (b, (int) sr, 120.0, { { 0, 60, true } })).size() == 8);
}

TEST ("synth arp: in the plugin it plays in tempo, turns on and off cleanly, allocates nothing")
{
    ModuleProcessor p (std::make_unique<SynthModule>());
    auto set = [&p] (const char* id, float value) {
        auto* param = p.getState().getParameter (id);
        param->setValueNotifyingHost (param->convertTo0to1 (value));
    };
    set (SynthModule::ids::arpOn, 1.0f);
    set (SynthModule::ids::arpGate, 0.3f);
    set (SynthModule::ids::attack, 1.0f);
    set (SynthModule::ids::release, 10.0f);
    set (ChorusModule::ids::on, 0.0f);
    p.prepareToPlay (sr, 512);
    const int n = (int) sr;
    std::vector<float> l ((size_t) n), r ((size_t) n);
    std::vector<juce::MidiBuffer> blocks ((size_t) (n + 511) / 512);
    for (int note : { 48, 52, 55 })
        blocks[0].addEvent (on (note), 0);
    allocations = 0;
    countAllocations = true;
    for (int b = 0; b * 512 < n; ++b)
    {
        const int len = std::min (512, n - b * 512);
        float* chans[] { l.data() + 512 * b, r.data() + 512 * b };
        juce::AudioBuffer<float> buffer (chans, 2, len);
        p.processBlock (buffer, blocks[(size_t) b]);
    }
    countAllocations = false;
    CHECK (allocations.load() == 0);
    CHECK (finite (l.data(), n));
    // The host gives no tempo here, so 120 BPM: a 1/16 step is 6000 samples, the gate 30% of it. Each step is loud
    // at its start and nearly silent before the next one.
    for (int step = 1; step < 7; ++step)
    {
        const float start = rms (l.data() + step * 6000 + 100, 400), gap = rms (l.data() + step * 6000 + 5000, 400);
        INFO ("step " << step << ": " << db (start) << " dB at the start, " << db (gap) << " dB in the gap");
        CHECK_GT (start, gap * 8.0f);
    }

    // The page's step lights see the step that plays (a second at 1/16 = step 8 of 16 last, 0-based 7).
    auto* synth = dynamic_cast<SynthModule*> (&p.getModule());
    CHECK (synth != nullptr && synth->getArpStep() == 7);

    // Arp off while the keys are still down: they sound straight again, as a chord.
    set (SynthModule::ids::arpOn, 0.0f);
    std::vector<float> l2 (24000), r2 (24000);
    play (p, l2, r2, {});
    CHECK_GT (rms (l2.data() + 12000, 4800), rms (l.data() + 5000, 400) * 4.0f);
}
