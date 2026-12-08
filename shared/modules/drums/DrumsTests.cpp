#include "TestFramework.h"
#include "shared/modules/drums/DrumsModule.h"
#include "shared/modules/drums/KitInstall.h"
#include "shared/modules/drums/SampleKits.h"
#include "shared/modules/drums/SynthKits.h"
#include "shared/tests/AllocationCounter.h"
#include "shared/tests/ModuleTestHelpers.h"

#include <set>

namespace
{
juce::File miniSampleKits(); // the sample kit downloads, small (below)
}

using namespace diesl;
using namespace diesl::drums;
using namespace test;

namespace
{
constexpr double sr = 48000.0;
constexpr int hitsPerKind = 6;

// A sound per kind of hit that the tests can tell apart by frequency; the open hat and cymbals ring long.
double frequencyOf (Hit h)
{
    static const double f[numHits] { 60, 200, 900, 7000, 6000, 3000, 150, 110, 90, 4000, 4500, 5000, 2500 };
    return f[(int) h];
}
double secondsOf (Hit h) { return h == Hit::hatOpen ? 2.0 : (h == Hit::crash1 || h == Hit::crash2) ? 1.5 : 0.5; }

// A small DrumGizmo kit with DRSKit's instrument and channel names: six hits per instrument, the k-th with power
// (k+1)^2 and amplitude 0.1 (k+1). Each WAV holds the close mic (none for the cymbals), the overheads at half and the
// room at a quarter, plus a bleed channel the plugin must ignore.
juce::File miniKit()
{
    static const juce::File folder = [] {
        const auto root = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("diesl-drums-kit", {}, false);
        const auto kit = root.getChildFile ("DRSKit");
        const auto& spec = drsKit();
        for (const auto& source : spec.sources)
        {
            if (source.instrument == nullptr)
                continue;
            const auto dir = kit.getChildFile (source.instrument);
            dir.getChildFile ("samples").createDirectory();
            const bool close = juce::String (source.closeMic).isNotEmpty();
            juce::StringArray names;
            if (close)
                names.add (source.closeMic);
            names.addArray ({ spec.overheads[0], spec.overheads[1], spec.room[0], spec.room[1], "Bleed" });
            juce::String xml = "<?xml version='1.0' encoding='UTF-8'?>\n<instrument version=\"2.0\" name=\"" + juce::String (source.instrument) + "\">\n <samples>\n";
            for (int k = 0; k < hitsPerKind; ++k)
            {
                const auto wavName = juce::String (k + 1) + "-" + source.instrument + ".wav";
                const int frames = (int) (secondsOf (source.hit) * 44100.0);
                juce::AudioBuffer<float> audio (names.size(), frames);
                const double tau = secondsOf (source.hit) > 1.0 ? 1.0 : 0.15;
                for (int i = 0; i < frames; ++i)
                {
                    const float x = 0.1f * (float) (k + 1) * (float) std::exp (-i / (tau * 44100.0))
                                  * (float) std::sin (2.0 * juce::MathConstants<double>::pi * frequencyOf (source.hit) * i / 44100.0);
                    int c = 0;
                    if (close)
                        audio.setSample (c++, i, x);
                    audio.setSample (c++, i, 0.5f * x);
                    audio.setSample (c++, i, 0.5f * x);
                    audio.setSample (c++, i, 0.25f * x);
                    audio.setSample (c++, i, 0.25f * x);
                    audio.setSample (c, i, 0.9f); // bleed: must not be heard
                }
                const auto wav = dir.getChildFile ("samples").getChildFile (wavName);
                std::unique_ptr<juce::AudioFormatWriter> writer (juce::WavAudioFormat().createWriterFor (
                    new juce::FileOutputStream (wav), 44100.0, (unsigned int) names.size(), 24, {}, 0));
                writer->writeFromAudioSampleBuffer (audio, 0, frames);
                // Written in reverse order: the loader sorts by power.
                xml << "  <sample name=\"h" << k << "\" power=\"" << (double) ((k + 1) * (k + 1)) << "\">\n";
                for (int c = names.size(); --c >= 0;)
                    xml << "   <audiofile channel=\"" << names[c] << "\" file=\"samples/" << wavName << "\" filechannel=\"" << (c + 1) << "\"/>\n";
                xml << "  </sample>\n";
            }
            xml << " </samples>\n</instrument>\n";
            dir.getChildFile (juce::String (source.instrument) + ".xml").replaceWithText (xml);
        }
        return kit;
    }();
    return folder;
}

const Kit& loadedMiniKit()
{
    static const auto kit = [] {
        juce::String error;
        auto k = loadDrumGizmoKit (drsKit(), miniKit(), {}, error);
        if (k == nullptr)
            INFO ("mini kit: " << error);
        return std::shared_ptr<const Kit> (std::move (k));
    }();
    return *kit;
}

float peak (const std::vector<float>& x, int from, int to)
{
    float m = 0.0f;
    for (int i = std::max (0, from); i < std::min ((int) x.size(), to); ++i)
        m = std::max (m, std::abs (x[(size_t) i]));
    return m;
}

struct Out
{
    std::vector<float> left, right;
};

Out renderEngine (Engine& e, const MixSettings& mix, int n)
{
    Out o { std::vector<float> ((size_t) n), std::vector<float> ((size_t) n) };
    for (int start = 0; start < n; start += 256)
        e.render (o.left.data() + start, o.right.data() + start, std::min (256, n - start), mix);
    return o;
}

// One hit through a fresh engine with the mini kit.
Out playHit (int note, float velocity, const MixSettings& mix, int n = (int) sr / 2)
{
    Engine e;
    e.prepare (sr);
    e.setKit (&loadedMiniKit(), 1);
    e.noteOn (note, velocity, mix);
    return renderEngine (e, mix, n);
}

juce::MidiMessage on (int note, float velocity = 0.8f) { return juce::MidiMessage::noteOn (10, note, velocity); }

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

// Two bars of a GM rock groove at 120 BPM: kick on 1 and 3, snare on 2 and 4, closed hats in eighths, an open hat
// at the end, a crash on the first beat.
std::vector<std::pair<int, juce::MidiMessage>> groove()
{
    std::vector<std::pair<int, juce::MidiMessage>> events;
    const int eighth = (int) (sr * 0.25);
    for (int i = 0; i < 16; ++i)
    {
        events.push_back ({ i * eighth, on (i == 15 ? 46 : 42, i % 2 == 0 ? 0.8f : 0.55f) });
        if (i % 4 == 0)
            events.push_back ({ i * eighth, on (36, 0.9f) });
        if (i % 4 == 2)
            events.push_back ({ i * eighth, on (38, 0.85f) });
    }
    events.push_back ({ 0, on (49, 0.9f) });
    std::stable_sort (events.begin(), events.end(), [] (const auto& a, const auto& b) { return a.first < b.first; });
    return events;
}

DrumsModule& drumsOf (ModuleProcessor& p) { return static_cast<DrumsModule&> (p.getModule()); }

juce::File presetRoot()
{
    auto root = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("diesl-drums-presets-test");
    root.deleteRecursively();
    return root;
}
} // namespace

