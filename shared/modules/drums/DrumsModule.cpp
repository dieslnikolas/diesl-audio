#include "DrumsModule.h"

#include "KitInstall.h"
#include "shared/ui/Widgets.h"

#include <map>
#include <mutex>

namespace diesl
{

using namespace drums;

const ModuleInfo DrumsModule::info {
    "Drums", "DRUMS", "Diesl Drums",
    "One real acoustic kit on the General MIDI drum map: a pad per piece, overheads and room, a kit bus.",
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
    for (int p = 0; p < numPieces; ++p)
    {
        const juce::String n (pieceName ((Piece) p));
        addBool (layout, ids::padOn[p], (n + " On").toRawUTF8(), true);
        addFloat (layout, ids::level[p], (n + " Level").toRawUTF8(), Range (-30.0f, 6.0f, 0.1f), 0.0f, formatDb);
        addFloat (layout, ids::pan[p], (n + " Pan").toRawUTF8(), Range (-1.0f, 1.0f, 0.01f), defaultPan[p], formatPan);
        addFloat (layout, ids::tune[p], (n + " Tune").toRawUTF8(), Range (-12.0f, 12.0f, 0.1f), 0.0f, formatSemis);
        addFloat (layout, ids::decay[p], (n + " Decay").toRawUTF8(), Range (0.05f, 1.0f, 0.01f), 1.0f, formatDecay);
    }
    eq.addParameters (layout);
    bus.addParameters (layout);
    reverb.addParameters (layout);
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
        return names;
    }();
    return all;
}

void DrumsModule::attach (juce::AudioProcessorValueTreeState& s)
{
    enable = param (s, ids::on);
    master = param (s, ids::master);
    overheads = param (s, ids::overheads);
    room = param (s, ids::room);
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
    scratch.assign ((size_t) maxBlock, 0.0f);
    eq.prepare (sampleRate, maxBlock, 2);
    bus.prepare (sampleRate, maxBlock, 2);
    reverb.prepare (sampleRate, maxBlock, 2);
    juce::ignoreUnused (numChannels);
}

void DrumsModule::reset()
{
    engine.reset();
    eq.reset();
    bus.reset();
    reverb.reset();
}

void DrumsModule::handleMidi (const juce::MidiMessage& m)
{
    if (! m.isNoteOn())
        return;
    const juce::SpinLock::ScopedTryLockType lock (kitLock);
    if (! lock.isLocked())
        return; // the kit is being swapped right now
    engine.setKit (kit.get(), kitGeneration);
    engine.noteOn (m.getNoteNumber(), m.getFloatVelocity(), readSettings());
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
            engine.render (left, right, n, settings);
        }
    }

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

void DrumsModule::loadKit()
{
    loadKitFrom (kitFolder (drsKit()));
}

void DrumsModule::loadKitFrom (const juce::File& folder)
{
    if (! isKitInstalled (drsKit(), folder))
    {
        setStatus (KitState::missing, 0.0f);
        return;
    }
    cancel = false;
    setStatus (KitState::loading, 0.0f);
    jobs.addJob ([this, folder] { runLoad (folder); });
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
    {
        const juce::SpinLock::ScopedLockType lock (kitLock);
        std::swap (kit, loaded);
        loadedKit = kit.get();
        ++kitGeneration;
    }
    loaded.reset(); // the old kit goes here, not on the audio thread
    setStatus (KitState::ready, 1.0f, juce::File::descriptionOfSizeInBytes ((juce::int64) getLoadedKit()->bytes()) + " in memory");
}

