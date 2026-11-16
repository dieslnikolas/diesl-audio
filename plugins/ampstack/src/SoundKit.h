#pragma once

#include "Library.h"

namespace ampstack
{

// The free downloads the factory presets are built on: four amp-head captures (no cabinet inside) and three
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

inline const std::array<KitItem, 11>& soundKit()
{
    static const std::array<KitItem, 11> items { {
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
        // OpenAIR's own site (openairlib.net) is offline; the University of York still serves its files, so the
        // links go straight to each space's stereo (ORTF / XY) file.
        { "typing", Library::Kind::cab, "Spaces/Terrys Typing Room", "Terry's Typing Room (OpenAIR)",
          "small room: a tight, natural ambience", "https://webfiles.york.ac.uk/OPENAIR/IRs/terrys-typing-room/stereo/terrys_typing_ortf.wav",
          "Audiolab, University of York, Dr. Damian T. Murphy - openairlib.net, CC BY 4.0", true },
        { "stairway", Library::Kind::cab, "Spaces/Stairway York", "Stairway, University of York (OpenAIR)",
          "chamber: a bright stairwell, like an echo chamber", "https://webfiles.york.ac.uk/OPENAIR/IRs/stairway-university-york/stereo/stairwell_ortf.wav",
          "Audiolab, University of York, Simon Shelley - openairlib.net, CC BY 4.0", true },
        { "spokane", Library::Kind::cab, "Spaces/Spokane Womans Club", "Spokane Woman's Club hall (OpenAIR)",
          "hall: a lively hall, wooden floor", "https://webfiles.york.ac.uk/OPENAIR/IRs/spokane-womans-club/stereo/spokane_womans_club_ir.wav",
          "James Cadwallader - openairlib.net, CC BY 4.0", true },
        { "minster", Library::Kind::cab, "Spaces/York Minster", "York Minster (OpenAIR)",
          "big ambient space: a gothic cathedral", "https://webfiles.york.ac.uk/OPENAIR/IRs/york-minster/stereo/minster1_000_ortf_48k.wav",
          "Audiolab, University of York, Damian T. Murphy - openairlib.net, CC BY 4.0", true },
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

// --- Spaces for the Reverb's Real space mode -----------------------------------------------------

inline juce::File spacesFolder() { return Library::dataDirectory().getChildFile ("Spaces"); }

// Every IR under the Spaces folder (any depth), sorted by path.
inline juce::Array<juce::File> spaceFiles()
{
    juce::Array<juce::File> files;
    for (const auto& entry : juce::RangedDirectoryIterator (spacesFolder(), true, Library::extensionsFor (Library::Kind::cab), juce::File::findFiles))
        files.add (entry.getFile());
    files.sort();
    return files;
}

// The kit item a space file belongs to (by its folder), nullptr for a space added by hand.
inline const KitItem* kitItemForSpace (const juce::File& file)
{
    for (const auto& item : soundKit())
        if (juce::String (item.folder).startsWith ("Spaces/") && file.isAChildOf (Library::dataDirectory().getChildFile (item.folder)))
            return &item;
    return nullptr;
}

// A short name for a space: the kit item's title, or the file name for a space added by hand.
inline juce::String spaceName (const juce::File& file)
{
    if (const auto* item = kitItemForSpace (file))
        return juce::String (item->title).upToLastOccurrenceOf (" (OpenAIR)", false, false);
    return file.getFileNameWithoutExtension();
}

// The library reference a preset stores for a space: "@Spaces/<folder>|<file name>"; empty outside Spaces.
inline juce::String spaceReference (const juce::File& file)
{
    if (! file.isAChildOf (spacesFolder()))
        return {};
    return "@" + file.getParentDirectory().getRelativePathFrom (Library::dataDirectory()).replaceCharacter ('\\', '/') + "|"
           + file.getFileNameWithoutExtension();
}

} // namespace ampstack