TEST ("drums: General MIDI drum notes play the right pieces")
{
    const std::pair<int, Hit> map[] { { 35, Hit::kick }, { 36, Hit::kick }, { 37, Hit::sideStick }, { 38, Hit::snare }, { 40, Hit::snare },
                                      { 42, Hit::hatClosed }, { 44, Hit::hatPedal }, { 46, Hit::hatOpen }, { 22, Hit::hatClosed },
                                      { 26, Hit::hatOpen }, { 50, Hit::tom1 }, { 48, Hit::tom1 }, { 47, Hit::tom2 }, { 45, Hit::tom2 },
                                      { 43, Hit::tom3 }, { 41, Hit::tom3 }, { 49, Hit::crash1 }, { 57, Hit::crash2 }, { 55, Hit::crash1 },
                                      { 52, Hit::crash2 }, { 51, Hit::ride }, { 59, Hit::ride }, { 53, Hit::rideBell },
                                      { 39, Hit::clap }, { 54, Hit::perc }, { 56, Hit::perc }, { 70, Hit::perc } };
    for (const auto& [note, hit] : map)
    {
        INFO ("note " << note);
        CHECK (hitForNote (note) == (int) hit);
    }
    for (int note : { 0, 58, 60, 127 })
        CHECK (hitForNote (note) == -1);
    // A click on a pad plays that pad, and the hi-hat pieces share one pad.
    for (int p = 0; p < numPieces; ++p)
        CHECK (pieceOf ((Hit) hitForNote (noteForPiece ((Piece) p))) == (Piece) p);
    CHECK (pieceOf (Hit::hatPedal) == Piece::hihat && pieceOf (Hit::rideBell) == Piece::ride);
    CHECK (chokeGroup (Hit::hatOpen) != 0 && chokeGroup (Hit::hatOpen) == chokeGroup (Hit::hatClosed) && chokeGroup (Hit::snare) == 0);
}

TEST ("drums: the DrumGizmo loader reads every hit, sorted by strength, into close, overhead and room stems")
{
    CHECK (isKitInstalled (drsKit(), miniKit()));
    CHECK (! isKitInstalled (drsKit(), miniKit().getSiblingFile ("nothing")));
    const auto& kit = loadedMiniKit();
    CHECK (kit.sampleRate == 44100.0);
    for (int h = 0; h < numHits; ++h)
    {
        INFO (hitName ((Hit) h));
        const auto& a = kit.hits[(size_t) h];
        if ((Hit) h == Hit::clap || (Hit) h == Hit::perc)
        {
            CHECK (a.samples.empty()); // DRSKit has neither
            continue;
        }
        CHECK (a.samples.size() == (size_t) hitsPerKind);
        for (size_t i = 1; i < a.samples.size(); ++i)
            CHECK_GT (a.samples[i].strength, a.samples[i - 1].strength);
        CHECK (a.hasClose == ((Hit) h != Hit::crash1 && (Hit) h != Hit::crash2));
    }
    // The snare's loudest hit: the close stem twice the overheads, four times the room; the bleed channel left out.
    const auto& s = kit.hits[(size_t) Hit::snare].samples.back();
    float close = 0, ohL = 0, ohR = 0, roomL = 0;
    for (int i = 0; i < s.frames; ++i)
    {
        close = std::max (close, std::abs ((float) s.data[(size_t) i * 5]));
        ohL = std::max (ohL, std::abs ((float) s.data[(size_t) i * 5 + 1]));
        ohR = std::max (ohR, std::abs ((float) s.data[(size_t) i * 5 + 2]));
        roomL = std::max (roomL, std::abs ((float) s.data[(size_t) i * 5 + 3]));
    }
    CHECK_NEAR (close * s.gain, 0.6f, 0.01f);
    CHECK_NEAR (ohL / close, 0.5f, 0.01f);
    CHECK_NEAR (ohR / close, 0.5f, 0.01f);
    CHECK_NEAR (roomL / close, 0.25f, 0.01f);

    // At most maxPerHit hits, still from the softest to the hardest; long tails cut with a fade.
    LoadOptions few;
    few.maxPerHit = 3;
    few.maxSeconds = 1.0;
    juce::String error;
    const auto small = loadDrumGizmoKit (drsKit(), miniKit(), few, error);
    CHECK (small != nullptr);
    if (small == nullptr)
        return;
    const auto& snares = small->hits[(size_t) Hit::snare].samples;
    CHECK (snares.size() == 3);
    CHECK_NEAR (snares.front().strength, 1.0f, 1.0e-4f);
    CHECK_NEAR (snares.back().strength, (float) hitsPerKind, 1.0e-4f);
    const auto& open = small->hits[(size_t) Hit::hatOpen].samples.back();
    CHECK (open.frames <= 44100);
    CHECK (std::abs (open.data[(size_t) (open.frames - 1) * 5]) < 50);

    // A missing kit is an error, not a crash.
    CHECK (loadDrumGizmoKit (drsKit(), miniKit().getSiblingFile ("nothing"), {}, error) == nullptr);
    CHECK (error.isNotEmpty());
}

TEST ("drums: velocity picks the recorded layer, round robin never repeats a hit")
{
    const auto& snare = loadedMiniKit().hits[(size_t) Hit::snare];
    juce::Random random (1);
    float gain = 0.0f;
    CHECK (pickSample (snare, 0.05f, -1, random, gain) <= 1);
    CHECK (pickSample (snare, 1.0f, -1, random, gain) >= hitsPerKind - 2);

    // The same velocity over and over: never the same sample twice in a row, and more than one in use.
    int last = -1;
    std::set<int> used;
    for (int i = 0; i < 30; ++i)
    {
        const int pick = pickSample (snare, 0.5f, last, random, gain);
        CHECK (pick != last);
        CHECK (std::abs (pick - 2) <= 1); // 0.5 of the strongest (6) is nearest to the third hit
        used.insert (pick);
        last = pick;
    }
    CHECK_GT ((int) used.size(), 1);

    // Louder with velocity, smoothly: the level follows the velocity across the layers.
    MixSettings mix;
    float previous = 0.0f;
    for (float v : { 0.1f, 0.25f, 0.5f, 0.75f, 1.0f })
    {
        const auto o = playHit (38, v, mix);
        const float level = peak (o.left, 0, (int) o.left.size());
        INFO ("velocity " << v << ": peak " << level);
        CHECK_GT (level, previous * 1.2f);
        previous = level;
    }
}

