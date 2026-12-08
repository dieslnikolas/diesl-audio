#include "DrumsModule.h"

#include "KitInstall.h"
#include "SampleKits.h"
#include "shared/ui/LookAndFeel.h"
#include "shared/ui/Widgets.h"

#include <map>
#include <mutex>

namespace diesl
{

using namespace drums;

const ModuleInfo DrumsModule::info {
    "Drums", "DRUMS", "Diesl Drums",
    "An acoustic kit, five built-in electronic ones, five 80s machines and a TR-8 and an Airbase (free downloads) on the General MIDI drum map: a pad per piece, overheads and room, a kit bus.",
    ids::on, 0xfff2b134
};

namespace
{
    // Every Diesl Drums in the host plays the same kit: loaded once, freed with the last one.
    std::mutex cacheMutex;
    std::map<juce::String, std::weak_ptr<const Kit>> kitCache;
    // One download at a time in this process; a second plugin waits for the kit to appear.
    std::atomic<bool> downloadRunning { false };

    juce::String formatPan (float v, int)
    {
        const int p = juce::roundToInt (v * 100.0f);
        return p == 0 ? juce::String ("C") : (p < 0 ? "L " : "R ") + juce::String (std::abs (p));
    }
} // namespace

DrumsModule::DrumsModule()
{
    reverb.returnAvailable = false;
}

DrumsModule::~DrumsModule()
{
    cancel = true;
    jobs.removeAllJobs (true, 10000);
}

void DrumsModule::addParameters (juce::AudioProcessorValueTreeState::ParameterLayout& layout) const
{
    using namespace params;
    auto formatSemis = [] (float v, int) { return (v > 0.0f ? "+" : "") + juce::String (v, 1) + " st"; };
    auto formatDecay = [] (float v, int) { return v >= 0.99f ? juce::String ("Natural") : formatPercent (v, 0); };

    addBool (layout, ids::on, "Drums On", true);
    addFloat (layout, ids::master, "Drums Master", Range (-24.0f, 6.0f, 0.1f), 0.0f, formatDb);
    addFloat (layout, ids::overheads, "Drums Overheads", Range (0.0f, 1.5f), 1.0f, formatPercent);
    addFloat (layout, ids::room, "Drums Room", Range (0.0f, 1.5f), 0.7f, formatPercent);
    auto addPad = [&] (int p) {
        const juce::String n (pieceName ((Piece) p));
        addBool (layout, ids::padOn[p], (n + " On").toRawUTF8(), true);
        addFloat (layout, ids::level[p], (n + " Level").toRawUTF8(), Range (-30.0f, 6.0f, 0.1f), 0.0f, formatDb);
        addFloat (layout, ids::pan[p], (n + " Pan").toRawUTF8(), Range (-1.0f, 1.0f, 0.01f), defaultPan[p], formatPan);
        addFloat (layout, ids::tune[p], (n + " Tune").toRawUTF8(), Range (-12.0f, 12.0f, 0.1f), 0.0f, formatSemis);
        addFloat (layout, ids::decay[p], (n + " Decay").toRawUTF8(), Range (0.05f, 1.0f, 0.01f), 1.0f, formatDecay);
    };
    for (int p = 0; p <= (int) Piece::ride; ++p)
        addPad (p);
    eq.addParameters (layout);
    bus.addParameters (layout);
    reverb.addParameters (layout);
    // Added after the first release: at the end, so the older parameters keep their place.
    juce::StringArray kits;
    for (int k = 0; k < numKitChoices; ++k)
        kits.add (kitChoiceName ((KitChoice) k));
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ids::kit, 1 }, "Drums Kit", kits, 0));
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ids::notes, 1 }, "Drums Notes",
                                                              juce::StringArray { "Kick on C2 (36, GM)", "Kick on C3 (48)", "Kick on C4 (60)" }, 0));
    // The clap and perc pads came later still.
    addPad ((int) Piece::clap);
    addPad ((int) Piece::perc);
    // And the lo-fi side (2026-12-09).
    addFloat (layout, ids::dust, "Drums Dust", Range (0.0f, 1.0f), 0.0f, formatPercent);
    addFloat (layout, ids::swing, "Drums Swing", Range (0.0f, 1.0f), 0.0f, formatPercent);
    addFloat (layout, ids::humanize, "Drums Humanize", Range (0.0f, 1.0f), 0.0f, formatPercent);
}

juce::String DrumsModule::help (const juce::String& id)
{
    if (id == ids::master)
        return "Level of the whole kit, before the kit bus.";
    if (id == ids::overheads)
        return "How much of each drum comes through the overhead mics: the kit's width and its cymbal air. The cymbals "
               "have no mics of their own, so they stay as they are.";
    if (id == ids::room)
        return "The room mics further back: more makes the kit bigger and further away, less makes it dry and close.";
    if (id == ids::kit)
        return "Which kit plays: the acoustic DRSKit (a download, in the Sound kit) or one of the electronic kits the plugin "
               "makes itself: House (909-style), Synthwave (80s, gated snare, Simmons toms), Ambient earthy and Ambient space, Lo-fi (dusty and "
               "crushed); or real drum machines from free downloads in the Sound kit: the 80s Pop Drums kits A-D and 80s gated (58 MB), "
               "House TR-8 and Techno Airbase (252 MB).";
    if (id == ids::dust)
        return "Lo-fi on one knob: a lower sample rate and bit depth, soft tape saturation, a closing low-pass, vinyl crackle "
               "and hiss. A little is a dusty sample, all of it an old record. 0 is clean.";
    if (id == ids::swing)
        return "Moves the off-beat 16ths later, for a shuffled, laid-back groove from straight MIDI: about 30 % is a light "
               "swing, 67 % the triplet shuffle, 100 % the hardest. Needs the song's position (it works while the DAW plays).";
    if (id == ids::humanize)
        return "Plays every note a little late (up to 15 ms) and a little softer or harder (up to 15 %), at random, so a "
               "programmed pattern sounds played.";
    if (id == ids::notes)
        return "Where the drum map starts. GM puts the kick on 36 (C2 in Reaper), snare 38 (D), hi-hats 42 / 44 / 46 (F#, G#, A#); "
               "an octave up moves the whole map, for a keyboard or a groove that starts the kick on C3 or C4.";
    for (int p = 0; p < numPieces; ++p)
    {
        if (id == ids::padOn[p])
            return "Turns this piece off: its notes play nothing.";
        if (id == ids::level[p])
            return "Level of this piece in the kit.";
        if (id == ids::pan[p])
            return "Where its close mic sits left to right (as the drummer sees the kit); its overheads and room follow a little.";
        if (id == ids::tune[p])
            return "Tunes the drum up or down, in semitones (it also gets shorter or longer).";
        if (id == ids::decay[p])
            return "Shortens the ring: Natural plays the whole recorded hit, lower fades it out sooner (a dampened tom, a tight kick).";
    }
    return {};
}

juce::String DrumsModule::getHelp (const juce::String& id) const
{
    if (id.startsWith ("eq_"))
        return EqModule::help (id);
    if (id.startsWith ("dbus_"))
        return DrumBusModule::help (id);
    if (id.startsWith ("rev_"))
        return ReverbModule::help (id);
    return help (id);
}

