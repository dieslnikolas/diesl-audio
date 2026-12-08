#include "DrumKit.h"

#include <algorithm>
#include <cmath>

namespace diesl::drums
{

Piece pieceOf (Hit h)
{
    switch (h)
    {
        case Hit::kick: return Piece::kick;
        case Hit::snare: return Piece::snare;
        case Hit::sideStick: return Piece::rim;
        case Hit::hatClosed:
        case Hit::hatPedal:
        case Hit::hatOpen: return Piece::hihat;
        case Hit::tom1: return Piece::tom1;
        case Hit::tom2: return Piece::tom2;
        case Hit::tom3: return Piece::tom3;
        case Hit::crash1: return Piece::crash1;
        case Hit::crash2: return Piece::crash2;
        case Hit::clap: return Piece::clap;
        case Hit::perc: return Piece::perc;
        case Hit::ride:
        case Hit::rideBell:
        case Hit::count: break;
    }
    return Piece::ride;
}

const char* pieceName (Piece p)
{
    static const char* names[numPieces] { "Kick", "Snare", "Rim", "Hi-hat", "Tom 1", "Tom 2", "Tom 3", "Crash 1", "Crash 2", "Ride", "Clap", "Perc" };
    return names[juce::jlimit (0, numPieces - 1, (int) p)];
}

const char* hitName (Hit h)
{
    static const char* names[numHits] { "Kick", "Snare", "Side stick", "Hi-hat closed", "Hi-hat pedal", "Hi-hat open", "Tom 1",
                                        "Tom 2", "Tom 3", "Crash 1", "Crash 2", "Ride", "Ride bell", "Clap", "Perc" };
    return names[juce::jlimit (0, numHits - 1, (int) h)];
}

int hitForNote (int note)
{
    switch (note)
    {
        case 35: case 36: return (int) Hit::kick;
        case 37: return (int) Hit::sideStick;
        case 39: return (int) Hit::clap;
        case 54: case 56: case 69: case 70: case 82: return (int) Hit::perc; // tambourine, cowbell, cabasa, maracas, shaker
        case 38: case 40: return (int) Hit::snare;
        case 22: case 42: return (int) Hit::hatClosed;
        case 44: return (int) Hit::hatPedal;
        case 26: case 46: return (int) Hit::hatOpen;
        // Toms from high to low, so a fill down the GM toms goes down the kit: 50 / 48 rack, 47 / 45 floor, 43 / 41 low floor.
        case 48: case 50: return (int) Hit::tom1;
        case 45: case 47: return (int) Hit::tom2;
        case 41: case 43: return (int) Hit::tom3;
        case 49: case 55: return (int) Hit::crash1; // crash 1, splash
        case 52: case 57: return (int) Hit::crash2; // chinese, crash 2
        case 51: case 59: return (int) Hit::ride;
        case 53: return (int) Hit::rideBell;
        default: return -1;
    }
}

juce::String noteName (int note)
{
    return juce::MidiMessage::getMidiNoteName (note, true, true, 4);
}

int noteForPiece (Piece p)
{
    static const int notes[numPieces] { 36, 38, 37, 42, 48, 45, 41, 49, 57, 51, 39, 54 };
    return notes[juce::jlimit (0, numPieces - 1, (int) p)];
}

int chokeGroup (Hit h)
{
    return h == Hit::hatClosed || h == Hit::hatPedal || h == Hit::hatOpen ? 1 : 0;
}

size_t Kit::bytes() const
{
    size_t total = 0;
    for (const auto& a : hits)
        for (const auto& s : a.samples)
            total += s.data.size() * sizeof (int16_t);
    return total;
}

int pickSample (const Articulation& a, float velocity, int lastPick, juce::Random& random, float& gain)
{
    const int n = (int) a.samples.size();
    gain = 1.0f;
    if (n == 0)
        return -1;
    const float target = juce::jlimit (0.0f, 1.0f, velocity) * a.samples.back().strength;
    int nearest = 0;
    for (int i = 1; i < n; ++i)
        if (std::abs (a.samples[(size_t) i].strength - target) < std::abs (a.samples[(size_t) nearest].strength - target))
            nearest = i;
    // The nearest and its neighbours, without the one played last.
    int candidates[3], count = 0;
    for (int i = std::max (0, nearest - 1); i <= std::min (n - 1, nearest + 1); ++i)
        if (i != lastPick)
            candidates[count++] = i;
    const int pick = count == 0 ? nearest : candidates[random.nextInt (count)];
    const float strength = a.samples[(size_t) pick].strength;
    if (strength > 0.0f)
        gain = juce::jlimit (0.25f, 2.0f, target / strength);
    return pick;
}

// --- The free kit ------------------------------------------------------------------------------

const KitSpec& drsKit()
{
    static const KitSpec spec {
        "drskit", "DRSKit 2.1 (DrumGizmo)", "Drums/DRSKit", "https://drumgizmo.org/kits/DRSKit/DRSKit2_1.zip", 2803397710,
        "CC BY 4.0: free to use in your music, also commercially; credit the kit wherever other credits are listed",
        "DRSKit by the DrumGizmo team (Lars Muldjord, Deva), kit by Jes Eiler of DRSDrums - drumgizmo.org, CC BY 4.0",
        { {
            { Hit::kick, "Kdrum_with_contact", "Kdrum_back" },
            { Hit::snare, "Snare", "Snare_top" },
            { Hit::sideStick, "Snare_rim", "Snare_top" },
            { Hit::hatClosed, "Hihat_closed_shank", "Hihat" },
            { Hit::hatPedal, "Hihat_foot", "Hihat" },
            { Hit::hatOpen, "Hihat_open", "Hihat" },
            { Hit::tom1, "Tom1", "Tom1" },
            { Hit::tom2, "Tom2", "Tom2" },
            { Hit::tom3, "Tom3", "Tom3" },
            { Hit::crash1, "Crash_left_shank", "" },
            { Hit::crash2, "Crash_right_shank", "" },
            { Hit::ride, "Ride_tip", "Ride" },
            { Hit::rideBell, "Ride_shank_bell", "Ride" },
        } },
        { "OHL", "OHR" },
        { "AmbL", "AmbR" },
    };
    return spec;
}

namespace
{
    juce::File instrumentFile (const juce::File& folder, const HitSource& s)
    {
        jassert (s.instrument != nullptr);
        return folder.getChildFile (s.instrument).getChildFile (juce::String (s.instrument) + ".xml");
    }