TEST ("drums: the closed hi-hat and the pedal choke the open one, other pieces do not")
{
    MixSettings mix;
    const int at = (int) (sr * 0.2), from = at + (int) (sr * 0.03), len = (int) (sr * 0.1);
    auto openHatAfter = [&] (int second) {
        Engine e;
        e.prepare (sr);
        e.setKit (&loadedMiniKit(), 1);
        e.noteOn (46, 0.8f, mix);
        Out o { std::vector<float> ((size_t) (at + 2 * len)), std::vector<float> ((size_t) (at + 2 * len)) };
        e.render (o.left.data(), o.right.data(), at, mix);
        if (second > 0)
            e.noteOn (second, 0.8f, mix);
        e.render (o.left.data() + at, o.right.data() + at, 2 * len, mix);
        CHECK (e.lastPick (Hit::hatOpen) >= 0);
        return tone (o.left.data() + from, len, 3000.0, sr);
    };
    const float ringing = openHatAfter (0);
    CHECK_GT (ringing, 0.01f);
    for (int choke : { 42, 44 })
    {
        const float after = openHatAfter (choke);
        INFO ("note " << choke << ": open hat " << db (ringing) << " dB, after the choke " << db (after) << " dB");
        CHECK_LT (db (after), db (ringing) - 40.0f);
    }
    // A snare or the ride does not stop the hi-hat.
    for (int other : { 38, 51 })
        CHECK_NEAR (db (openHatAfter (other)), db (ringing), 0.5f);
}

TEST ("drums: pad level, pan, tune, decay and on/off")
{
    MixSettings mix;
    const auto plain = playHit (38, 1.0f, mix);
    const float top = peak (plain.left, 0, (int) plain.left.size());
    CHECK_GT (top, 0.1f);

    auto snare = [&mix] () -> PadSettings& { return mix.pads[(size_t) Piece::snare]; };
    snare().gain = 0.5f;
    CHECK_NEAR (peak (playHit (38, 1.0f, mix).left, 0, (int) sr / 2) / top, 0.5f, 0.02f);
    snare() = {};

    snare().pan = -1.0f;
    const auto left = playHit (38, 1.0f, mix);
    CHECK_GT (peak (left.left, 0, (int) sr / 2), top);
    CHECK_LT (peak (left.right, 0, (int) sr / 2), 1.0e-4f);
    snare() = {};

    // +12 semitones: an octave up (the mini snare is 200 Hz).
    snare().tune = 12.0f;
    const auto up = playHit (38, 1.0f, mix);
    CHECK_GT (tone (up.left.data(), 4800, 400.0, sr), 10.0f * tone (up.left.data(), 4800, 200.0, sr));
    snare() = {};

    // Decay: the tail after 150 ms is far quieter than the natural ring.
    snare().decay = 0.1f;
    const auto shortHit = playHit (38, 1.0f, mix);
    const int tail = (int) (sr * 0.15);
    CHECK_LT (db (rms (shortHit.left.data() + tail, 4800)), db (rms (plain.left.data() + tail, 4800)) - 20.0f);
    snare() = {};

    // Off: its notes play nothing; the others still do.
    snare().on = false;
    CHECK (peak (playHit (38, 1.0f, mix).left, 0, (int) sr / 2) == 0.0f);
    CHECK_GT (peak (playHit (36, 1.0f, mix).left, 0, (int) sr / 2), 0.0f);

    // Room and overheads at zero leave a kick with only its close mic; a cymbal keeps its overheads.
    MixSettings dry;
    dry.room = 0.0f;
    dry.overheads = 0.0f;
    const auto kick = playHit (36, 1.0f, dry);
    const auto crash = playHit (49, 1.0f, dry);
    CHECK_NEAR (peak (kick.left, 0, (int) sr / 2), peak (kick.right, 0, (int) sr / 2), 1.0e-4f);
    CHECK_GT (peak (crash.left, 0, (int) sr / 2), 0.05f);
}

TEST ("drums: the plugin plays a GM groove once the kit loads, a pad click plays, no allocation while playing")
{
    ModuleProcessor p (std::make_unique<DrumsModule>());
    auto& drums = drumsOf (p);
    CHECK (p.acceptsMidi());
    CHECK (p.getBusCount (true) == 0);
    // The library in the tests has no kit: it says so and plays silence.
    CHECK (drums.getKitStatus().state == DrumsModule::KitState::missing);
    p.prepareToPlay (sr, 512);
    std::vector<float> l ((size_t) sr, 0.0f), r ((size_t) sr, 0.0f);
    play (p, l, r, groove());
    CHECK (peak (l, 0, (int) l.size()) == 0.0f);

    drums.loadKitFrom (miniKit());
    CHECK (drums.waitForKit (20000));
    CHECK (drums.getLoadedKit() != nullptr);
    // Another plugin in the same host shares the kit instead of loading it again.
    ModuleProcessor q (std::make_unique<DrumsModule>());
    drumsOf (q).loadKitFrom (miniKit());
    CHECK (drumsOf (q).waitForKit (20000));
    CHECK (drumsOf (q).getLoadedKit() == drums.getLoadedKit());

    const int n = (int) sr * 4;
    l.assign ((size_t) n, 0.0f);
    r.assign ((size_t) n, 0.0f);
    play (p, l, r, groove());
    CHECK (finite (l.data(), n) && finite (r.data(), n));
    CHECK_GT (peak (l, 0, n), 0.05f);
    // Every piece of the groove sounded: kick, snare, hi-hat (closed and open), crash.
    for (auto piece : { Piece::kick, Piece::snare, Piece::hihat, Piece::crash1 })
        CHECK_GT (drums.getEngine().hitCounts[(size_t) piece].load(), 0);

    // A click on the Tom 1 pad.
    const int before = drums.getEngine().hitCounts[(size_t) Piece::tom1].load();
    drums.triggerPad (Piece::tom1, 0.9f);
    std::vector<float> a (2048), b (2048);
    play (p, a, b, {});
    CHECK (drums.getEngine().hitCounts[(size_t) Piece::tom1].load() == before + 1);
    CHECK_GT (peak (a, 0, 2048), 0.01f);

    // Playing (with the whole kit bus on) does not allocate.
    BlockPresets (p.getState(), BlockPresetSpec::forModule (p.getModule()), presetRoot()).load ("Indie");
    std::vector<juce::MidiBuffer> blocks ((size_t) n / 512 + 1);
    for (auto& [at, m] : groove())
        blocks[(size_t) at / 512].addEvent (m, at % 512);
    play (p, l, r, groove()); // warm up
    allocations = 0;
    countAllocations = true;
    for (size_t k = 0; k + 1 < blocks.size(); ++k)
    {
        float* chans[] { l.data() + 512 * k, r.data() + 512 * k };
        juce::AudioBuffer<float> buffer (chans, 2, 512);
        p.processBlock (buffer, blocks[k]);
    }
    countAllocations = false;
    CHECK (allocations.load() == 0);
}