juce::StringArray DrumsModule::getPresetParameterIds() const
{
    static const juce::StringArray all = [this] {
        auto names = parameterIdsOf (*this);
        names.removeString (ids::on);
        names.removeString (ids::notes); // how the MIDI is laid out, not how the kit sounds
        return names;
    }();
    return all;
}

void DrumsModule::attach (juce::AudioProcessorValueTreeState& s)
{
    state = &s;
    enable = param (s, ids::on);
    kitParam = param (s, ids::kit);
    notesParam = param (s, ids::notes);
    s.addParameterListener (ids::kit, this);
    master = param (s, ids::master);
    overheads = param (s, ids::overheads);
    room = param (s, ids::room);
    dustParam = param (s, ids::dust);
    swingParam = param (s, ids::swing);
    humanizeParam = param (s, ids::humanize);
    for (int p = 0; p < numPieces; ++p)
        pads[p] = { param (s, ids::padOn[p]), param (s, ids::level[p]), param (s, ids::pan[p]), param (s, ids::tune[p]), param (s, ids::decay[p]) };
    eq.attach (s);
    bus.attach (s);
    reverb.attach (s);

    // A fresh plugin starts as the natural kit: the kit bus off, the EQ's cuts wide open (its defaults are a guitar's).
    for (const auto& [id, value] : std::initializer_list<std::pair<const char*, float>> {
             { EqModule::ids::on, 0.0f }, { EqModule::ids::lowCut, 20.0f }, { EqModule::ids::highCut, 20000.0f },
             { DrumBusModule::ids::on, 0.0f }, { ReverbModule::ids::on, 0.0f } })
        if (auto* p = s.getParameter (id))
            p->setValueNotifyingHost (p->convertTo0to1 (value));

    loadKit();
}

MixSettings DrumsModule::readSettings() const
{
    MixSettings m;
    for (int p = 0; p < numPieces; ++p)
    {
        auto& pad = m.pads[(size_t) p];
        pad.on = val (pads[p].on) > 0.5f;
        pad.gain = juce::Decibels::decibelsToGain (val (pads[p].level), -29.9f);
        pad.pan = val (pads[p].pan);
        pad.tune = val (pads[p].tune);
        pad.decay = val (pads[p].decay);
    }
    m.overheads = val (overheads);
    m.room = val (room);
    m.master = juce::Decibels::decibelsToGain (val (master) + kitTrimDb);
    return m;
}

void DrumsModule::prepare (double sampleRate, int maxBlock, int numChannels)
{
    engine.prepare (sampleRate);
    rate = sampleRate;
    dust.prepare (sampleRate);
    groove.clear();
    scratch.assign ((size_t) maxBlock, 0.0f);
    eq.prepare (sampleRate, maxBlock, 2);
    bus.prepare (sampleRate, maxBlock, 2);
    reverb.prepare (sampleRate, maxBlock, 2);
    juce::ignoreUnused (numChannels);
}

void DrumsModule::reset()
{
    engine.reset();
    dust.reset();
    groove.clear();
    eq.reset();
    bus.reset();
    reverb.reset();
}

void DrumsModule::handleMidi (const juce::MidiMessage& m)
{
    if (! m.isNoteOn())
        return;
    // Swing and Humanise: the note may wait (in samples from the next process() call, which starts where it sits).
    float velocity = m.getFloatVelocity();
    const double ppq = blockPpq >= 0.0 ? blockPpq + samplesIntoBlock / rate * tempo / 60.0 : -1.0;
    const int wait = groove.delayFor (ppq, tempo, rate, val (swingParam), val (humanizeParam), velocity);
    const int note = m.getNoteNumber() - (getNoteOffset() - 36);
    if (wait > 0)
    {
        groove.push (note, velocity, wait);
        return;
    }
    const juce::SpinLock::ScopedTryLockType lock (kitLock);
    if (! lock.isLocked())
        return; // the kit is being swapped right now
    engine.setKit (kit.get(), kitGeneration);
    playNote (note, velocity, readSettings());
}

void DrumsModule::playNote (int note, float velocity, const MixSettings& settings)
{
    engine.noteOn (note, velocity, settings);
}

void DrumsModule::process (float* const* channels, int numChannels, int n)
{
    jassert (n <= (int) scratch.size());
    float* left = channels[0];
    float* right = numChannels > 1 ? channels[1] : scratch.data();
    juce::FloatVectorOperations::clear (left, n);
    juce::FloatVectorOperations::clear (right, n);
    {
        const juce::SpinLock::ScopedTryLockType lock (kitLock);
        if (lock.isLocked())
        {
            const auto settings = readSettings();
            engine.setKit (kit.get(), kitGeneration);
            for (int p = 0; p < numPieces; ++p)
                if (const float v = padTriggers[(size_t) p].exchange (0.0f); v > 0.0f)
                    engine.noteOn (noteForPiece ((Piece) p), v, settings);
            // The notes Swing and Humanise held back start on their own sample.
            int done = 0;
            while (done < n)
            {
                const int due = std::max (done, groove.nextDue (n));
                if (due > done)
                    engine.render (left + done, right + done, due - done, settings);
                done = due;
                if (done < n)
                    groove.fire (done, [&] (int note, float velocity) { playNote (note, velocity, settings); });
            }
        }
    }
    groove.advance (n);
    samplesIntoBlock += n;

    dust.process (left, right, n, val (dustParam));
    float* stereo[2] { left, right };
    for (EffectModule* fx : { (EffectModule*) &eq, (EffectModule*) &bus, (EffectModule*) &reverb })
        if (fx->isOn())
            fx->process (stereo, 2, n);
        else
            fx->processBypassed();
    if (numChannels == 1)
    {
        juce::FloatVectorOperations::add (left, right, n);
        juce::FloatVectorOperations::multiply (left, 0.5f, n);
    }
}

size_t DrumsModule::getMemoryEstimate (double rate) const
{
    const auto* k = getLoadedKit();
    return (k != nullptr ? k->bytes() : 0) + reverb.getMemoryEstimate (rate);
}

void DrumsModule::triggerPad (Piece p, float velocity)
{
    padTriggers[(size_t) p].store (juce::jlimit (0.01f, 1.0f, velocity));
}

// --- The kit -------------------------------------------------------------------------------------

DrumsModule::KitStatus DrumsModule::getKitStatus() const
{
    const juce::ScopedLock lock (statusLock);
    return status;
}

void DrumsModule::setStatus (KitState state, float progress, const juce::String& message)
{
    const juce::ScopedLock lock (statusLock);
    status = { state, progress, message };
}

const Kit* DrumsModule::getLoadedKit() const
{
    return loadedKit.load();
}

bool DrumsModule::waitForKit (int timeoutMs) const
{
    const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) timeoutMs;
    while (juce::Time::getMillisecondCounter() < end)
    {
        const auto s = getKitStatus().state;
        if (s == KitState::ready)
            return true;
        if (s == KitState::failed || s == KitState::missing)
            return false;
        juce::Thread::sleep (5);
    }
    return false;
}

KitChoice DrumsModule::getKitChoice() const
{
    return kitParam != nullptr ? (KitChoice) juce::jlimit (0, numKitChoices - 1, juce::roundToInt (kitParam->load())) : KitChoice::acoustic;
}

int DrumsModule::getNoteOffset() const
{
    return 36 + 12 * (notesParam != nullptr ? juce::jlimit (0, 2, juce::roundToInt (notesParam->load())) : 0);
}