void DrumsModule::downloadKit()
{
    const auto state = getKitStatus().state;
    if (state == KitState::downloading || state == KitState::unpacking || state == KitState::loading)
        return;
    if (downloadRunning.exchange (true))
    {
        setStatus (KitState::failed, 0.0f, "Another Diesl Drums is downloading the kit; it loads here once it is there");
        return;
    }
    cancel = false;
    setStatus (KitState::downloading, 0.0f);
    jobs.addJob ([this] {
        const auto& spec = drsKit();
        const auto zip = kitZip (spec);
        InstallCallbacks cb;
        cb.shouldStop = [this] { return cancel.load(); };
        juce::String error;
        bool ok = true;
        if (! zip.existsAsFile() || zip.getSize() != spec.zipBytes)
        {
            cb.progress = [this] (float p) { setStatus (KitState::downloading, p); };
            ok = downloadFile (juce::URL (spec.url), zip, spec.zipBytes, cb, error);
        }
        if (ok)
        {
            setStatus (KitState::unpacking, 0.0f);
            cb.progress = [this] (float p) { setStatus (KitState::unpacking, p); };
            ok = unpackKit (spec, zip, kitFolder (spec).getParentDirectory(), cb, error);
            if (ok)
                zip.deleteFile();
        }
        downloadRunning = false;
        if (! ok)
        {
            setStatus (cancel.load() ? KitState::missing : KitState::failed, 0.0f, cancel.load() ? juce::String() : error);
            return;
        }
        setStatus (KitState::loading, 0.0f);
        runLoad (kitFolder (spec));
    });
}

void DrumsModule::cancelDownload()
{
    cancel = true;
}

// --- Factory presets -------------------------------------------------------------------------------

std::vector<FactoryBlockPreset> DrumsModule::factoryPresets()
{
    using E = EqModule::ids;
    using B = DrumBusModule::ids;
    using R = ReverbModule::ids;
    // What every preset starts from, as a fresh plugin: the kit bus off and the EQ's cuts open.
    auto preset = [] (const char* name, const char* source, const char* hint, std::vector<std::pair<const char*, float>> values) {
        std::vector<std::pair<const char*, float>> all { { E::on, 0 }, { E::lowCut, 20 }, { E::highCut, 20000 }, { B::on, 0 }, { R::on, 0 } };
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
    };
}

// --- Page -------------------------------------------------------------------------------------------

namespace
{
    const juce::Colour drumColour (DrumsModule::info.colour);

    juce::String stateText (const DrumsModule::KitStatus& s)
    {
        const auto percent = juce::String (juce::roundToInt (s.progress * 100.0f)) + " %";
        switch (s.state)
        {
            case DrumsModule::KitState::missing: return "Not downloaded yet: " + juce::File::descriptionOfSizeInBytes (drsKit().zipBytes) + " zip, about 1.8 GB on disk";
            case DrumsModule::KitState::downloading: return "Downloading " + percent + " (closing the plugin pauses it; Download goes on later)";
            case DrumsModule::KitState::unpacking: return "Unpacking " + percent;
            case DrumsModule::KitState::loading: return "Loading the kit " + percent;
            case DrumsModule::KitState::ready: return "Ready, " + s.message;
            case DrumsModule::KitState::failed: return s.message;
        }
        return {};
    }