TEST ("drums: presets load and play, the kit bus travels with them, state round trip")
{
    ModuleProcessor p (std::make_unique<DrumsModule>());
    BlockPresets presets (p.getState(), BlockPresetSpec::forModule (p.getModule()), presetRoot());
    CHECK (presets.getSpec().folder == "Drums");
    for (const char* name : { "Natural", "Punk rock", "Indie", "Ballad" })
        CHECK (presets.getFactoryNames().contains (name));
    CHECK (presets.getParameterIds().contains (DrumBusModule::ids::on));
    CHECK (presets.getParameterIds().contains (ReverbModule::ids::mix));
    CHECK (! presets.getParameterIds().contains (DrumsModule::ids::on));
    // A fresh plugin is the Natural preset.
    CHECK (presets.findMatch() == "Natural");

    drumsOf (p).loadKitFrom (miniKit());
    drumsOf (p).setSampleKitRoot (miniSampleKits());
    CHECK (drumsOf (p).waitForKit (20000));
    for (const auto& name : presets.getFactoryNames())
    {
        CHECK (presets.load (name));
        CHECK (presets.findMatch() == name);
        // An electronic preset picks its kit (made by the plugin); the acoustic ones come back to the mini kit.
        drumsOf (p).applyPendingKitChange();
        CHECK (drumsOf (p).waitForKit (20000));
        p.reset();
        p.prepareToPlay (sr, 512);
        const int n = (int) sr * 4;
        std::vector<float> l ((size_t) n), r ((size_t) n);
        play (p, l, r, groove());
        INFO (name << ": peak " << db (std::max (peak (l, 0, n), peak (r, 0, n))) << " dB");
        CHECK (finite (l.data(), n) && finite (r.data(), n));
        CHECK_GT (peak (l, 0, n), 0.01f);
    }

    juce::Random rng (7);
    for (auto* param : p.getParameters())
        param->setValueNotifyingHost (rng.nextFloat());
    juce::MemoryBlock blob;
    p.getStateInformation (blob);
    ModuleProcessor q (std::make_unique<DrumsModule>());
    q.setStateInformation (blob.getData(), (int) blob.getSize());
    // Compared as plain values: the state stores those, snapped to each parameter's step.
    auto plain = [] (juce::AudioProcessorParameter* param) {
        auto* r = dynamic_cast<juce::RangedAudioParameter*> (param);
        return r->convertFrom0to1 (r->getValue());
    };
    for (int i = 0; i < p.getParameters().size(); ++i)
        CHECK_NEAR (plain (q.getParameters()[i]), plain (p.getParameters()[i]), 1.0e-3 * std::max (1.0f, std::abs (plain (p.getParameters()[i]))));
}

TEST ("drums: the electronic kits are made: every hit sounds, layers get louder, a sane size")
{
    for (int k = 1; k < numKitChoices; ++k)
    {
        const auto choice = (KitChoice) k;
        if (! isSynthKitChoice (choice))
        {
            CHECK (makeSynthKit (choice, sr) == nullptr);
            continue;
        }
        const auto start = juce::Time::getMillisecondCounterHiRes();
        auto kit = makeSynthKit (choice, sr);
        CHECK (kit != nullptr);
        if (kit == nullptr)
            continue;
        INFO (kitChoiceName (choice) << ": made in " << (juce::Time::getMillisecondCounterHiRes() - start) << " ms, "
              << kit->bytes() / 1000000 << " MB");
        CHECK_LT (kit->bytes(), (size_t) 120000000);
        for (int h = 0; h < numHits; ++h)
        {
            const auto& a = kit->hits[(size_t) h];
            CHECK (kit->has ((Hit) h));
            for (size_t i = 0; i < a.samples.size(); ++i)
            {
                const auto& smp = a.samples[i];
                CHECK (smp.frames > 0);
                CHECK ((int) smp.data.size() == smp.frames * Sample::stems);
                CHECK (std::isfinite (smp.gain));
                if (i > 0)
                    CHECK (smp.strength >= a.samples[i - 1].strength * 0.9f);
            }
            // Cymbals have no close mic, the rest do.
            const auto piece = pieceOf ((Hit) h);
            CHECK (a.hasClose == ! (piece == Piece::crash1 || piece == Piece::crash2 || piece == Piece::ride));
        }
        // The same kit every time.
        auto again = makeSynthKit (choice, sr);
        CHECK (again->hits[0].samples[0].data == kit->hits[0].samples[0].data);
    }
    CHECK (makeSynthKit (KitChoice::acoustic, sr) == nullptr);
}