void DrumsModule::handleAsyncUpdate()
{
    if ((int) getKitChoice() != shownChoice)
        loadKit();
}

void DrumsModule::loadKit()
{
    const auto choice = getKitChoice();
    if (choice == KitChoice::acoustic)
        return loadKitFrom (acousticFolder != juce::File() ? acousticFolder : kitFolder (drsKit()));
    shownChoice = (int) choice;
    if (isSampleKitChoice (choice))
    {
        const auto folder = sampleKitFolder (specFor (choice), sampleRoot);
        if (! isSampleKitInstalled (specFor (choice), folder))
        {
            setStatus (KitState::missing, 0.0f);
            swapIn (nullptr);
            return;
        }
        cancel = false;
        setStatus (KitState::loading, 0.0f);
        jobs.addJob ([this, choice, folder] { runLoadSamples (choice, folder); });
        return;
    }
    cancel = false;
    setStatus (KitState::loading, 0.0f);
    jobs.addJob ([this, choice] { runMake (choice); });
}

void DrumsModule::loadKitFrom (const juce::File& folder)
{
    acousticFolder = folder;
    shownChoice = (int) KitChoice::acoustic;
    if (! isKitInstalled (drsKit(), folder))
    {
        setStatus (KitState::missing, 0.0f);
        swapIn (nullptr); // silent until the kit is there, not the electronic kit picked before
        return;
    }
    cancel = false;
    setStatus (KitState::loading, 0.0f);
    jobs.addJob ([this, folder] { runLoad (folder); });
}

void DrumsModule::swapIn (std::shared_ptr<const Kit> loaded)
{
    {
        const juce::SpinLock::ScopedLockType lock (kitLock);
        std::swap (kit, loaded);
        loadedKit = kit.get();
        ++kitGeneration;
    }
    loaded.reset(); // the old kit goes here, not on the audio thread
}

void DrumsModule::runLoad (const juce::File& folder)
{
    std::shared_ptr<const Kit> loaded;
    juce::String error;
    {
        // Under the cache lock, so two plugins opening together load it once.
        const std::scoped_lock lock (cacheMutex);
        const auto key = folder.getFullPathName();
        loaded = kitCache[key].lock();
        if (loaded == nullptr)
        {
            LoadOptions options;
            options.shouldStop = [this] { return cancel.load(); };
            options.progress = [this] (float p) { setStatus (KitState::loading, p); };
            loaded = loadDrumGizmoKit (drsKit(), folder, options, error);
            if (loaded != nullptr)
                kitCache[key] = loaded;
        }
    }
    if (loaded == nullptr)
    {
        setStatus (KitState::failed, 0.0f, error);
        return;
    }
    if (shownChoice != (int) KitChoice::acoustic)
        return; // another kit was picked meanwhile
    swapIn (std::move (loaded));
    setStatus (KitState::ready, 1.0f, juce::File::descriptionOfSizeInBytes ((juce::int64) getLoadedKit()->bytes()) + " in memory");
}

void DrumsModule::setSampleKitRoot (const juce::File& root)
{
    sampleRoot = root;
    if (isSampleKitChoice (getKitChoice()))
        loadKit();
}

void DrumsModule::runLoadSamples (KitChoice choice, const juce::File& folder)
{
    std::shared_ptr<const Kit> loaded;
    juce::String error;
    {
        const std::scoped_lock lock (cacheMutex);
        const auto key = juce::String ("samples:") + kitChoiceName (choice) + "|" + folder.getFullPathName();
        loaded = kitCache[key].lock();
        if (loaded == nullptr)
        {
            loaded = loadSampleKit (choice, folder, [this] { return cancel.load(); }, error);
            if (loaded != nullptr)
                kitCache[key] = loaded;
        }
    }
    if (loaded == nullptr)
    {
        setStatus (KitState::failed, 0.0f, error);
        return;
    }
    if (shownChoice != (int) choice)
        return;
    swapIn (std::move (loaded));
    setStatus (KitState::ready, 1.0f, juce::File::descriptionOfSizeInBytes ((juce::int64) getLoadedKit()->bytes()) + " in memory");
}

KitItem DrumsModule::sampleKitItem (const SampleKitSpec& spec)
{
    KitItem item;
    item.id = spec.id;
    item.type = KitItem::Type::archive;
    item.folder = spec.folder;
    item.title = spec.title;
    item.usedFor = spec.usedFor;
    item.url = spec.url;
    item.credit = spec.credit;
    item.keywords = &spec == &pop80Kit() ? juce::StringArray { "80PD_" } : juce::StringArray { "Tr-8 ", "Jomox " };
    item.bytes = spec.zipBytes;
    item.optional = true;
    item.install = [&spec] (const kit::Progress& p, juce::String& error) { return installSampleKit (spec, p.shouldStop, p.progress, error); };
    item.isInstalled = [&spec] { return isSampleKitInstalled (spec, sampleKitFolder (spec)); };
    return item;
}

void DrumsModule::runMake (KitChoice choice)
{
    std::shared_ptr<const Kit> made;
    {
        const std::scoped_lock lock (cacheMutex);
        const auto key = juce::String ("synth:") + kitChoiceName (choice);
        made = kitCache[key].lock();
        if (made == nullptr)
        {
            made = makeSynthKit (choice, 48000.0, [this] { return cancel.load(); });
            if (made != nullptr)
                kitCache[key] = made;
        }
    }
    if (made == nullptr || shownChoice != (int) choice)
        return;
    swapIn (std::move (made));
    setStatus (KitState::ready, 1.0f, juce::File::descriptionOfSizeInBytes ((juce::int64) getLoadedKit()->bytes()) + " in memory");
}

KitItem DrumsModule::acousticKitItem()
{
    const auto& spec = drsKit();
    KitItem item;
    item.id = spec.id;
    item.type = KitItem::Type::archive;
    item.folder = spec.folder;
    item.title = spec.title;
    item.usedFor = "the Acoustic kit: Paiste cymbals, 13 mics (a 2.6 GB zip, about 1.8 GB on disk)";
    item.url = spec.url;
    item.credit = spec.credit;
    item.keywords = { "drskit" };
    item.bytes = spec.zipBytes;
    item.install = [] (const kit::Progress& p, juce::String& error) { return installAcousticKit (p.shouldStop, p.progress, error); };
    item.isInstalled = [] { return isKitInstalled (drsKit(), kitFolder (drsKit())); };
    return item;
}

void DrumsModule::kitChanged()
{
    const auto s = getKitStatus().state;
    if ((getKitChoice() == KitChoice::acoustic || isSampleKitChoice (getKitChoice())) && (s == KitState::missing || s == KitState::failed))
        loadKit();
}

bool DrumsModule::installAcousticKit (const std::function<bool()>& shouldStop, const std::function<void (float)>& progress, juce::String& error)
{
    if (downloadRunning.exchange (true))
    {
        error = "Another Diesl Drums is downloading the kit; it loads here once it is there";
        return false;
    }
    const auto& spec = drsKit();
    const auto zip = kitZip (spec);
    InstallCallbacks cb;
    cb.shouldStop = shouldStop;
    bool ok = true;
    // Download is most of the work, unpacking the last 15 %.
    if (! zip.existsAsFile() || zip.getSize() != spec.zipBytes)
    {
        cb.progress = [&progress] (float p) { if (progress) progress (0.85f * p); };
        ok = downloadFile (juce::URL (spec.url), zip, spec.zipBytes, cb, error);
    }
    if (ok)
    {
        cb.progress = [&progress] (float p) { if (progress) progress (0.85f + 0.15f * p); };
        ok = unpackKit (spec, zip, kitFolder (spec).getParentDirectory(), cb, error);
        if (ok)
            zip.deleteFile();
    }
    downloadRunning = false;
    return ok;
}

