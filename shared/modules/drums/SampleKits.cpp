#include "SampleKits.h"

#include <map>

namespace diesl::drums
{

const SampleKitSpec& pop80Kit()
{
    static const SampleKitSpec spec {
        "pop80", "80s Pop Drums (SampleRadar)", "Drums/80s Pop Drums",
        "https://cdn.mos.musicradar.com/audio/samples/sampleradar-80s-pop-drums-samples.zip", 60380073,
        "free from MusicRadar's SampleRadar: use the samples in your music any way you like, do not re-distribute them",
        "80s Pop Drums by Cyclick Samples, free from MusicRadar SampleRadar",
        "the 80s kits: four drum machines and gated snares, for synthwave (a 58 MB zip, 16 MB on disk)",
        { "Drum Kits/", "Gated Snares/" },
    };
    return spec;
}

const SampleKitSpec& hardwareKit()
{
    static const SampleKitSpec spec {
        "drumhardware", "Drum Hardware (SampleRadar)", "Drums/Drum Hardware",
        "https://cdn.mos.musicradar.com/audio/musicradar-hardware-drum-machine-samples.zip", 252193632,
        "free from MusicRadar's SampleRadar: use the samples in your music any way you like, do not re-distribute them",
        "493 free hardware drum machine samples, free from MusicRadar SampleRadar",
        "the House (Roland TR-8) and Techno (Jomox Airbase 99) kits (a 252 MB zip, the hits about 40 MB on disk)",
        { "Hits/" },
    };
    return spec;
}

const std::vector<const SampleKitSpec*>& sampleKitSpecs()
{
    static const std::vector<const SampleKitSpec*> all { &pop80Kit(), &hardwareKit() };
    return all;
}

const SampleKitSpec& specFor (KitChoice k)
{
    return k == KitChoice::tr8 || k == KitChoice::airbase ? hardwareKit() : pop80Kit();
}

juce::File sampleKitFolder (const SampleKitSpec& spec, const juce::File& root)
{
    const auto library = libraryFolder().getChildFile (spec.folder);
    return root == juce::File() ? library : root.getChildFile (library.getFileName());
}

namespace
{
    using Signal = std::vector<float>;

    juce::String tr8 (const char* name) { return juce::String ("Hits/Roland TR-8/Tr-8 ") + name + ".wav"; }
    juce::String jomox (const char* name) { return juce::String ("Hits/Jomox Airbase 99/Jomox ") + name + ".wav"; }

    juce::String kitFile (char kit, const char* name)
    {
        return juce::String ("Drum Kits/Kit ") + kit + "/80PD_Kit" + kit + "-" + name + ".wav";
    }