    // The kit row: which kit, its licence, its state, and Download / Folder (like a Sound kit row).
    class KitRow : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
    {
    public:
        explicit KitRow (DrumsModule& m) : module (m)
        {
            for (auto* b : { &download, &folder })
            {
                b->setColour (juce::TextButton::buttonColourId, palette::panelRaised);
                b->setColour (juce::TextButton::textColourOffId, palette::text);
                addAndMakeVisible (b);
            }
            download.onClick = [this] {
                const auto s = module.getKitStatus().state;
                if (s == DrumsModule::KitState::downloading || s == DrumsModule::KitState::unpacking)
                    module.cancelDownload();
                else
                    module.downloadKit();
            };
            folder.setTooltip ("Opens the folder the kit goes into (Music/AmpStack/Drums). The zip from drumgizmo.org can go in as it is.");
            folder.onClick = [] {
                drumsFolder().createDirectory();
                drumsFolder().startAsProcess();
            };
            setTooltip (juce::String (drsKit().credit) + ". Licence: " + drsKit().licence + ".");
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
            auto text = getLocalBounds().reduced (14, 8);
            text.removeFromRight (buttonsWidth + 10);
            g.setColour (drumColour);
            g.fillRoundedRectangle (text.removeFromLeft (4).toFloat().reduced (0.0f, 4.0f), 2.0f);
            text.removeFromLeft (10);
            auto top = text.removeFromTop (text.getHeight() / 2);
            g.setColour (palette::text);
            g.setFont (DieslLookAndFeel::font (14.0f, true));
            g.drawText (drsKit().title, top.removeFromLeft (220), juce::Justification::centredLeft);
            g.setColour (palette::textDim);
            g.setFont (DieslLookAndFeel::font (12.0f));
            g.drawFittedText ("Paiste cymbals, 13 mics. Free, " + juce::String (drsKit().licence), top, juce::Justification::centredLeft, 1, 0.8f);

            const auto s = module.getKitStatus();
            const bool busy = s.state == DrumsModule::KitState::downloading || s.state == DrumsModule::KitState::unpacking
                              || s.state == DrumsModule::KitState::loading;
            if (busy)
            {
                auto bar = text.removeFromLeft (180).withSizeKeepingCentre (180, 6).toFloat();
                g.setColour (palette::background);
                g.fillRoundedRectangle (bar, 3.0f);
                g.setColour (drumColour);
                g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * juce::jlimit (0.0f, 1.0f, s.progress)), 3.0f);
                text.removeFromLeft (10);
            }
            g.setColour (s.state == DrumsModule::KitState::failed ? palette::danger
                         : s.state == DrumsModule::KitState::ready ? palette::on : palette::text);
            g.setFont (DieslLookAndFeel::font (12.5f, s.state != DrumsModule::KitState::ready));
            g.drawFittedText (stateText (s), text, juce::Justification::centredLeft, 1, 0.8f);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (12, 0).removeFromRight (buttonsWidth).withSizeKeepingCentre (buttonsWidth, 30);
            folder.setBounds (r.removeFromRight (90));
            r.removeFromRight (8);
            download.setBounds (r);
        }

    private:
        static constexpr int buttonsWidth = 250;

        void update()
        {
            const auto s = module.getKitStatus();
            const bool busy = s.state == DrumsModule::KitState::downloading || s.state == DrumsModule::KitState::unpacking;
            download.setButtonText (busy ? "Pause" : s.state == DrumsModule::KitState::ready ? "Downloaded"
                                                     : "Download " + juce::File::descriptionOfSizeInBytes (drsKit().zipBytes));
            download.setEnabled (s.state != DrumsModule::KitState::ready && s.state != DrumsModule::KitState::loading);
            download.setTooltip (busy ? "Stops the download; Download goes on from where it stopped"
                                      : juce::String ("Downloads the kit from drumgizmo.org into the library, unpacks the pieces it plays and loads it"));
        }

        void timerCallback() override
        {
            // Another Diesl Drums finished the download: load it here too.
            const auto s = module.getKitStatus();
            if ((s.state == DrumsModule::KitState::missing || s.state == DrumsModule::KitState::failed) && ++checks % 16 == 0
                && isKitInstalled (drsKit(), kitFolder (drsKit())))
                module.loadKit();
            update();
            repaint();
        }

        DrumsModule& module;
        juce::TextButton download, folder { "Folder" };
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
            juce::StringArray notes;
            for (int n = 0; n < 128; ++n)
                if (const int h = hitForNote (n); h >= 0 && pieceOf ((Hit) h) == p)
                    notes.add (juce::String (n));
            noteText = "MIDI " + notes.joinIntoString (" ");
            setTooltip ("Click to play it (higher up is harder). Notes: " + notes.joinIntoString (", "));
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
            g.drawText (noteText, hitArea, juce::Justification::centred);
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
        void timerCallback() override
        {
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
        DrumsPage (juce::AudioProcessorValueTreeState& s, DrumsModule& m) : kitRow (m)
        {
            addAndMakeVisible (kitRow);
            for (int p = 0; p < numPieces; ++p)
                addAndMakeVisible (pads.add (new Pad (s, m, (Piece) p)));

            auto* mics = section (s, m, "KIT", drumColour);
            mics->knob (DrumsModule::ids::overheads, "Overheads");
            mics->knob (DrumsModule::ids::room, "Room");
            mics->knob (DrumsModule::ids::master, "Master");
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
            const int weights[] { 3, 4, 4, 3 };
            const int room = bottom.getWidth() - 10 * (sections.size() - 1);
            for (int i = 0; i < sections.size(); ++i)
            {
                sections[i]->setBounds (bottom.removeFromLeft (room * weights[i] / 14));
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