// --- Factory presets -------------------------------------------------------------------------------

std::vector<FactoryBlockPreset> DrumsModule::factoryPresets()
{
    using E = EqModule::ids;
    using B = DrumBusModule::ids;
    using R = ReverbModule::ids;
    // What every preset starts from, as a fresh plugin: the kit bus off and the EQ's cuts open.
    auto preset = [] (const char* name, const char* source, const char* hint, std::vector<std::pair<const char*, float>> values) {
        std::vector<std::pair<const char*, float>> all { { ids::kit, 0 }, { E::on, 0 }, { E::lowCut, 20 }, { E::highCut, 20000 }, { B::on, 0 }, { R::on, 0 } };
        for (const auto& [id, v] : values)
        {
            auto it = std::find_if (all.begin(), all.end(), [id] (const auto& e) { return juce::String (e.first) == id; });
            if (it != all.end())
                it->second = v;
            else
                all.push_back ({ id, v });
        }
        return FactoryBlockPreset { name, std::move (all), source, hint };
    };
    using P = Piece;
    auto pad = [] (const char* const (&table)[numPieces], P p) { return table[(int) p]; };
    return {
        preset ("Natural", "Basic", "the kit as it was recorded, nothing on the bus", {}),
        preset ("Dry and tight", "Basic", "close mics up front, short toms, little room",
                { { ids::overheads, 0.6f }, { ids::room, 0.15f }, { pad (ids::decay, P::kick), 0.45f }, { pad (ids::decay, P::tom1), 0.55f },
                  { pad (ids::decay, P::tom2), 0.55f }, { pad (ids::decay, P::tom3), 0.55f }, { ids::master, 0.6f } }),
        preset ("Punk rock", "Punk", "loud and bright, a smashed bus, hats back",
                { { ids::room, 0.9f }, { pad (ids::level, P::kick), 1.5f }, { pad (ids::level, P::snare), 1.0f },
                  { pad (ids::level, P::hihat), -3.0f }, { pad (ids::decay, P::kick), 0.6f },
                  { E::on, 1 }, { E::lowCut, 30 }, { E::low, 2.0f }, { E::mid1, -2.0f }, { E::mid1Freq, 400 }, { E::high, 2.5f },
                  { B::on, 1 }, { B::punch, 0.5f }, { B::smash, 0.6f }, { B::mix, 0.35f }, { B::drive, 4.0f }, { ids::master, -2.4f } }),
        preset ("Punk room", "Punk", "the whole room crushed: garage, early punk",
                { { ids::overheads, 1.1f }, { ids::room, 1.4f }, { pad (ids::level, P::hihat), -2.0f },
                  { B::on, 1 }, { B::punch, 0.7f }, { B::smash, 0.8f }, { B::mix, 0.5f }, { B::warmth, 0.5f }, { B::drive, 6.0f },
                  { ids::master, -0.4f } }),
        preset ("Indie", "Indie", "warm and roomy, a little tape, soft toms",
                { { ids::overheads, 0.9f }, { ids::room, 1.1f }, { pad (ids::decay, P::tom1), 0.7f }, { pad (ids::decay, P::tom2), 0.7f },
                  { pad (ids::decay, P::tom3), 0.7f }, { pad (ids::level, P::hihat), -2.0f },
                  { E::on, 1 }, { E::lowCut, 30 }, { E::high, -1.5f }, { E::highCut, 14000 },
                  { B::on, 1 }, { B::punch, 0.25f }, { B::warmth, 0.6f }, { B::drive, 3.0f }, { B::mix, 0.25f },
                  { R::on, 1 }, { R::size, 0.3f }, { R::decay, 0.9f }, { R::mix, 0.1f }, { ids::master, -1.1f } }),
        preset ("Indie dry", "Indie", "a small dead room: close and dark, the 70s",
                { { ids::overheads, 0.7f }, { ids::room, 0.3f }, { pad (ids::decay, P::snare), 0.5f }, { pad (ids::decay, P::kick), 0.4f },
                  { pad (ids::decay, P::tom1), 0.45f }, { pad (ids::decay, P::tom2), 0.45f }, { pad (ids::decay, P::tom3), 0.45f },
                  { pad (ids::tune, P::snare), -1.0f }, { E::on, 1 }, { E::lowCut, 30 }, { E::high, -3.0f }, { E::highCut, 11000 },
                  { B::on, 1 }, { B::warmth, 0.5f }, { B::drive, 2.0f }, { B::mix, 0.2f }, { ids::master, -0.6f } }),
        preset ("Ballad", "Ballad", "soft and wide, a long plate on the snare and toms",
                { { ids::overheads, 1.1f }, { ids::room, 0.8f }, { pad (ids::level, P::hihat), -3.0f }, { pad (ids::level, P::ride), -2.0f },
                  { E::on, 1 }, { E::lowCut, 30 }, { E::mid1, -1.5f }, { E::mid1Freq, 350 }, { E::high, 1.0f },
                  { R::on, 1 }, { R::size, 0.6f }, { R::decay, 2.4f }, { R::predelay, 25 }, { R::mix, 0.22f }, { ids::master, 2.1f } }),
        preset ("Ballad brushes feel", "Ballad", "quiet and far: room up, tuned down, no bus",
                { { ids::overheads, 1.2f }, { ids::room, 1.2f }, { pad (ids::level, P::kick), -3.0f }, { pad (ids::tune, P::snare), -2.0f },
                  { pad (ids::tune, P::tom1), -1.0f }, { pad (ids::tune, P::tom2), -1.0f }, { pad (ids::tune, P::tom3), -1.0f },
                  { R::on, 1 }, { R::size, 0.5f }, { R::decay, 1.8f }, { R::mix, 0.15f }, { ids::master, 1.1f } }),
        // The drum machine kits (Drum Hardware, a free download): a real Roland TR-8 and a Jomox Airbase 99.
        preset ("House", "House", "a Roland TR-8: deep kick, 909 clap, crisp hats, a little glue (hardware download)",
                { { ids::kit, (float) KitChoice::tr8 }, { ids::room, 0.5f }, { pad (ids::level, P::hihat), -2.0f },
                  { B::on, 1 }, { B::punch, 0.4f }, { B::smash, 0.2f }, { B::mix, 0.25f }, { B::warmth, 0.2f }, { ids::master, 0.0f } }),
        preset ("Deep house", "House", "the TR-8 warmer and darker: soft hats, a short room on the clap (hardware download)",
                { { ids::kit, (float) KitChoice::tr8 }, { ids::overheads, 0.8f }, { ids::room, 0.8f },
                  { pad (ids::level, P::hihat), -5.0f }, { pad (ids::tune, P::hihat), -2.0f }, { pad (ids::tune, P::kick), -1.0f },
                  { E::on, 1 }, { E::lowCut, 25 }, { E::high, -3.0f }, { E::highCut, 12000 },
                  { B::on, 1 }, { B::punch, 0.3f }, { B::warmth, 0.5f }, { B::mix, 0.3f },
                  { R::on, 1 }, { R::size, 0.3f }, { R::decay, 0.8f }, { R::mix, 0.08f }, { ids::master, 0.0f } }),
        preset ("Techno", "Techno", "a Jomox Airbase 99: hard kick, snappy snare, driven bus, a dark room (hardware download)",
                { { ids::kit, (float) KitChoice::airbase }, { ids::room, 0.7f }, { pad (ids::level, P::hihat), -3.0f },
                  { E::on, 1 }, { E::lowCut, 25 }, { E::mid1, -2.0f }, { E::mid1Freq, 450 }, { E::high, 1.0f },
                  { B::on, 1 }, { B::punch, 0.6f }, { B::smash, 0.5f }, { B::mix, 0.4f }, { B::drive, 5.0f },
                  { R::on, 1 }, { R::size, 0.5f }, { R::decay, 1.4f }, { R::mix, 0.08f }, { ids::master, -3.0f } }),
        preset ("Warehouse", "Techno", "the Airbase in a big concrete hall: long room, wide hats, rumble (hardware download)",
                { { ids::kit, (float) KitChoice::airbase }, { ids::room, 1.4f }, { ids::overheads, 1.2f }, { pad (ids::level, P::hihat), -4.0f },
                  { E::on, 1 }, { E::lowCut, 25 }, { E::high, -1.0f },
                  { B::on, 1 }, { B::punch, 0.5f }, { B::smash, 0.4f }, { B::mix, 0.35f }, { B::warmth, 0.4f },
                  { R::on, 1 }, { R::size, 0.85f }, { R::decay, 3.2f }, { R::predelay, 20 }, { R::mix, 0.14f }, { ids::master, -4.5f } }),
        // The electronic kits made by the plugin (nothing to download).
        preset ("Synthwave", "Synthwave", "an 80s machine: the snare in its big gated room, Simmons toms",
                { { ids::kit, (float) KitChoice::synthwave }, { ids::room, 0.9f }, { pad (ids::level, P::hihat), -3.0f },
                  { B::on, 1 }, { B::punch, 0.35f }, { B::smash, 0.3f }, { B::mix, 0.3f }, { ids::master, 0.0f } }),
        preset ("Outrun", "Synthwave", "bigger and wetter: more gated room, a long plate, bright",
                { { ids::kit, (float) KitChoice::synthwave }, { ids::room, 1.3f }, { ids::overheads, 1.2f },
                  { pad (ids::level, P::hihat), -4.0f }, { E::on, 1 }, { E::lowCut, 30 }, { E::high, 2.0f },
                  { B::on, 1 }, { B::punch, 0.5f }, { B::smash, 0.4f }, { B::mix, 0.35f },
                  { R::on, 1 }, { R::size, 0.7f }, { R::decay, 2.6f }, { R::predelay, 30 }, { R::mix, 0.15f }, { ids::master, 0.0f } }),
        // The 80s Pop Drums kits (a free download): real 80s machines and gated snares.
        preset ("Darksynth", "Synthwave", "hard and crushed, the big gated snare: for dark, violent 80s action tracks (80s download)",
                { { ids::kit, (float) KitChoice::gated80 }, { ids::room, 0.6f }, { pad (ids::level, P::hihat), -2.0f },
                  { E::on, 1 }, { E::lowCut, 30 }, { E::high, 1.5f },
                  { B::on, 1 }, { B::punch, 0.8f }, { B::smash, 0.6f }, { B::mix, 0.45f }, { ids::master, -2.5f } }),
        preset ("Midnight", "Synthwave", "warm and nostalgic: an 80s machine in a long plate, for sunset songs (80s download)",
                { { ids::kit, (float) KitChoice::pop80a }, { ids::room, 1.0f }, { pad (ids::level, P::hihat), -5.0f },
                  { E::on, 1 }, { E::lowCut, 30 }, { E::high, -1.0f },
                  { B::on, 1 }, { B::punch, 0.25f }, { B::smash, 0.2f }, { B::mix, 0.25f },
                  { R::on, 1 }, { R::size, 0.75f }, { R::decay, 3.0f }, { R::predelay, 40 }, { R::mix, 0.18f }, { ids::master, 2.0f } }),
        preset ("Gated 80s", "Synthwave", "the power-ballad snare in its gated room, tom drops, a bright crash (80s download)",
                { { ids::kit, (float) KitChoice::gated80 }, { ids::room, 1.0f }, { ids::overheads, 1.1f }, { pad (ids::level, P::hihat), -3.0f },
                  { E::on, 1 }, { E::lowCut, 30 }, { E::high, 1.5f },
                  { B::on, 1 }, { B::punch, 0.4f }, { B::smash, 0.3f }, { B::mix, 0.3f }, { ids::master, 0.0f } }),
        preset ("80s pop", "Synthwave", "the full 80s machine, crash and ride: synth-pop and new wave (80s download)",
                { { ids::kit, (float) KitChoice::pop80d }, { ids::room, 0.8f }, { pad (ids::level, P::hihat), -3.0f },
                  { B::on, 1 }, { B::punch, 0.35f }, { B::smash, 0.25f }, { B::mix, 0.25f }, { ids::master, 0.0f } }),
        preset ("80s machine", "Synthwave", "a snappy, dry drum machine: sequenced synthwave and electro (80s download)",
                { { ids::kit, (float) KitChoice::pop80b }, { ids::room, 0.5f }, { pad (ids::level, P::hihat), -2.0f },
                  { E::on, 1 }, { E::lowCut, 30 }, { E::high, 1.0f },
                  { B::on, 1 }, { B::punch, 0.5f }, { B::smash, 0.3f }, { B::mix, 0.3f }, { ids::master, 0.0f } }),
        preset ("80s roomy", "Synthwave", "kit C, bright and big, two crashes: anthems and chases (80s download)",
                { { ids::kit, (float) KitChoice::pop80c }, { ids::room, 1.2f }, { ids::overheads, 1.1f }, { pad (ids::level, P::hihat), -3.0f },
                  { B::on, 1 }, { B::punch, 0.4f }, { B::smash, 0.3f }, { B::mix, 0.3f },
                  { R::on, 1 }, { R::size, 0.6f }, { R::decay, 2.0f }, { R::mix, 0.12f }, { ids::master, 0.0f } }),
        preset ("Lo-fi", "Lo-fi", "dusty and crushed, a small dark room: for chill beats and bedroom songs",
                { { ids::kit, (float) KitChoice::lofi }, { ids::room, 0.8f }, { pad (ids::level, P::hihat), -4.0f },
                  { E::on, 1 }, { E::lowCut, 40 }, { E::highCut, 9000 },
                  { B::on, 1 }, { B::punch, 0.3f }, { B::smash, 0.4f }, { B::mix, 0.3f }, { ids::master, 0.0f } }),
        preset ("Dusty tape", "Lo-fi", "darker and squashed, the hats far back: an old cassette of a drum break",
                { { ids::kit, (float) KitChoice::lofi }, { ids::room, 1.1f }, { ids::overheads, 0.7f },
                  { pad (ids::level, P::hihat), -7.0f }, { pad (ids::tune, P::snare), -1.0f },
                  { E::on, 1 }, { E::lowCut, 50 }, { E::high, -3.0f }, { E::highCut, 6500 },
                  { B::on, 1 }, { B::punch, 0.2f }, { B::smash, 0.6f }, { B::mix, 0.4f }, { ids::master, 0.0f } }),
        preset ("Dusty boom bap", "Lo-fi", "the lo-fi kit through Dust, a lazy swing, played by hand: boom bap and chill beats",
                { { ids::kit, (float) KitChoice::lofi }, { ids::room, 0.7f }, { pad (ids::level, P::hihat), -4.0f }, { pad (ids::level, P::kick), 1.0f },
                  { ids::dust, 0.55f }, { ids::swing, 0.55f }, { ids::humanize, 0.35f },
                  { E::on, 1 }, { E::lowCut, 40 }, { E::low, 2.0f },
                  { B::on, 1 }, { B::punch, 0.4f }, { B::smash, 0.5f }, { B::mix, 0.35f }, { B::warmth, 0.5f }, { ids::master, -5.3f } }),
        preset ("Bedroom tape", "Lo-fi", "the real acoustic kit on a worn tape: dusty, dark, a light shuffle (acoustic download)",
                { { ids::overheads, 0.8f }, { ids::room, 0.6f }, { pad (ids::level, P::hihat), -3.0f },
                  { ids::dust, 0.45f }, { ids::swing, 0.3f }, { ids::humanize, 0.25f },
                  { E::on, 1 }, { E::lowCut, 50 }, { E::high, -2.0f }, { E::highCut, 9000 },
                  { B::on, 1 }, { B::punch, 0.25f }, { B::smash, 0.4f }, { B::mix, 0.3f }, { B::warmth, 0.7f }, { ids::master, 0.0f } }),
        preset ("Ambient", "Ambient", "soft and deep, a long dark room: for slow, airy songs",
                { { ids::kit, (float) KitChoice::ambient }, { ids::room, 1.0f }, { pad (ids::level, P::hihat), -2.0f },
                  { R::on, 1 }, { R::size, 0.8f }, { R::decay, 4.0f }, { R::predelay, 20 }, { R::mix, 0.25f },
                  { R::tone, 3500 }, { ids::master, 0.0f } }),
        preset ("Low roar", "Ambient", "far away and wide: a low kick, hushed hats, cymbals swelling into a huge space",
                { { ids::kit, (float) KitChoice::ambient }, { ids::overheads, 1.3f }, { ids::room, 1.4f },
                  { pad (ids::tune, P::kick), -2.0f }, { pad (ids::level, P::hihat), -6.0f }, { pad (ids::level, P::snare), -2.0f },
                  { pad (ids::tune, P::snare), -2.0f }, { E::on, 1 }, { E::lowCut, 30 }, { E::high, -4.0f }, { E::highCut, 9000 },
                  { R::on, 1 }, { R::size, 1.0f }, { R::decay, 7.0f }, { R::predelay, 40 }, { R::mix, 0.35f },
                  { R::tone, 3000 }, { ids::master, 0.0f } }),
        preset ("Universe", "Ambient", "the ambient kit far out: every hit floats in a huge, bright space",
                { { ids::kit, (float) KitChoice::ambientSpace }, { ids::overheads, 1.2f }, { ids::room, 1.2f },
                  { pad (ids::level, P::hihat), -4.0f }, { E::on, 1 }, { E::lowCut, 30 }, { E::high, 2.0f },
                  { R::on, 1 }, { R::size, 1.0f }, { R::decay, 8.0f }, { R::predelay, 60 }, { R::mix, 0.3f }, { ids::master, -2.0f } }),
        preset ("Deep space", "Ambient", "slow and huge: tuned down, the kick a distant boom, shakers like stars",
                { { ids::kit, (float) KitChoice::ambientSpace }, { ids::overheads, 1.3f }, { ids::room, 1.5f },
                  { pad (ids::tune, P::kick), -3.0f }, { pad (ids::tune, P::snare), -3.0f }, { pad (ids::tune, P::tom1), -2.0f },
                  { pad (ids::tune, P::tom2), -2.0f }, { pad (ids::tune, P::tom3), -2.0f }, { pad (ids::level, P::hihat), -6.0f },
                  { pad (ids::level, P::perc), -3.0f }, { E::on, 1 }, { E::lowCut, 25 }, { E::high, 1.0f },
                  { R::on, 1 }, { R::size, 1.0f }, { R::decay, 10.0f }, { R::predelay, 80 }, { R::mix, 0.4f }, { ids::master, -4.0f } }),
    };
}