    // Which file each hit plays. Kits without their own crash, ride or side stick borrow them (kit B's side stick,
    // C's crashes, D's ride); the bell plays the ride. The perc pad: kit A's shaker, B's perc, C's cowbell, D's
    // tambourine, the gated kit's cowbell.
    std::array<juce::String, numHits> sourcesFor (KitChoice k)
    {
        std::array<juce::String, numHits> s;
        auto set = [&s] (Hit h, juce::String f) { s[(size_t) h] = std::move (f); };
        auto toms = [&] (char kit, bool numbered) {
            set (Hit::tom1, kitFile (kit, numbered ? "Tom[Hi]01" : "Tom[Hi]"));
            set (Hit::tom2, kitFile (kit, numbered ? "Tom[Mid]01" : "Tom[Mid]"));
            set (Hit::tom3, kitFile (kit, numbered ? "Tom[Lo]01" : "Tom[Lo]"));
        };
        set (Hit::crash1, kitFile ('C', "Crash01"));
        set (Hit::crash2, kitFile ('C', "Crash02"));
        set (Hit::ride, kitFile ('D', "Ride"));
        set (Hit::rideBell, kitFile ('D', "Ride"));
        switch (k)
        {
            case KitChoice::pop80a:
                set (Hit::kick, kitFile ('A', "Kick01"));
                set (Hit::snare, kitFile ('A', "Snare01"));
                set (Hit::clap, kitFile ('A', "Clap"));
                set (Hit::sideStick, kitFile ('B', "Sidestick"));
                set (Hit::perc, kitFile ('A', "Shaker"));
                set (Hit::hatClosed, kitFile ('A', "ClHat"));
                set (Hit::hatPedal, kitFile ('A', "HfHat"));
                set (Hit::hatOpen, kitFile ('A', "OpHat"));
                toms ('A', true);
                break;
            case KitChoice::pop80b:
                set (Hit::kick, kitFile ('B', "Kick01"));
                set (Hit::snare, kitFile ('B', "Snare01"));
                set (Hit::clap, kitFile ('B', "Clap"));
                set (Hit::sideStick, kitFile ('B', "Sidestick"));
                set (Hit::perc, kitFile ('B', "Perc"));
                set (Hit::hatClosed, kitFile ('B', "ClHat01"));
                set (Hit::hatPedal, kitFile ('B', "ClHat02"));
                set (Hit::hatOpen, kitFile ('B', "OpHat01"));
                set (Hit::crash1, kitFile ('B', "Cymbal"));
                toms ('B', false);
                break;
            case KitChoice::pop80c:
                set (Hit::kick, kitFile ('C', "Kick"));
                set (Hit::snare, kitFile ('C', "Snare01"));
                set (Hit::clap, kitFile ('C', "Clap"));
                set (Hit::sideStick, kitFile ('B', "Sidestick"));
                set (Hit::perc, kitFile ('C', "Cowbell"));
                set (Hit::hatClosed, kitFile ('C', "ClHat"));
                set (Hit::hatPedal, kitFile ('C', "ClHat"));
                set (Hit::hatOpen, kitFile ('C', "OpHat"));
                toms ('C', false);
                break;
            case KitChoice::pop80d:
            case KitChoice::gated80:
                set (Hit::kick, k == KitChoice::gated80 ? kitFile ('A', "Kick01") : kitFile ('D', "Kick"));
                set (Hit::snare, k == KitChoice::gated80 ? juce::String ("Gated Snares/80PD_GatedSnare-04.wav") : kitFile ('D', "Snare"));
                set (Hit::clap, kitFile ('D', "Clap"));
                set (Hit::sideStick, kitFile ('D', "Sidestick"));
                set (Hit::perc, k == KitChoice::gated80 ? kitFile ('D', "Cowbell") : kitFile ('D', "Tamb"));
                set (Hit::hatClosed, kitFile ('D', "ClHat"));
                set (Hit::hatPedal, kitFile ('D', "ClHat"));
                set (Hit::hatOpen, kitFile ('D', "OpHat"));
                set (Hit::crash1, kitFile ('D', "Crash01"));
                set (Hit::crash2, kitFile ('D', "Crash02"));
                toms (k == KitChoice::gated80 ? 'A' : 'D', k == KitChoice::gated80);
                break;
            case KitChoice::tr8:
                set (Hit::kick, tr8 ("Kick 01"));
                set (Hit::snare, tr8 ("Snare 02"));
                set (Hit::clap, tr8 ("Clap 01"));
                set (Hit::sideStick, tr8 ("Rim 02"));
                set (Hit::hatClosed, tr8 ("Closed Hat 01"));
                set (Hit::hatPedal, tr8 ("Closed Hat 03"));
                set (Hit::hatOpen, tr8 ("Open Hat 01"));
                set (Hit::tom1, tr8 ("Tom 05"));
                set (Hit::tom2, tr8 ("Tom 03"));
                set (Hit::tom3, tr8 ("Tom 01"));
                set (Hit::crash1, tr8 ("Crash 01"));
                set (Hit::crash2, tr8 ("Crash 02"));
                set (Hit::ride, tr8 ("Ride 01"));
                set (Hit::rideBell, tr8 ("Ride 02"));
                set (Hit::perc, tr8 ("Cowbell 02"));
                break;
            case KitChoice::airbase:
                set (Hit::kick, jomox ("Kick 02"));
                set (Hit::snare, jomox ("Snare 01"));
                set (Hit::clap, jomox ("Clap 01"));
                set (Hit::sideStick, jomox ("Rim 01"));
                set (Hit::hatClosed, jomox ("Closed Hat 01"));
                set (Hit::hatPedal, jomox ("Closed Hat 02"));
                set (Hit::hatOpen, jomox ("Open Hat 01"));
                set (Hit::tom1, jomox ("Tom 06"));
                set (Hit::tom2, jomox ("Tom 05"));
                set (Hit::tom3, jomox ("Tom 01"));
                set (Hit::crash1, jomox ("Cymbal 08"));
                set (Hit::crash2, jomox ("Cymbal 02"));
                set (Hit::ride, jomox ("Cymbal 07"));
                set (Hit::rideBell, jomox ("Cymbal 05"));
                set (Hit::perc, jomox ("Perc 01"));
                break;
            default: break;
        }
        return s;
    }

    bool isCymbal (Hit h)
    {
        const auto p = pieceOf (h);
        return p == Piece::crash1 || p == Piece::crash2 || p == Piece::ride;
    }