TEST ("drums: the Kit parameter switches kits, every electronic preset plays the groove at the acoustic kit's level")
{
    ModuleProcessor p (std::make_unique<DrumsModule>());
    auto& drums = drumsOf (p);
    BlockPresets presets (p.getState(), BlockPresetSpec::forModule (p.getModule()), presetRoot());
    for (const char* name : { "Synthwave", "Outrun", "Ambient", "Low roar", "Universe", "Deep space", "Lo-fi", "Dusty tape", "Dusty boom bap" })
    {
        CHECK (presets.load (name));
        drums.applyPendingKitChange();
        CHECK (drums.waitForKit (20000));
        CHECK (drums.getKitChoice() != KitChoice::acoustic);
        CHECK (drums.getLoadedKit() != nullptr && drums.getLoadedKit()->name == kitChoiceName (drums.getKitChoice()));
        p.reset();
        p.prepareToPlay (sr, 512);
        const int n = (int) sr * 4;
        std::vector<float> l ((size_t) n), r ((size_t) n);
        play (p, l, r, groove());
        const float top = std::max (peak (l, 0, n), peak (r, 0, n));
        INFO (name << ": peak " << db (top) << " dB, RMS " << db (rms (l)) << " dB");
        CHECK (finite (l.data(), n) && finite (r.data(), n));
        // The same window as the real DRSKit's presets: switching kits does not jump in loudness.
        CHECK_LT (db (top), -3.0f);
        CHECK_GT (db (rms (l)), -28.0f);
        CHECK_LT (db (rms (l)), -24.0f);
        const auto renderDir = juce::SystemStats::getEnvironmentVariable ("DIESL_DRUMS_RENDER", {});
        if (renderDir.isNotEmpty())
        {
            juce::AudioBuffer<float> audio (2, n);
            audio.copyFrom (0, 0, l.data(), n);
            audio.copyFrom (1, 0, r.data(), n);
            const auto file = juce::File (renderDir).getChildFile ("groove-" + juce::String (name).replaceCharacter (' ', '-') + ".wav");
            file.deleteFile();
            std::unique_ptr<juce::AudioFormatWriter> writer (juce::WavAudioFormat().createWriterFor (new juce::FileOutputStream (file), sr, 2, 24, {}, 0));
            writer->writeFromAudioSampleBuffer (audio, 0, n);
        }
    }
    // Back to the acoustic kit: missing in the tests' library, so silence, not the electronic kit from before.
    CHECK (presets.load ("Natural"));
    drums.applyPendingKitChange();
    CHECK (drums.getKitChoice() == KitChoice::acoustic);
    CHECK (drums.getKitStatus().state == DrumsModule::KitState::missing);
    CHECK (drums.getLoadedKit() == nullptr);
}

TEST ("drums: the note map starts on 36 (GM), 48 or 60; the side stick (37), clap (39) and perc (54, 56) have their pads")
{
    ModuleProcessor p (std::make_unique<DrumsModule>());
    auto& drums = drumsOf (p);
    drums.loadKitFrom (miniKit());
    CHECK (drums.waitForKit (20000));
    p.prepareToPlay (sr, 512);
    CHECK (drums.getNoteOffset() == 36);
    CHECK (hitForNote (37) == (int) Hit::sideStick);
    CHECK (hitForNote (39) == (int) Hit::clap);
    CHECK (hitForNote (54) == (int) Hit::perc && hitForNote (56) == (int) Hit::perc);
    CHECK (pieceOf (Hit::clap) == Piece::clap && pieceOf (Hit::perc) == Piece::perc);
    CHECK (noteName (36) == "C2");
    CHECK (noteName (42) == "F#2");

    auto hits = [&] (Piece piece) { return drums.getEngine().hitCounts[(size_t) piece].load(); };
    auto playNote = [&] (int note) {
        std::vector<float> l (512), r (512);
        play (p, l, r, { { 0, on (note) } });
    };
    auto* notes = p.getState().getParameter (DrumsModule::ids::notes);
    for (int octave = 0; octave < 3; ++octave)
    {
        notes->setValueNotifyingHost (notes->convertTo0to1 ((float) octave));
        const int kickNote = 36 + 12 * octave;
        CHECK (drums.getNoteOffset() == kickNote);
        const int kicks = hits (Piece::kick), snares = hits (Piece::snare), hats = hits (Piece::hihat);
        playNote (kickNote);
        playNote (kickNote + 2);  // D: snare
        playNote (kickNote + 6);  // F#: closed hat
        playNote (kickNote + 8);  // G#: pedal hat
        playNote (kickNote + 10); // A#: open hat
        CHECK (hits (Piece::kick) == kicks + 1);
        CHECK (hits (Piece::snare) == snares + 1);
        CHECK (hits (Piece::hihat) == hats + 3);
        if (octave > 0)
        {
            // The GM kick note plays nothing then (it would be a note below the map).
            const int before = hits (Piece::kick);
            playNote (36);
            CHECK (hits (Piece::kick) == before);
        }
    }
    // The acoustic kit has no clap: 39 plays its side stick, as before the clap had a pad.
    {
        notes->setValueNotifyingHost (notes->convertTo0to1 (0.0f));
        const int rims = hits (Piece::rim);
        playNote (39);
        CHECK (hits (Piece::rim) == rims + 1);
    }
    // An electronic kit has both: 37 the rim, 39 the clap, 56 the perc.
    {
        auto* kitParam = p.getState().getParameter (DrumsModule::ids::kit);
        kitParam->setValueNotifyingHost (kitParam->convertTo0to1 ((float) KitChoice::synthwave));
        drums.applyPendingKitChange();
        CHECK (drums.waitForKit (20000));
        const int rims = hits (Piece::rim), claps = hits (Piece::clap), percs = hits (Piece::perc);
        playNote (37);
        playNote (39);
        playNote (56);
        CHECK (hits (Piece::rim) == rims + 1);
        CHECK (hits (Piece::clap) == claps + 1);
        CHECK (hits (Piece::perc) == percs + 1);
        kitParam->setValueNotifyingHost (kitParam->convertTo0to1 (0.0f));
        drums.applyPendingKitChange();
        notes->setValueNotifyingHost (notes->convertTo0to1 (2.0f));
    }
    // The note map is not part of a preset: loading one keeps it.
    BlockPresets presets (p.getState(), BlockPresetSpec::forModule (p.getModule()), presetRoot());
    CHECK (! presets.getParameterIds().contains (DrumsModule::ids::notes));
    CHECK (presets.getParameterIds().contains (DrumsModule::ids::kit));
    presets.load ("Punk rock");
    CHECK (drums.getNoteOffset() == 60);
}