// --- Page -------------------------------------------------------------------------------------------

namespace
{
    const juce::Colour drumColour (DrumsModule::info.colour);

    juce::String stateText (const DrumsModule::KitStatus& s, KitChoice choice)
    {
        const auto percent = juce::String (juce::roundToInt (s.progress * 100.0f)) + " %";
        switch (s.state)
        {
            case DrumsModule::KitState::missing:
                return "Not downloaded yet (" + juce::File::descriptionOfSizeInBytes (isSampleKitChoice (choice) ? specFor (choice).zipBytes : drsKit().zipBytes)
                       + "): get it in the Sound kit, or pick a built-in kit";
            case DrumsModule::KitState::downloading: return "Downloading " + percent;
            case DrumsModule::KitState::unpacking: return "Unpacking " + percent;
            case DrumsModule::KitState::loading: return isSynthKitChoice (choice) ? juce::String ("Making the kit...") : "Loading the kit " + percent;
            case DrumsModule::KitState::ready: return "Ready, " + s.message;
            case DrumsModule::KitState::failed: return s.message;
        }
        return {};
    }

    void styleBox (juce::ComboBox& box)
    {
        box.setColour (juce::ComboBox::backgroundColourId, palette::panel);
        box.setColour (juce::ComboBox::outlineColourId, palette::outline);
        box.setColour (juce::ComboBox::textColourId, palette::text);
        box.setColour (juce::ComboBox::arrowColourId, palette::textDim);
    }