    struct Entry
    {
        double power = 0.0;
        juce::File file;
        int channel[Sample::stems] {}; // file channel (0-based) per stem; -1 for none
    };
} // namespace

bool isKitInstalled (const KitSpec& spec, const juce::File& folder)
{
    for (const auto& s : spec.sources)
        if (s.instrument != nullptr && ! instrumentFile (folder, s).existsAsFile())
            return false;
    return true;
}

bool isNeededEntry (const KitSpec& spec, const juce::String& path)
{
    // "DRSKit/Snare/samples/1-Snare.wav": the zip's top folder, then an instrument folder.
    const auto inside = path.replaceCharacter ('\\', '/').fromFirstOccurrenceOf ("/", false, false);
    if (inside == "README.md")
        return true;
    const auto top = inside.upToFirstOccurrenceOf ("/", false, false);
    if (top == inside)
        return false;
    for (const auto& s : spec.sources)
        if (s.instrument != nullptr && top == s.instrument)
            return true;
    return false;
}

std::unique_ptr<Kit> loadDrumGizmoKit (const KitSpec& spec, const juce::File& folder, const LoadOptions& options, juce::String& error)
{
    auto kit = std::make_unique<Kit>();
    kit->name = spec.title;
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    auto stop = [&options] { return options.shouldStop != nullptr && options.shouldStop(); };

    // First every instrument's list of hits, so progress can count files.
    std::array<std::vector<Entry>, numHits> lists;
    int totalFiles = 0;
    for (const auto& source : spec.sources)
    {
        if (source.instrument == nullptr)
            continue; // a hit the kit does not have (DRSKit: no clap, no perc)
        const auto xmlFile = instrumentFile (folder, source);
        const auto xml = juce::XmlDocument::parse (xmlFile);
        if (xml == nullptr)
        {
            error = "Missing or unreadable " + xmlFile.getFileName();
            return nullptr;
        }
        auto* samples = xml->getChildByName ("samples");
        std::vector<Entry> entries;
        for (auto* sample : (samples != nullptr ? samples : xml.get())->getChildWithTagNameIterator ("sample"))
        {
            Entry e;
            e.power = sample->getDoubleAttribute ("power");
            std::fill (std::begin (e.channel), std::end (e.channel), -1);
            const juce::String wanted[Sample::stems] { source.closeMic, spec.overheads[0], spec.overheads[1], spec.room[0], spec.room[1] };
            for (auto* audio : sample->getChildWithTagNameIterator ("audiofile"))
                for (int stem = 0; stem < Sample::stems; ++stem)
                    if (wanted[stem].isNotEmpty() && audio->getStringAttribute ("channel") == wanted[stem])
                    {
                        e.file = xmlFile.getParentDirectory().getChildFile (audio->getStringAttribute ("file"));
                        e.channel[stem] = audio->getIntAttribute ("filechannel", 1) - 1;
                    }
            if (e.file != juce::File())
                entries.push_back (e);
        }
        if (entries.empty())
        {
            error = "No hits in " + xmlFile.getFileName();
            return nullptr;
        }
        std::sort (entries.begin(), entries.end(), [] (const Entry& a, const Entry& b) { return a.power < b.power; });
        // Keep at most maxPerHit, spread from the softest to the hardest.
        if ((int) entries.size() > options.maxPerHit && options.maxPerHit > 1)
        {
            std::vector<Entry> kept;
            const int n = (int) entries.size(), m = options.maxPerHit;
            for (int i = 0; i < m; ++i)
                kept.push_back (entries[(size_t) juce::roundToInt ((double) i * (n - 1) / (m - 1))]);
            entries = std::move (kept);
        }
        totalFiles += (int) entries.size();
        lists[(size_t) source.hit] = std::move (entries);
    }

    int done = 0;
    double rate = 0.0;
    juce::AudioBuffer<float> buffer;
    for (const auto& source : spec.sources)
    {
        if (source.instrument == nullptr)
            continue; // a hit the kit does not have (DRSKit: no clap, no perc)
        auto& articulation = kit->hits[(size_t) source.hit];
        articulation.hasClose = juce::String (source.closeMic).isNotEmpty();
        for (const auto& e : lists[(size_t) source.hit])
        {
            if (stop())
            {
                error = "Stopped";
                return nullptr;
            }
            std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (e.file));
            if (reader == nullptr)
            {
                error = "Cannot read " + e.file.getFileName();
                return nullptr;
            }
            if (rate == 0.0)
                rate = reader->sampleRate;
            if (reader->sampleRate != rate)
            {
                error = e.file.getFileName() + " has another sample rate";
                return nullptr;
            }
            const int channels = (int) reader->numChannels;
            const int maxFrames = (int) (options.maxSeconds * rate);
            int frames = (int) std::min<juce::int64> (reader->lengthInSamples, maxFrames);
            buffer.setSize (channels, std::max (1, frames), false, false, true);
            reader->read (&buffer, 0, frames, 0, true, true);

            // The stems, a fade over the last second when the hit is cut short, and the tail trimmed below -80 dB.
            auto at = [&] (int stem, int i) {
                const int c = e.channel[stem];
                return c >= 0 && c < channels ? buffer.getSample (c, i) : 0.0f;
            };
            const bool cut = reader->lengthInSamples > maxFrames;
            const int fadeLength = cut ? std::min (frames, (int) rate) : 0;
            float peak = 0.0f;
            for (int stem = 0; stem < Sample::stems; ++stem)
                for (int i = 0; i < frames; ++i)
                    peak = std::max (peak, std::abs (at (stem, i)));
            int end = 0;
            for (int i = 0; i < frames; ++i)
                for (int stem = 0; stem < Sample::stems; ++stem)
                    if (std::abs (at (stem, i)) > peak * 1.0e-4f)
                        end = i + 1;
            frames = std::max (1, end);

            Sample s;
            s.frames = frames;
            s.strength = (float) std::sqrt (std::max (0.0, e.power));
            s.gain = peak > 0.0f ? peak / 32767.0f : 1.0f;
            s.data.resize ((size_t) frames * Sample::stems);
            const float scale = peak > 0.0f ? 32767.0f / peak : 0.0f;
            const int fadeFrom = cut ? frames - fadeLength : frames;
            for (int i = 0; i < frames; ++i)
            {
                float g = scale;
                if (i >= fadeFrom && fadeLength > 0)
                    g *= 0.5f + 0.5f * std::cos (juce::MathConstants<float>::pi * (float) (i - fadeFrom) / (float) fadeLength);
                if (i >= frames - 64) // no click at a trimmed end
                    g *= (float) (frames - i) / 64.0f;
                for (int stem = 0; stem < Sample::stems; ++stem)
                    s.data[(size_t) i * Sample::stems + (size_t) stem] = (int16_t) juce::jlimit (-32767, 32767, juce::roundToInt (at (stem, i) * g));
            }
            articulation.samples.push_back (std::move (s));
            if (options.progress != nullptr)
                options.progress ((float) ++done / (float) std::max (1, totalFiles));
        }
    }
    kit->sampleRate = rate > 0.0 ? rate : 44100.0;
    return kit;
}

} // namespace diesl::drums