TEST ("drums: the kit zip unpacks only the pieces the plugin plays; a finished download is kept")
{
    const auto& spec = drsKit();
    // A zip shaped like DRSKit2_1.zip: the mini kit under DRSKit/, plus parts the plugin does not play.
    const auto zip = kitZip (spec);
    CHECK (zip.getParentDirectory() == drumsFolder());
    CHECK (zip.getFileName() == "DRSKit2_1.zip");
    zip.getParentDirectory().createDirectory();
    const auto extra = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("drums-extra", ".xml", false);
    extra.replaceWithText ("<drumkit/>");
    {
        juce::ZipFile::Builder builder;
        for (const auto& entry : juce::RangedDirectoryIterator (miniKit(), true, "*", juce::File::findFiles))
            builder.addFile (entry.getFile(), 0, "DRSKit/" + entry.getFile().getRelativePathFrom (miniKit()).replaceCharacter ('\\', '/'));
        builder.addFile (extra, 0, "DRSKit/DRSKit_full.xml");
        builder.addFile (extra, 0, "DRSKit/Tom1_whisker/Tom1_whisker.xml");
        zip.deleteFile();
        juce::FileOutputStream out (zip);
        CHECK (builder.writeToStream (out, nullptr));
    }
    juce::String error;
    CHECK (unpackKit (spec, zip, drumsFolder(), {}, error));
    INFO (error);
    CHECK (isKitInstalled (spec, kitFolder (spec)));
    CHECK (! kitFolder (spec).getChildFile ("DRSKit_full.xml").exists());
    CHECK (! kitFolder (spec).getChildFile ("Tom1_whisker").exists());
    CHECK (isNeededEntry (spec, "DRSKit/README.md") && ! isNeededEntry (spec, "DRSKit/Midimap_basic.xml"));

    // Not the kit's zip: a clear error.
    juce::String wrong;
    CHECK (! unpackKit (spec, extra, drumsFolder(), {}, wrong));
    CHECK (wrong.isNotEmpty());

    // A .part that is already complete becomes the zip without going online.
    const auto target = drumsFolder().getChildFile ("test.zip");
    target.getSiblingFile ("test.zip.part").replaceWithText ("0123456789");
    CHECK (downloadFile (juce::URL ("https://invalid.invalid/test.zip"), target, 10, {}, error));
    CHECK (target.getSize() == 10 && ! target.getSiblingFile ("test.zip.part").exists());

    target.deleteFile();
    zip.deleteFile();
    extra.deleteFile();
    kitFolder (spec).deleteRecursively();
}

TEST ("drums: editor opens and renders")
{
    const auto shotDir = juce::SystemStats::getEnvironmentVariable ("AMPSTACK_SCREENSHOT", {});
    for (const bool withKit : { false, true })
    {
        ModuleProcessor p (std::make_unique<DrumsModule>());
        if (withKit)
        {
            BlockPresets (p.getState(), BlockPresetSpec::forModule (p.getModule()), presetRoot()).load ("Punk rock");
            drumsOf (p).loadKitFrom (miniKit());
            CHECK (drumsOf (p).waitForKit (20000));
        }
        p.prepareToPlay (sr, 512);
        std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
        CHECK (editor != nullptr);
        CHECK (editor->getWidth() == p.getModule().getEditorSize().x);
        for (int k = 0; k < 20; ++k)
        {
            std::vector<float> l (512), r (512);
            play (p, l, r, k == 0 ? std::vector<std::pair<int, juce::MidiMessage>> { { 0, on (36) }, { 0, on (42) } }
                                  : std::vector<std::pair<int, juce::MidiMessage>> {});
            juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
        }
        auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
        CHECK (image.isValid());
        if (shotDir.isNotEmpty())
        {
            const auto file = juce::File (shotDir).getChildFile (withKit ? "Diesl-Drums.png" : "Diesl-Drums-Download.png");
            file.deleteFile();
            juce::FileOutputStream stream (file);
            juce::PNGImageFormat().writeImageToStream (image, stream);
        }
    }
}

// The real DRSKit, when DIESL_DRUMS_KIT points at its folder (not in the normal runs: it is 2 GB): every hit loads,
// and the presets play a groove at a sane level. With DIESL_DRUMS_DOWNLOAD=1 a missing kit is downloaded next to it
// first (continuing a .part there) and unpacked. DIESL_DRUMS_RENDER=<folder> writes each preset's groove as a WAV.
TEST ("drums: the real DRSKit loads and every preset plays the groove at a sane level (DIESL_DRUMS_KIT)")
{
    const auto folder = juce::SystemStats::getEnvironmentVariable ("DIESL_DRUMS_KIT", {});
    if (folder.isEmpty())
        return;
    const auto& spec = drsKit();
    if (! isKitInstalled (spec, juce::File (folder)) && juce::SystemStats::getEnvironmentVariable ("DIESL_DRUMS_DOWNLOAD", {}) == "1")
    {
        const auto drums = juce::File (folder).getParentDirectory();
        const auto zip = drums.getChildFile (kitZip (spec).getFileName());
        juce::String error;
        int shown = -1;
        InstallCallbacks cb;
        cb.progress = [&shown] (float p) {
            if (juce::roundToInt (p * 10.0f) != shown)
                INFO ("  " << (shown = juce::roundToInt (p * 10.0f)) * 10 << " %");
        };
        const bool downloaded = zip.getSize() == spec.zipBytes || downloadFile (juce::URL (spec.url), zip, spec.zipBytes, cb, error);
        INFO ("download: " << (downloaded ? "done" : error));
        CHECK (downloaded);
        shown = -1;
        CHECK (downloaded && unpackKit (spec, zip, drums, cb, error));
        INFO (error);
    }
    ModuleProcessor p (std::make_unique<DrumsModule>());
    const auto start = juce::Time::getMillisecondCounterHiRes();
    drumsOf (p).loadKitFrom (juce::File (folder));
    CHECK (drumsOf (p).waitForKit (600000));
    const auto* kit = drumsOf (p).getLoadedKit();
    CHECK (kit != nullptr);
    if (kit == nullptr)
        return;
    INFO ("loaded in " << (juce::Time::getMillisecondCounterHiRes() - start) / 1000.0 << " s, " << kit->bytes() / 1000000 << " MB");
    for (int h = 0; h < numHits; ++h)
    {
        INFO (hitName ((Hit) h) << ": " << kit->hits[(size_t) h].samples.size() << " hits");
        CHECK (kit->has ((Hit) h) == ((Hit) h != Hit::clap && (Hit) h != Hit::perc)); // DRSKit has no clap or perc
    }
    BlockPresets presets (p.getState(), BlockPresetSpec::forModule (p.getModule()), presetRoot());
    for (const auto& name : presets.getFactoryNames())
    {
        presets.load (name);
        if (drumsOf (p).getKitChoice() != KitChoice::acoustic)
            continue; // the other kits' presets are levelled in their own tests
        p.reset();
        p.prepareToPlay (sr, 512);
        const int n = (int) sr * 4;
        std::vector<float> l ((size_t) n), r ((size_t) n);
        play (p, l, r, groove());
        const float top = std::max (peak (l, 0, n), peak (r, 0, n));
        INFO (name << ": peak " << db (top) << " dB, RMS " << db (rms (l)) << " dB");
        // Levelled: switching presets does not jump in loudness, and there is headroom.
        CHECK_LT (db (top), -3.0f);
        CHECK_GT (db (rms (l)), -28.0f);
        CHECK_LT (db (rms (l)), -24.0f);
        const auto shotDir = juce::SystemStats::getEnvironmentVariable ("DIESL_DRUMS_RENDER", {});
        if (shotDir.isNotEmpty())
        {
            juce::AudioBuffer<float> audio (2, n);
            audio.copyFrom (0, 0, l.data(), n);
            audio.copyFrom (1, 0, r.data(), n);
            const auto file = juce::File (shotDir).getChildFile ("groove-" + name.replaceCharacter (' ', '-') + ".wav");
            file.deleteFile();
            std::unique_ptr<juce::AudioFormatWriter> writer (juce::WavAudioFormat().createWriterFor (new juce::FileOutputStream (file), sr, 2, 24, {}, 0));
            writer->writeFromAudioSampleBuffer (audio, 0, n);
        }
    }
}

