#pragma once

#include "Library.h"

namespace ampstack
{

// The free downloads the factory presets are built on: five amp-head captures (no cabinet inside) and three
// cabinet IR packs, all from tone3000.com under the T3K licence (free to download and use, not to pass on,
// so the files themselves are never shipped). Each item has its own folder in the library; whatever the
// download contains goes in there, and presets pick a file by a keyword from its name.
struct KitItem
{
    const char* id;
    Library::Kind kind;
    const char* folder; // relative to the library: Amps/..., Cabs/...
    const char* title;
    const char* usedFor;
    const char* url;
};

inline const std::array<KitItem, 8>& soundKit()
{
    static const std::array<KitItem, 8> items { {
        { "twin", Library::Kind::amp, "Amps/Fender Twin Reverb", "Fender Twin Reverb '75 (amp head)",
          "clean, blues, indie", "https://www.tone3000.com/tones/fender-twin-reverb-75-redface-63232" },
        { "ac30", Library::Kind::amp, "Amps/Vox AC30", "Vox AC30S1 head-only 10-pack",
          "chime, brit pop, indie crunch", "https://www.tone3000.com/tones/ac30s1-head-only-10-pack-eq-neutral-55221" },
        { "jcm800", Library::Kind::amp, "Amps/Marshall JCM800", "Marshall JCM800 2203 (no cab)",
          "crunch, punk, rock, lead", "https://www.tone3000.com/tones/marshall-2203-no-cab-34593" },
        { "orange", Library::Kind::amp, "Amps/Orange Rockerverb", "Orange Rockerverb 50 (amp head)",
          "pop punk, alternative", "https://www.tone3000.com/tones/orange-rockerverb-50-standard-2497" },
        { "5150", Library::Kind::amp, "Amps/EVH 5150 III", "EVH 5150 III head-only pack",
          "high gain, modern punk, metal", "https://www.tone3000.com/tones/evh-5150-iii-head-only-pack-6086" },
        { "bassman", Library::Kind::cab, "Cabs/Fender Bassman 2x12", "1966 Fender Bassman 2x12, Jensen",
          "cabinet for the Twin and clean sounds", "https://www.tone3000.com/tones/1966-fender-bassman-cabinet-jensen-c12na-speaker-56792" },
        { "greenback", Library::Kind::cab, "Cabs/Marshall 4x12 Greenback", "Marshall 1960TV 4x12, Greenbacks",
          "cabinet for the JCM800 and AC30", "https://www.tone3000.com/tones/celestion-greenback-marshall-1960tv-4x12-sm57-45022" },
        { "v30", Library::Kind::cab, "Cabs/Mesa 4x12 V30", "Mesa Oversized 4x12, V30",
          "cabinet for the 5150, Orange and metal", "https://www.tone3000.com/tones/mesa-os-4x12-v30-sm57-sm58-at2020-stereo-room-32550" },
    } };
    return items;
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

} // namespace ampstack