    // Level trims, so each kit plays the test groove at about the acoustic kit's loudness.
    float kitGainDb (KitChoice k)
    {
        switch (k)
        {
            case KitChoice::pop80a: return -11.2f;
            case KitChoice::pop80b: return -10.4f;
            case KitChoice::pop80c: return -10.5f;
            case KitChoice::pop80d: return -10.6f;
            case KitChoice::gated80: return -11.4f;
            case KitChoice::tr8: return -12.0f;
            case KitChoice::airbase: return -12.0f;
            default: return 0.0f;
        }
    }

    Sample makeSample (const Signal& left, const Signal& right, bool hasClose, double sr, bool gatedKit)
    {
        const double roomSeconds = gatedKit ? 1.6 : 0.9;
        const int dry = (int) left.size();
        const int n = dry + (int) ((std::min (roomSeconds, 1.5) + 0.01) * sr);
        Signal close ((size_t) n, 0.0f), ohL ((size_t) n, 0.0f), ohR ((size_t) n, 0.0f), roomL ((size_t) n), roomR ((size_t) n);
        for (int i = 0; i < dry; ++i)
        {
            const float l = left[(size_t) i], r = right[(size_t) i];
            if (hasClose)
            {
                // The middle on the close stem (the pad's pan and level), the sides on the overheads (the width).
                close[(size_t) i] = 0.5f * (l + r);
                ohL[(size_t) i] = 0.5f * (l - r);
                ohR[(size_t) i] = 0.5f * (r - l);
            }
            else
            {
                ohL[(size_t) i] = l;
                ohR[(size_t) i] = r;
            }
        }
        renderKitRoom (left, right, roomL, roomR, roomSeconds, gatedKit ? 7000.0 : 5000.0, gatedKit ? 0.3 : 0.0, sr,
                       hasClose ? 0.3f : 0.15f);

        int frames = n;
        while (frames > 1)
        {
            const size_t i = (size_t) frames - 1;
            if (std::abs (close[i]) > 1.0e-4f || std::abs (ohL[i]) > 1.0e-4f || std::abs (roomL[i]) > 1.0e-4f || std::abs (roomR[i]) > 1.0e-4f)
                break;
            --frames;
        }
        float peak = 0.0f;
        for (const auto* x : { &close, &ohL, &ohR, &roomL, &roomR })
            for (int i = 0; i < frames; ++i)
                peak = std::max (peak, std::abs ((*x)[(size_t) i]));
        Sample s;
        s.frames = frames;
        s.strength = 1.0f;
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

    // One download at a time per pack (two instances must not write the same zip), the packs side by side.
    std::atomic<bool>& installingFlag (const SampleKitSpec& spec)
    {
        static std::atomic<bool> flags[2] { false, false };
        return flags[&spec == &hardwareKit() ? 1 : 0];
    }
} // namespace

juce::StringArray sampleKitFiles (const SampleKitSpec& spec)
{
    juce::StringArray files;
    for (int k = 0; k < numKitChoices; ++k)
        if (isSampleKitChoice ((KitChoice) k) && &specFor ((KitChoice) k) == &spec)
            for (const auto& f : sourcesFor ((KitChoice) k))
                if (f.isNotEmpty())
                    files.addIfNotAlreadyThere (f);
    return files;
}

bool isSampleKitInstalled (const SampleKitSpec& spec, const juce::File& folder)
{
    for (const auto& f : sampleKitFiles (spec))
        if (! folder.getChildFile (f).existsAsFile())
            return false;
    return true;
}

std::unique_ptr<Kit> loadSampleKit (KitChoice choice, const juce::File& folder, const std::function<bool()>& shouldStop, juce::String& error)
{
    if (! isSampleKitChoice (choice))
        return nullptr;
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    auto kit = std::make_unique<Kit>();
    kit->name = kitChoiceName (choice);
    kit->gain = juce::Decibels::decibelsToGain (kitGainDb (choice));
    const auto sources = sourcesFor (choice);
    // A file two hits share (the ride and its bell) is read once.
    std::map<juce::String, Sample> made;
    for (int h = 0; h < numHits; ++h)
    {
        if (shouldStop != nullptr && shouldStop())
        {
            error = "Stopped";
            return nullptr;
        }
        const auto hit = (Hit) h;
        auto& articulation = kit->hits[(size_t) h];
        articulation.hasClose = ! isCymbal (hit);
        const auto& name = sources[(size_t) h];
        if (name.isEmpty())
            continue;
        const auto key = name + (articulation.hasClose ? "|c" : "");
        if (auto it = made.find (key); it != made.end())
        {
            articulation.samples.push_back (it->second);
            continue;
        }
        const auto file = folder.getChildFile (name);
        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
        if (reader == nullptr)
        {
            error = "Missing or unreadable " + file.getFileName();
            return nullptr;
        }
        if (h == 0)
            kit->sampleRate = reader->sampleRate;
        const int length = (int) std::min<juce::int64> (reader->lengthInSamples, (juce::int64) (4.0 * reader->sampleRate));
        juce::AudioBuffer<float> buffer ((int) std::max (1u, reader->numChannels), length);
        reader->read (&buffer, 0, length, 0, true, true);
        // Another rate than the kit's (the pack has none): resample linearly.
        const double ratio = reader->sampleRate / kit->sampleRate;
        const int frames = (int) (length / ratio);
        Signal left ((size_t) frames), right ((size_t) frames);
        for (int i = 0; i < frames; ++i)
        {
            const double pos = i * ratio;
            const int j = std::min (length - 1, (int) pos);
            const int j2 = std::min (length - 1, j + 1);
            const float t = (float) (pos - j);
            auto at = [&] (int c) { return buffer.getSample (c, j) * (1.0f - t) + buffer.getSample (c, j2) * t; };
            left[(size_t) i] = at (0);
            right[(size_t) i] = at (buffer.getNumChannels() > 1 ? 1 : 0);
        }
        // A 5 ms fade where a long sample was cut.
        if (length < reader->lengthInSamples)
            for (int i = 0, fade = std::min (frames, (int) (0.005 * kit->sampleRate)); i < fade; ++i)
            {
                const float g = (float) i / (float) fade;
                left[(size_t) (frames - 1 - i)] *= g;
                right[(size_t) (frames - 1 - i)] *= g;
            }
        auto sample = makeSample (left, right, articulation.hasClose, kit->sampleRate, choice == KitChoice::gated80);
        made[key] = sample;
        articulation.samples.push_back (std::move (sample));
    }
    return kit;
}

bool isNeededSampleEntry (const SampleKitSpec& spec, const juce::String& path)
{
    const auto p = path.replaceCharacter ('\\', '/');
    if (p.contains ("__MACOSX") || ! p.endsWithIgnoreCase (".wav"))
        return false;
    const auto top = juce::File (libraryFolder().getChildFile (spec.folder)).getFileName() + "/";
    for (const auto& keep : spec.keep)
        if (p.startsWith (top + keep))
            return true;
    return false;
}

bool installSampleKit (const SampleKitSpec& spec, const std::function<bool()>& shouldStop, const std::function<void (float)>& progress,
                       juce::String& error)
{
    auto& installing = installingFlag (spec);
    if (installing.exchange (true))
    {
        error = "Another Diesl Drums is downloading this pack; it loads here once it is there";
        return false;
    }
    const auto folder = sampleKitFolder (spec);
    const auto zipFile = folder.getParentDirectory().getChildFile (juce::URL (spec.url).getFileName());
    folder.getParentDirectory().createDirectory();
    kit::Progress cb;
    cb.shouldStop = shouldStop;
    bool ok = true;
    if (! zipFile.existsAsFile() || zipFile.getSize() != spec.zipBytes)
    {
        cb.progress = [&progress] (float p) { if (progress) progress (0.9f * p); };
        ok = kit::downloadFile (juce::URL (spec.url), zipFile, spec.zipBytes, cb, error);
    }
    if (ok)
    {
        juce::ZipFile zip (zipFile);
        int total = 0, done = 0;
        for (int i = 0; i < zip.getNumEntries(); ++i)
            total += isNeededSampleEntry (spec, zip.getEntry (i)->filename) ? 1 : 0;
        if (total == 0)
        {
            error = zipFile.getFileName() + " is not the " + spec.title + " zip";
            ok = false;
        }
        for (int i = 0; ok && i < zip.getNumEntries(); ++i)
        {
            if (! isNeededSampleEntry (spec, zip.getEntry (i)->filename))
                continue;
            if (shouldStop != nullptr && shouldStop())
            {
                error = "Stopped";
                ok = false;
                break;
            }
            if (const auto result = zip.uncompressEntry (i, folder.getParentDirectory(), true); result.failed())
            {
                error = result.getErrorMessage();
                ok = false;
            }
            if (progress)
                progress (0.9f + 0.1f * (float) ++done / (float) total);
        }
        if (ok)
            zipFile.deleteFile();
    }
    installing = false;
    return ok;
}

} // namespace diesl::drums