#ifdef DIESL_MODULES_BUILD_DIR
// The built plugin: a host sees an instrument, and it runs without its kit.
TEST ("vst3: Diesl Drums loads as an instrument")
{
    const auto bundle = juce::File (DIESL_MODULES_BUILD_DIR).getChildFile ("DieslDrums_artefacts").getChildFile (DIESL_BUILD_CONFIG)
                            .getChildFile ("VST3").getChildFile ("Diesl Drums.vst3");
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
    for (int b = 0; b < 10; ++b)
    {
        juce::AudioBuffer<float> buffer (std::max (2, plugin->getTotalNumOutputChannels()), 512);
        buffer.clear();
        juce::MidiBuffer midi;
        if (b == 0)
            midi.addEvent (on (36), 0);
        plugin->processBlock (buffer, midi);
        CHECK (finite (buffer.getReadPointer (0), 512));
    }
    plugin->releaseResources();
}
#endif

namespace
{
// A small stand-in for the sample kit downloads: every file the kits play, a short stereo burst each.
juce::File miniSampleKits()
{
    const auto root = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("diesl-mini-samplekits");
    juce::Random rng (80);
    for (const auto* spec : sampleKitSpecs())
    {
        const auto dir = sampleKitFolder (*spec, root);
        if (isSampleKitInstalled (*spec, dir))
            continue;
        for (const auto& name : sampleKitFiles (*spec))
        {
            const auto file = dir.getChildFile (name);
            file.getParentDirectory().createDirectory();
            juce::AudioBuffer<float> b (2, 8820);
            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                const float env = std::exp (-(float) i / 1500.0f);
                b.setSample (0, i, 0.8f * env * (rng.nextFloat() * 2.0f - 1.0f));
                b.setSample (1, i, 0.6f * env * (rng.nextFloat() * 2.0f - 1.0f));
            }
            std::unique_ptr<juce::AudioFormatWriter> w (
                juce::WavAudioFormat().createWriterFor (new juce::FileOutputStream (file), 44100.0, 2, 16, {}, 0));
            w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        }
    }
    return root;
}
} // namespace

TEST ("drums: the sample kits load from the downloads, every hit plays; missing, they stay silent")
{
    // The zip's loops and macOS junk stay out; the kits and the gated snares come in.
    const auto& pop = pop80Kit();
    const auto& hw = hardwareKit();
    CHECK (isNeededSampleEntry (pop, "80s Pop Drums/Drum Kits/Kit A/80PD_KitA-Kick01.wav"));
    CHECK (isNeededSampleEntry (pop, "80s Pop Drums/Gated Snares/80PD_GatedSnare-04.wav"));
    CHECK (! isNeededSampleEntry (pop, "80s Pop Drums/120bpm/80PD_120_Beat01.wav"));
    CHECK (! isNeededSampleEntry (pop, "__MACOSX/80s Pop Drums/Drum Kits/Kit A/._80PD_KitA-Kick01.wav"));
    CHECK (sampleKitFiles (pop).contains ("Gated Snares/80PD_GatedSnare-04.wav"));
    CHECK (isNeededSampleEntry (hw, "Drum Hardware/Hits/Roland TR-8/Tr-8 Kick 01.wav"));
    CHECK (! isNeededSampleEntry (hw, "Drum Hardware/Beats/Roland TR-8/Tr-8 Beat 120bpm.wav"));
    CHECK (sampleKitFiles (hw).contains ("Hits/Jomox Airbase 99/Jomox Kick 02.wav"));
    CHECK (! sampleKitFiles (hw).contains ("Gated Snares/80PD_GatedSnare-04.wav"));
    CHECK (DrumsModule::sampleKitItem (pop).optional);
    CHECK (DrumsModule::sampleKitItem (hw).optional);

    ModuleProcessor p (std::make_unique<DrumsModule>());
    auto& drums = drumsOf (p);
    p.prepareToPlay (sr, 512);
    auto* kitParam = p.getState().getParameter (DrumsModule::ids::kit);
    auto pick = [&] (KitChoice k) {
        kitParam->setValueNotifyingHost (kitParam->convertTo0to1 ((float) k));
        drums.applyPendingKitChange();
    };
    // Not downloaded (the tests' library is empty): missing, silent.
    pick (KitChoice::gated80);
    CHECK (drums.getKitStatus().state == DrumsModule::KitState::missing);
    CHECK (drums.getLoadedKit() == nullptr);

    drums.setSampleKitRoot (miniSampleKits());
    for (int k = 0; k < numKitChoices; ++k)
    {
        const auto choice = (KitChoice) k;
        if (! isSampleKitChoice (choice))
            continue;
        INFO (kitChoiceName (choice));
        pick (choice);
        CHECK (drums.waitForKit (20000));
        const auto* kit = drums.getLoadedKit();
        CHECK (kit != nullptr && kit->name == kitChoiceName (choice));
        if (kit == nullptr)
            continue;
        CHECK_NEAR (kit->sampleRate, 44100.0, 0.1);
        for (int h = 0; h < numHits; ++h)
        {
            CHECK (kit->has ((Hit) h));
            const auto& smp = kit->hits[(size_t) h].samples.front();
            CHECK ((int) smp.data.size() == smp.frames * Sample::stems);
            // A drum: the middle on its close mic, the sides on the overheads; a cymbal: overheads only.
            bool close = false, sides = false, room = false;
            for (int i = 0; i < smp.frames; ++i)
            {
                close = close || smp.data[(size_t) i * Sample::stems] != 0;
                sides = sides || smp.data[(size_t) i * Sample::stems + 1] != 0;
                room = room || smp.data[(size_t) i * Sample::stems + 3] != 0;
            }
            CHECK (close == kit->hits[(size_t) h].hasClose);
            CHECK (sides && room);
        }
        std::vector<float> l ((size_t) sr), r ((size_t) sr);
        play (p, l, r, groove());
        CHECK (finite (l.data(), (int) l.size()));
        CHECK_GT (peak (l, 0, (int) l.size()), 0.01f);
    }
}