    // The kit row: which kit plays (and what it is), its state, where the notes start, and the Sound kit.
    class KitRow : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
    {
    public:
        KitRow (juce::AudioProcessorValueTreeState& s, DrumsModule& m) : module (m)
        {
            for (int k = 0; k < numKitChoices; ++k)
                kitBox.addItem (kitChoiceName ((KitChoice) k), k + 1);
            kitBox.setTooltip (DrumsModule::help (DrumsModule::ids::kit));
            notesBox.addItemList (s.getParameter (DrumsModule::ids::notes)->getAllValueStrings(), 1);
            notesBox.setTooltip (DrumsModule::help (DrumsModule::ids::notes));
            for (auto* box : { &kitBox, &notesBox })
            {
                styleBox (*box);
                addAndMakeVisible (box);
            }
            kitAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (s, DrumsModule::ids::kit, kitBox);
            notesAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (s, DrumsModule::ids::notes, notesBox);
            soundKit.setColour (juce::TextButton::buttonColourId, palette::panelRaised);
            soundKit.setColour (juce::TextButton::textColourOffId, palette::text);
            soundKit.setTooltip ("Opens the Sound kit: the acoustic kit's download (and Check), like every Diesl plugin's downloads");
            soundKit.onClick = [this] { if (module.onOpenKit) module.onOpenKit(); };
            addAndMakeVisible (soundKit);
            update();
            startTimerHz (8);
        }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            g.setColour (palette::panelRaised.withAlpha (0.5f));
            g.fillRoundedRectangle (r, 10.0f);
            g.setColour (palette::outline);
            g.drawRoundedRectangle (r.reduced (0.5f), 10.0f, 1.0f);
            auto text = textArea;
            g.setColour (drumColour);
            g.fillRoundedRectangle (getLocalBounds().reduced (14, 12).removeFromLeft (4).toFloat(), 2.0f);
            const auto choice = module.getKitChoice();
            auto top = text.removeFromTop (text.getHeight() / 2);
            g.setColour (palette::textDim);
            g.setFont (DieslLookAndFeel::font (12.0f));
            const juce::String about = choice == KitChoice::acoustic
                                           ? "Paiste cymbals, 13 mics. " + juce::String (drsKit().credit) + ", " + drsKit().licence
                                       : isSampleKitChoice (choice) ? juce::String (kitChoiceDescription (choice)) + ". " + specFor (choice).credit + ": " + specFor (choice).licence
                                                                    : juce::String (kitChoiceDescription (choice));
            g.drawFittedText (about, top, juce::Justification::centredLeft, 1, 0.8f);

