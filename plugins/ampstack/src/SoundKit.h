#pragma once

#include "Library.h"
#include "shared/modules/reverb/Spaces.h"

namespace ampstack
{

// The free downloads the factory presets are built on (and BassStack's, optional here): four amp-head captures (no cabinet inside) and three
// cabinet IR packs, all from tone3000.com under the T3K licence (free to download and use, not to pass on,
// so the files themselves are never shipped). Each item has its own folder in the library; whatever the
// download contains goes in there, and presets pick a file by a keyword from its name.
// The spaces for the Reverb's Real space mode come after them: stereo impulse responses from the OpenAIR library
// (University of York, CC BY 4.0, so each one names its authors wherever it is chosen). They are optional: the
// kit counts as complete without them.
struct KitItem
{
    const char* id;
    Library::Kind kind;
    const char* folder; // relative to the library: Amps/..., Cabs/..., Spaces/...
    const char* title;
    const char* usedFor;
    const char* url;
    const char* credit = nullptr; // authors and licence, for downloads that must be credited
    bool optional = false;
};

inline const std::array<KitItem, 15>& soundKit()
{
    auto space = [] (int i) {
        const auto& s = diesl::openAirSpaces()[(size_t) i];
        return KitItem { s.id, Library::Kind::cab, s.folder, s.title, s.usedFor, s.url, s.credit, true };
    };
    static const std::array<KitItem, 15> items { {
        { "ac30", Library::Kind::amp, "Amps/Vox AC30", "Vox AC30S1 head-only 10-pack",
          "clean, chime, brit pop, indie crunch", "https://www.tone3000.com/tones/ac30s1-head-only-10-pack-eq-neutral-55221" },
        { "jcm800", Library::Kind::amp, "Amps/Marshall JCM800", "Marshall JCM800 2203 (no cab)",
          "crunch, punk, rock, lead", "https://www.tone3000.com/tones/marshall-2203-no-cab-34593" },
        { "orange", Library::Kind::amp, "Amps/Orange Rockerverb", "Orange Rockerverb 50 (amp head)",
          "pop punk, alternative", "https://www.tone3000.com/tones/orange-rockerverb-50-standard-2497" },
        { "5150", Library::Kind::amp, "Amps/EVH 5150 III", "EVH 5150 III head-only pack",
          "high gain, modern punk, metal", "https://www.tone3000.com/tones/evh-5150-iii-head-only-pack-6086" },
        { "bassman", Library::Kind::cab, "Cabs/Fender Bassman 2x12", "1966 Fender Bassman 2x12, Jensen",
          "cabinet for the clean sounds", "https://www.tone3000.com/tones/1966-fender-bassman-cabinet-jensen-c12na-speaker-56792" },
        { "greenback", Library::Kind::cab, "Cabs/Marshall 4x12 Greenback", "Marshall 1960TV 4x12, Greenbacks",
          "cabinet for the JCM800 and AC30", "https://www.tone3000.com/tones/celestion-greenback-marshall-1960tv-4x12-sm57-45022" },
        { "v30", Library::Kind::cab, "Cabs/Mesa 4x12 V30", "Mesa Oversized 4x12, V30",
          "cabinet for the 5150, Orange and metal", "https://www.tone3000.com/tones/mesa-os-4x12-v30-sm57-sm58-at2020-stereo-room-32550" },
        // Electric made acoustic: a NAM capture of the Zoom AC-3 Acoustic Creator into a Boss Acoustic Singer, miked
        // (amp and speaker in the capture, so the Cab stays off). For the Acoustic - Sim presets; optional.
        { "ac3", Library::Kind::amp, "Amps/Acoustic Sim Zoom AC-3 (full rig)", "Zoom AC-3 into Boss Acoustic Singer (full rig)",
          "acoustic guitar from an electric", "https://www.tone3000.com/tones/acoustic-guitar-26817", nullptr, true },
        // BassStack's rig: bass amp captures (no cab inside) and bass cab IRs, under Amps/Bass and Cabs/Bass. Optional
        // here: AmpStack's presets do not use them.
        { "svt", Library::Kind::amp, "Amps/Bass/Ampeg SVT-CL", "Ampeg SVT-CL bass head (no cab)",
          "BassStack: clean to warm bass amp", "https://www.tone3000.com/tones/ampeg-svt-cl-bass-head-45809", nullptr, true },
        { "sansamp", Library::Kind::amp, "Amps/Bass/SansAmp Bass Driver", "Tech 21 SansAmp Bass Driver V2 (no cab)",
          "BassStack: punk grit, the classic DI", "https://www.tone3000.com/tones/tech-21-sansamp-driver-v2-34206", nullptr, true },
        { "bass810", Library::Kind::cab, "Cabs/Bass/Ampeg 8x10", "Ampeg 8x10 bass cab IRs",
          "BassStack: the bass cabinet", "https://www.tone3000.com/tones/ampeg-8x10-irs-2106", nullptr, true },
        // The Reverb's spaces (shared/modules/reverb/Spaces.h), optional.
        space (0), space (1), space (2), space (3),
    } };
    return items;
}

// The kit item a downloaded file (or zip) belongs to, judged by its name; nullptr when no item or more than one
// matches. Captures inside packs often do not name the amp (the AC30 pack: "02. Historic Chime ..."), so a drop
// onto the item's own row is the sure way, this is the guess for a drop anywhere else.
inline const KitItem* kitItemForFile (const juce::File& file)
{
    static const std::pair<const char*, juce::StringArray> keywords[] {
        { "ac30", { "ac30", "vox" } },
        { "jcm800", { "2203", "jcm" } },
        { "orange", { "orange", "rockerverb" } },
        { "5150", { "5150", "evh" } },
        { "bassman", { "bassman", "c12na" } },
        { "greenback", { "greenback", "1960" } },
        { "v30", { "v30", "mesa", "vintage 30" } },
        { "ac3", { "acoustic", "ac-3", "zoom" } },
        { "svt", { "svt-cl", "svt cl" } },
        { "sansamp", { "sansamp" } },
        { "bass810", { "8x10", "810" } },
        { "typing", { "terrys_typing" } },
        { "stairway", { "stairwell", "stairway" } },
        { "spokane", { "spokane" } },
        { "minster", { "minster" } },
    };
    const auto name = file.getFileName().toLowerCase();
    const KitItem* found = nullptr;
    for (const auto& [id, words] : keywords)
        for (const auto& w : words)
            if (name.contains (w))
            {
                for (const auto& item : soundKit())
                    if (juce::String (item.id) == id)
                    {
                        if (found != nullptr && found != &item)
                            return nullptr;
                        found = &item;
                    }
                break;
            }
    if (found == nullptr)
        return nullptr;
    // An amp keyword on an IR (or the other way round) is not this item.
    const auto ext = file.getFileExtension().toLowerCase();
    const bool isIr = ext == ".wav" || ext == ".aif" || ext == ".aiff" || ext == ".flac";
    const bool isCapture = ext == ".nam";
    if ((isIr && found->kind != Library::Kind::cab) || (isCapture && found->kind == Library::Kind::cab))
        return nullptr;
    return found;
}

// Files of a kit item that are already in its folder (any depth).
inline juce::Array<juce::File> kitFiles (const KitItem& item)
{
    juce::Array<juce::File> files;
    const auto dir = Library::dataDirectory().getChildFile (item.folder);
    for (const auto& entry : juce::RangedDirectoryIterator (dir, true, Library::extensionsFor (item.kind), juce::File::findFiles))
        files.add (entry.getFile());
    return files;
}

// --- Spaces for the Reverb's Real space mode: shared/modules/reverb/Spaces.h -------------------------

// The kit item a space file belongs to (by its folder), nullptr for a space added by hand.
inline const KitItem* kitItemForSpace (const juce::File& file)
{
    for (const auto& item : soundKit())
        if (juce::String (item.folder).startsWith ("Spaces/") && file.isAChildOf (Library::dataDirectory().getChildFile (item.folder)))
            return &item;
    return nullptr;
}

} // namespace ampstack
