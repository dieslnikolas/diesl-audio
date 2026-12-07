#pragma once

#include "Library.h"
#include "shared/modules/reverb/Spaces.h"

namespace ampstack
{

// The free downloads the factory presets are built on (and BassStack's, optional here): amp-head captures (no
// cabinet inside), a drive pedal and cabinet IR packs, all from tone3000.com under the T3K licence (free to download
// and use, not to pass on, so the files themselves are never shipped). docs/sound-kit.md says why each one was picked (#21). Each item has
// its own folder in the library; whatever the download contains goes in there, and presets pick a file by a
// keyword from its name. Items that replaced an earlier pick got a new folder, so the old files stay untouched.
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

inline const std::array<KitItem, 23>& soundKit()
{
    auto space = [] (int i) {
        const auto& s = diesl::openAirSpaces()[(size_t) i];
        return KitItem { s.id, Library::Kind::cab, s.folder, s.title, s.usedFor, s.url, s.credit, true };
    };
    static const std::array<KitItem, 23> items { {
        { "deluxe", Library::Kind::amp, "Amps/Fender Deluxe Reverb", "Fender Deluxe Reverb 1965 (amp head)",
          "clean, blues, Mayer clean, ambient", "https://www.tone3000.com/tones/fender-deluxe-reverb-1965-hyper-accuracy-6289" },
        { "ac30", Library::Kind::amp, "Amps/Vox AC30", "Vox AC30S1 head-only 10-pack",
          "chime, brit pop, indie", "https://www.tone3000.com/tones/ac30s1-head-only-10-pack-eq-neutral-55221" },
        { "plexi", Library::Kind::amp, "Amps/Marshall 1959 Plexi", "Marshall 1959BJA plexi (amp head)",
          "crunch, classic rock, Green Day, lead", "https://www.tone3000.com/tones/marshall-1959bja-76884" },
        { "jcm800", Library::Kind::amp, "Amps/Marshall JCM800 2203", "Marshall JCM800 2203 (amp head)",
          "punk, alternative, grunge", "https://www.tone3000.com/tones/marshall-jcm-800-2203-1071" },
        { "orange", Library::Kind::amp, "Amps/Orange Rockerverb MK3", "Orange Rockerverb MK3 (amp head)",
          "pop punk, alternative", "https://www.tone3000.com/tones/orange-rockerverb-mk3-v2-canov-arnold-1844" },
        { "6505", Library::Kind::amp, "Amps/Peavey 6505+", "Peavey 6505+ gain range pack (amp head)",
          "high gain, modern punk, metal", "https://www.tone3000.com/tones/6505-gain-range-pack-high-gain-29230" },
        { "ts9", Library::Kind::pedal, "Pedals/Ibanez TS9", "Ibanez TS9 Tube Screamer",
          "boost in front of the high-gain amp", "https://www.tone3000.com/tones/ibanez-ts9-tube-screamer-36827" },
        { "bassman", Library::Kind::cab, "Cabs/Fender Bassman 2x12", "1966 Fender Bassman 2x12, Jensen",
          "cabinet for the clean sounds", "https://www.tone3000.com/tones/1966-fender-bassman-cabinet-jensen-c12na-speaker-56792" },
        { "greenback", Library::Kind::cab, "Cabs/Marshall 4x12 Greenback", "Marshall 1960TV 4x12, Greenbacks",
          "cabinet for the Marshalls and the AC30", "https://www.tone3000.com/tones/celestion-greenback-marshall-1960tv-4x12-sm57-45022" },
        { "v30", Library::Kind::cab, "Cabs/Mesa OS 4x12 V30", "Mesa Oversized 4x12, V30 (SM57 + M160)",
          "cabinet for the 6505, Orange and metal", "https://www.tone3000.com/tones/mesa-os-4x12-ir-1612" },
        // One more amp and one more cab, each with its own preset; optional, the core presets do not need them.
        { "dumble", Library::Kind::amp, "Amps/Dumble ODS 102 Ford", "Dumble ODS #102 Ford (amp head)",
          "smooth overdrive, Mayer / Robben Ford blues", "https://www.tone3000.com/tones/dumble-ods-102-ford-hyper-accuracy-30435",
          nullptr, true },
        { "alnicoblue", Library::Kind::cab, "Cabs/Vox AC30 Alnico Blue 2x12", "Vox AC30 2x12, Alnico Blues (mix ready)",
          "cabinet for the AC30 chime", "https://www.tone3000.com/tones/vox-ac30-mix-ready-27468", nullptr, true },
        // Electric made acoustic: a NAM capture of the Zoom AC-3 Acoustic Creator into a Boss Acoustic Singer, miked
        // (amp and speaker in the capture, so the Cab stays off). For the Acoustic - Sim presets; optional.
        { "ac3", Library::Kind::amp, "Amps/Acoustic Sim Zoom AC-3 (full rig)", "Zoom AC-3 into Boss Acoustic Singer (full rig)",
          "acoustic guitar from an electric", "https://www.tone3000.com/tones/acoustic-guitar-26817", nullptr, true },
        // Full rigs (#34): amp, cabinet and mic in one capture, so the Cab stays off. Each one is the most downloaded
        // full rig for its job (docs/sound-kit.md); optional, for the "Full Rig" presets.
        { "superreverb", Library::Kind::amp, "Amps/Fender Super Reverb 1965 (full rig)", "Fender Super Reverb 1965, 4x10 (full rig)",
          "clean, blues, edge of breakup", "https://www.tone3000.com/tones/fender-super-reverb-1965-edge-of-breakup-a2-88775", nullptr, true },
        { "jcm800rig", Library::Kind::amp, "Amps/Marshall JCM800 V30 (full rig)", "Marshall JCM800 + 1960 4x12 V30 (full rig)",
          "crunch, punk", "https://www.tone3000.com/tones/marshall-jcm800-v30-1960-87735", nullptr, true },
        { "5150rig", Library::Kind::amp, "Amps/Peavey 5150 Mesa 4x12 (full rig)", "Peavey 5150 + Mesa OS 4x12 (full rig)",
          "high gain, metal", "https://www.tone3000.com/tones/full-rig-peavey-5150-mesa-4x12-32868", nullptr, true },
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
// onto the item's own row is the sure way, this is the guess for a drop anywhere else. A full-rig row's keywords
// are whole phrases from its tone, and they win over the amp and cab rows the same name also hits ("Full Rig
// Peavey 5150 ... Mesa OS" is the 5150 full rig, not the 6505+ head or the Mesa cab).
// An amp keyword on an IR (or a cab keyword on a capture) does not count, so "VOX AC30 BLUE 1.wav" is the
// Alnico Blue cab, not the AC30 amp.
inline const KitItem* kitItemForFile (const juce::File& file)
{
    static const std::pair<const char*, juce::StringArray> keywords[] {
        { "deluxe", { "deluxe" } },
        { "ac30", { "ac30", "vox" } },
        { "plexi", { "1959", "plexi" } },
        { "jcm800", { "2203", "jcm" } },
        { "orange", { "orange", "rockerverb" } },
        { "6505", { "6505", "peavey" } },
        { "ts9", { "ts9", "tube screamer" } },
        { "bassman", { "bassman", "c12na" } },
        { "greenback", { "greenback", "1960" } },
        { "v30", { "v30", "mesa", "vintage 30" } },
        { "dumble", { "dumble" } },
        { "alnicoblue", { "ac30 blue", "alnico", "mix ready", "mix-ready" } },
        { "ac3", { "acoustic", "ac-3", "zoom" } },
        { "superreverb", { "super reverb", "bfsr" } },
        { "jcm800rig", { "jcm800 + v30", "v30 1960" } },
        { "5150rig", { "full rig peavey 5150" } },
        { "svt", { "svt-cl", "svt cl" } },
        { "sansamp", { "sansamp" } },
        { "bass810", { "8x10", "810" } },
        { "typing", { "terrys_typing" } },
        { "stairway", { "stairwell", "stairway" } },
        { "spokane", { "spokane" } },
        { "minster", { "minster" } },
    };
    const auto name = file.getFileName().toLowerCase();
    const auto ext = file.getFileExtension().toLowerCase();
    const bool isIr = ext == ".wav" || ext == ".aif" || ext == ".aiff" || ext == ".flac";
    const bool isCapture = ext == ".nam";
    juce::Array<const KitItem*> matches;
    for (const auto& [id, words] : keywords)
        for (const auto& w : words)
            if (name.contains (w))
            {
                for (const auto& item : soundKit())
                    if (juce::String (item.id) == id
                        && ! (isIr && item.kind != Library::Kind::cab) && ! (isCapture && item.kind == Library::Kind::cab))
                        matches.addIfNotAlreadyThere (&item);
                break;
            }
    auto isFullRigRow = [] (const KitItem* item) { return juce::String (item->folder).endsWith ("(full rig)"); };
    if (std::any_of (matches.begin(), matches.end(), isFullRigRow))
        matches.removeIf ([&] (const KitItem* item) { return ! isFullRigRow (item); });
    const KitItem* found = matches.size() == 1 ? matches.getFirst() : nullptr;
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