            const auto s = module.getKitStatus();
            const bool busy = s.state == DrumsModule::KitState::loading;
            if (busy && choice == KitChoice::acoustic)
            {
                auto bar = text.removeFromLeft (180).withSizeKeepingCentre (180, 6).toFloat();
                g.setColour (palette::background);
                g.fillRoundedRectangle (bar, 3.0f);
                g.setColour (drumColour);
                g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * juce::jlimit (0.0f, 1.0f, s.progress)), 3.0f);
                text.removeFromLeft (10);
            }
            g.setColour (s.state == DrumsModule::KitState::failed || s.state == DrumsModule::KitState::missing ? palette::danger
                         : s.state == DrumsModule::KitState::ready ? palette::on : palette::text);
            g.setFont (DieslLookAndFeel::font (12.5f, s.state != DrumsModule::KitState::ready));
            g.drawFittedText (stateText (s, choice), text, juce::Justification::centredLeft, 1, 0.8f);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (14, 0);
            r.removeFromLeft (14);
            kitBox.setBounds (r.removeFromLeft (200).withSizeKeepingCentre (200, 30));
            r.removeFromLeft (14);
            auto right = r.removeFromRight (soundKit.isVisible() ? 330 : 210);
            if (soundKit.isVisible())
            {
                soundKit.setBounds (right.removeFromRight (110).withSizeKeepingCentre (110, 30));
                right.removeFromRight (10);
            }
            notesBox.setBounds (right.withSizeKeepingCentre (right.getWidth(), 30));
            r.removeFromRight (10);
            textArea = r.reduced (0, 8);
        }

    private:
        void update()
        {
            const bool canOpen = module.onOpenKit != nullptr;
            if (soundKit.isVisible() != canOpen)
            {
                soundKit.setVisible (canOpen);
                resized();
            }
        }

        void timerCallback() override
        {
            // The acoustic kit arrived (the Sound kit, or another Diesl Drums, downloaded it): load it here too.
            const auto s = module.getKitStatus();
            const auto choice = module.getKitChoice();
            if ((s.state == DrumsModule::KitState::missing || s.state == DrumsModule::KitState::failed) && ++checks % 16 == 0
                && ((choice == KitChoice::acoustic && isKitInstalled (drsKit(), kitFolder (drsKit())))
                    || (isSampleKitChoice (choice) && isSampleKitInstalled (specFor (choice), sampleKitFolder (specFor (choice))))))
                module.loadKit();
            update();
            repaint();
        }

        DrumsModule& module;
        juce::ComboBox kitBox, notesBox;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> kitAttachment, notesAttachment;
        juce::TextButton soundKit { "Sound kit" };
        juce::Rectangle<int> textArea;
        int checks = 0;
    };

    // One pad: its on/off switch with the name, the area a click plays (it flashes with every hit), four knobs.
    class Pad : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
    {
    public:
        Pad (juce::AudioProcessorValueTreeState& s, DrumsModule& m, Piece p)
            : module (m), piece (p), toggle (pieceName (p))
        {
            toggle.setTooltip (DrumsModule::help (DrumsModule::ids::padOn[(int) p]));
            attachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (s, DrumsModule::ids::padOn[(int) p], toggle);
            addAndMakeVisible (toggle);
            const char* names[] { "Level", "Pan", "Tune", "Decay" };
            const char* const* tables[] { DrumsModule::ids::level, DrumsModule::ids::pan, DrumsModule::ids::tune, DrumsModule::ids::decay };
            for (int k = 0; k < 4; ++k)
            {
                const auto* id = tables[k][(int) p];
                addAndMakeVisible (knobs.add (new Knob (s, id, names[k], drumColour, DrumsModule::help (id))));
            }
            updateNotes();
            startTimerHz (30);
        }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            g.setColour (palette::panelRaised.withAlpha (0.5f));
            g.fillRoundedRectangle (r, 10.0f);
            g.setColour (palette::outline);
            g.drawRoundedRectangle (r.reduced (0.5f), 10.0f, 1.0f);

            auto hit = hitArea.toFloat();
            g.setColour (palette::background);
            g.fillRoundedRectangle (hit, 8.0f);
            g.setColour (drumColour.withAlpha (0.15f + 0.75f * flash));
            g.fillRoundedRectangle (hit.reduced (2.0f), 7.0f);
            g.setColour (flash > 0.3f ? palette::background : palette::textDim);
            g.setFont (DieslLookAndFeel::font (11.5f, true));
            g.drawFittedText (noteText, hitArea.reduced (6, 0), juce::Justification::centred, 2, 0.8f);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (8, 8);
            toggle.setBounds (r.removeFromTop (32));
            r.removeFromTop (6);
            hitArea = r.removeFromTop (r.getHeight() - Knob::rowHeight - 4);
            r.removeFromTop (4);
            const int w = r.getWidth() / 4;
            for (auto* k : knobs)
                k->setBounds (r.removeFromLeft (w));
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (! hitArea.contains (e.getPosition()))
                return;
            const float y = (float) (e.y - hitArea.getY()) / (float) std::max (1, hitArea.getHeight());
            module.triggerPad (piece, juce::jlimit (0.2f, 1.0f, 1.0f - 0.8f * y));
        }

    private:
        // The notes that play this pad where the map starts now: "C2 36" (Reaper's names, middle C = C4).
        void updateNotes()
        {
            offset = module.getNoteOffset();
            juce::StringArray notes, all;
            for (int n = 0; n < 128; ++n)
                if (const int h = hitForNote (n - (offset - 36)); h >= 0 && pieceOf ((Hit) h) == piece)
                {
                    all.add (noteName (n) + " (" + juce::String (n) + ", " + hitName ((Hit) h) + ")");
                    if (n - (offset - 36) != 22 && n - (offset - 36) != 26) // the EZdrummer edge notes stay in the tooltip
                        notes.add (noteName (n) + " " + juce::String (n));
                }
            noteText = notes.joinIntoString ("   ");
            setTooltip ("Click to play it (higher up is harder). Notes: " + all.joinIntoString (", "));
        }

        void timerCallback() override
        {
            if (module.getNoteOffset() != offset)
            {
                updateNotes();
                repaint();
            }
            const int count = module.getEngine().hitCounts[(size_t) piece].load();
            if (count != lastCount)
            {
                lastCount = count;
                flash = 1.0f;
            }
            else
                flash = std::max (0.0f, flash - 0.12f);
            repaint (hitArea);
        }

        DrumsModule& module;
        Piece piece;
        OnOffButton toggle;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> attachment;
        juce::OwnedArray<Knob> knobs;
        juce::Rectangle<int> hitArea;
        juce::String noteText;
        int offset = 36;
        int lastCount = 0;
        float flash = 0.0f;
    };

    // A titled box with switches on one line and knobs under them (the kit's mics, each kit bus module).
    class Section : public juce::Component
    {
    public:
        Section (juce::AudioProcessorValueTreeState& s, const DrumsModule& m, const juce::String& t, juce::Colour c)
            : state (s), module (m), title (t), colour (c) {}

        void knob (const char* id, const char* label)
        {
            addAndMakeVisible (knobs.add (new Knob (state, id, label, colour, module.getHelp (id))));
        }
        void toggle (const char* id, const char* label)
        {
            auto* b = buttons.add (new OnOffButton (label));
            b->setTooltip (module.getHelp (id));
            attachments.add (new juce::AudioProcessorValueTreeState::ButtonAttachment (state, id, *b));
            addAndMakeVisible (b);
        }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            g.setColour (palette::panelRaised.withAlpha (0.5f));
            g.fillRoundedRectangle (r, 10.0f);
            g.setColour (palette::outline);
            g.drawRoundedRectangle (r.reduced (0.5f), 10.0f, 1.0f);
            auto head = getLocalBounds().reduced (12, 8).removeFromTop (18);
            g.setColour (colour);
            g.fillRoundedRectangle (head.removeFromLeft (4).toFloat().reduced (0.0f, 2.0f), 2.0f);
            head.removeFromLeft (8);
            g.setColour (palette::text);
            g.setFont (DieslLookAndFeel::font (12.5f, true));
            g.drawText (title, head, juce::Justification::centredLeft);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (10, 8);
            r.removeFromTop (24);
            auto line = r.removeFromTop (30);
            r.removeFromTop (6);
            for (auto* b : buttons)
                b->setBounds (line.removeFromLeft (line.getWidth() / std::max (1, buttons.size() - buttons.indexOf (b))));
            Knob::layoutRow (knobs, r);
        }

    private:
        juce::AudioProcessorValueTreeState& state;
        const DrumsModule& module;
        juce::String title;
        juce::Colour colour;
        juce::OwnedArray<Knob> knobs;
        juce::OwnedArray<OnOffButton> buttons;
        juce::OwnedArray<juce::AudioProcessorValueTreeState::ButtonAttachment> attachments;
    };

    class DrumsPage : public juce::Component
    {
    public:
        DrumsPage (juce::AudioProcessorValueTreeState& s, DrumsModule& m) : kitRow (s, m)
        {
            addAndMakeVisible (kitRow);
            // Two rows of six: the hits up top (the clap next to the snare, the perc next to the hats), drums and
            // cymbals below.
            for (auto p : { Piece::kick, Piece::snare, Piece::clap, Piece::rim, Piece::hihat, Piece::perc, Piece::tom1, Piece::tom2,
                            Piece::tom3, Piece::crash1, Piece::crash2, Piece::ride })
                addAndMakeVisible (pads.add (new Pad (s, m, p)));

            auto* mics = section (s, m, "KIT", drumColour);
            mics->knob (DrumsModule::ids::overheads, "Overheads");
            mics->knob (DrumsModule::ids::room, "Room");
            mics->knob (DrumsModule::ids::master, "Master");
            auto* groove = section (s, m, "LO-FI / GROOVE", drumColour);
            groove->knob (DrumsModule::ids::dust, "Dust");
            groove->knob (DrumsModule::ids::swing, "Swing");
            groove->knob (DrumsModule::ids::humanize, "Humanize");
            auto* eqSection = section (s, m, "KIT BUS: EQ", juce::Colour (EqModule::info.colour));
            eqSection->toggle (EqModule::ids::on, "EQ");
            eqSection->knob (EqModule::ids::lowCut, "Low cut");
            eqSection->knob (EqModule::ids::low, "Low");
            eqSection->knob (EqModule::ids::mid1, "Low mid");
            eqSection->knob (EqModule::ids::high, "High");
            auto* busSection = section (s, m, "KIT BUS: DRUM BUS", juce::Colour (DrumBusModule::info.colour));
            busSection->toggle (DrumBusModule::ids::on, "DRUM BUS");
            busSection->knob (DrumBusModule::ids::punch, "Punch");
            busSection->knob (DrumBusModule::ids::smash, "Smash");
            busSection->knob (DrumBusModule::ids::mix, "Mix");
            busSection->knob (DrumBusModule::ids::warmth, "Warmth");
            auto* reverbSection = section (s, m, "KIT BUS: REVERB", juce::Colour (ReverbModule::info.colour));
            reverbSection->toggle (ReverbModule::ids::on, "REVERB");
            reverbSection->knob (ReverbModule::ids::size, "Size");
            reverbSection->knob (ReverbModule::ids::decay, "Decay");
            reverbSection->knob (ReverbModule::ids::mix, "Mix");
        }

        void resized() override
        {
            auto r = getLocalBounds();
            kitRow.setBounds (r.removeFromTop (54));
            r.removeFromTop (10);
            auto bottom = r.removeFromBottom (24 + 30 + 6 + Knob::rowHeight + 16);
            r.removeFromBottom (10);
            const int rowHeight = (r.getHeight() - 10) / 2, perRow = numPieces / 2;
            for (int row = 0; row < 2; ++row)
            {
                auto line = r.removeFromTop (rowHeight);
                r.removeFromTop (10);
                const int w = (line.getWidth() - 10 * (perRow - 1)) / perRow;
                for (int i = 0; i < perRow; ++i)
                {
                    pads[row * perRow + i]->setBounds (line.removeFromLeft (w));
                    line.removeFromLeft (10);
                }
            }
            // Kit, Lo-fi / groove, EQ, Drum Bus, Reverb: as wide as their knobs.
            const int weights[] { 3, 3, 4, 4, 3 };
            static_assert (std::size (weights) == 5);
            jassert (sections.size() == (int) std::size (weights));
            const int room = bottom.getWidth() - 10 * (sections.size() - 1);
            for (int i = 0; i < std::min (sections.size(), (int) std::size (weights)); ++i)
            {
                sections[i]->setBounds (bottom.removeFromLeft (room * weights[i] / 17));
                bottom.removeFromLeft (10);
            }
        }

    private:
        Section* section (juce::AudioProcessorValueTreeState& s, const DrumsModule& m, const char* title, juce::Colour c)
        {
            auto* sec = sections.add (new Section (s, m, title, c));
            addAndMakeVisible (sec);
            return sec;
        }

        KitRow kitRow;
        juce::OwnedArray<Pad> pads;
        juce::OwnedArray<Section> sections;
    };
} // namespace

std::unique_ptr<juce::Component> DrumsModule::createPage (juce::AudioProcessorValueTreeState& state)
{
    return std::make_unique<DrumsPage> (state, *this);
}

} // namespace diesl