TEST ("drums: the sample kit presets play the groove at the acoustic kit's level (with the real downloads in DIESL_SAMPLE_KITS)")
{
    const auto dir = juce::SystemStats::getEnvironmentVariable ("DIESL_SAMPLE_KITS", {});
    if (dir.isEmpty())
        return; // the real files are not in the repo; run it with them (the folder holding "80s Pop Drums") to level the kits
    ModuleProcessor p (std::make_unique<DrumsModule>());
    auto& drums = drumsOf (p);
    drums.setSampleKitRoot (juce::File (dir));
    BlockPresets presets (p.getState(), BlockPresetSpec::forModule (p.getModule()), presetRoot());
    for (const char* name : { "Darksynth", "Midnight", "Gated 80s", "80s pop", "80s machine", "80s roomy", "House", "Deep house", "Techno", "Warehouse" })
    {
        CHECK (presets.load (name));
        drums.applyPendingKitChange();
        CHECK (drums.waitForKit (20000));
        p.reset();
        p.prepareToPlay (sr, 512);
        const int n = (int) sr * 4;
        std::vector<float> l ((size_t) n), r ((size_t) n);
        play (p, l, r, groove());
        const float top = std::max (peak (l, 0, n), peak (r, 0, n));
        INFO (name << ": peak " << db (top) << " dB, RMS " << db (rms (l)) << " dB");
        CHECK_LT (db (top), -3.0f);
        CHECK_GT (db (rms (l)), -28.0f);
        CHECK_LT (db (rms (l)), -24.0f);
    }
}

TEST ("drums: Dust crushes and darkens, 0 leaves the sound untouched")
{
    auto sine = [] (double hz, int n) {
        std::vector<float> v ((size_t) n);
        for (int i = 0; i < n; ++i)
            v[(size_t) i] = 0.3f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * hz * i / sr);
        return v;
    };
    const int n = (int) sr;
    for (const double hz : { 200.0, 12000.0 })
    {
        auto cleanL = sine (hz, n), cleanR = cleanL;
        Dust off;
        off.prepare (sr);
        for (int i = 0; i < n; i += 512)
            off.process (cleanL.data() + i, cleanR.data() + i, std::min (512, n - i), 0.0f);
        CHECK (cleanL == sine (hz, n)); // 0: untouched, bit for bit

        auto l = sine (hz, n), r = l;
        Dust full;
        full.prepare (sr);
        for (int i = 0; i < n; i += 512)
            full.process (l.data() + i, r.data() + i, std::min (512, n - i), 1.0f);
        CHECK (finite (l.data(), n));
        const float before = rms (cleanL.data() + n / 2, n / 2), after = rms (l.data() + n / 2, n / 2);
        INFO (hz << " Hz: " << db (before) << " dB clean, " << db (after) << " dB with full Dust");
        if (hz < 1000.0)
            CHECK_NEAR (db (after), db (before), 3.0); // the body stays
        else
            CHECK_LT (db (after), db (before) - 12.0f); // the highs go
    }
}

TEST ("drums: Swing delays the off-beat 16ths, Humanise only a little; notes start on their own sample")
{
    // 120 BPM: a 16th is 6000 samples. One snare on the off-beat 16th (ppq 0.25) and one on the beat (ppq 1.0).
    auto onsetOf = [] (float swing, double ppq) {
        ModuleProcessor p (std::make_unique<DrumsModule>());
        auto& d = drumsOf (p);
        setParam (p.getState(), DrumsModule::ids::kit, (float) KitChoice::synthwave);
        d.applyPendingKitChange();
        CHECK (d.waitForKit (20000));
        setParam (p.getState(), DrumsModule::ids::swing, swing);
        setParam (p.getState(), ReverbModule::ids::on, 0.0f);
        d.prepare (sr, 8192, 2);
        d.setTempo (120.0);
        d.setPlayPosition (ppq);
        std::vector<float> l (16000), r (16000);
        float* ch[2] { l.data(), r.data() };
        d.handleMidi (juce::MidiMessage::noteOn (10, 38, (juce::uint8) 100));
        float* first[2] { ch[0], ch[1] };
        d.process (first, 2, 8000);
        float* second[2] { ch[0] + 8000, ch[1] + 8000 };
        d.process (second, 2, 8000);
        for (int i = 0; i < (int) l.size(); ++i)
            if (std::abs (l[(size_t) i]) > 1.0e-4f)
                return i;
        return -1;
    };
    const int straight = onsetOf (0.0f, 0.25), swung = onsetOf (1.0f, 0.25), onBeat = onsetOf (1.0f, 1.0), triplet = onsetOf (0.67f, 0.25);
    INFO ("onsets: straight " << straight << ", swung " << swung << ", on the beat " << onBeat << ", 67 % " << triplet);
    CHECK (straight >= 0 && straight < 50);
    CHECK_NEAR (swung - straight, 3000, 50);  // half a 16th
    CHECK_NEAR (onBeat, straight, 50);        // the beat stays put
    CHECK_NEAR (triplet - straight, 2010, 50); // the triplet shuffle

    Groove g;
    for (int i = 0; i < 200; ++i)
    {
        float v = 0.5f;
        const int wait = g.delayFor (-1.0, 120.0, sr, 1.0f, 1.0f, v); // no position: no swing, only humanise
        CHECK (wait >= 0 && wait <= (int) (0.015 * sr) + 1);
        CHECK (v >= 0.5f * 0.85f - 1.0e-4f && v <= 0.5f * 1.15f + 1.0e-4f);
    }
}
