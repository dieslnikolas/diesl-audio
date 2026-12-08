#pragma once

#include "Library.h"
#include "shared/kit/SoundKit.h"
#include "shared/modules/reverb/Spaces.h"

namespace ampstack
{

// The free downloads the factory presets are built on: amp-head captures (no cabinet inside), a drive pedal and
// cabinet IR packs, all from tone3000.com under the T3K licence (free to download and use, not to pass on, so the files
// themselves are never shipped). docs/sound-kit.md says why each one was picked (#21). Each item has its own folder
// in the library; whatever the download contains goes in there, and presets pick a file by a keyword from its name.
// Items that replaced an earlier pick got a new folder, so the old files stay untouched. The Reverb's spaces (OpenAIR,
// optional) come after them, from the Reverb itself; the bass rig is BassStack's own (its amp block's items).
// The rows, the downloads and Check are the shared Sound kit's (shared/kit).
using diesl::KitItem;
using diesl::KitItems;

namespace detail
{
    inline KitItem item (const char* id, const char* folder, const char* title, const char* usedFor, const char* url,
                         juce::StringArray keywords, bool optional = false)
    {
        KitItem k;
        k.id = id;
        k.folder = folder;
        k.type = juce::String (folder).startsWith ("Cabs/") ? KitItem::Type::ir : KitItem::Type::capture;
        k.title = title;
        k.usedFor = usedFor;
        k.url = url;
        k.keywords = std::move (keywords);
        k.optional = optional;
        return k;
    }
} // namespace detail

// The library kind an item's files are (Amps and full rigs, Pedals, Cabs and Spaces).
inline Library::Kind kindOf (const KitItem& item)
{
    return item.type == KitItem::Type::ir ? Library::Kind::cab
                                          : (item.folder.startsWith ("Pedals/") ? Library::Kind::pedal : Library::Kind::amp);
}

// The guitar rig's items, then the Reverb's spaces.
inline const KitItems& soundKit()
{
    using detail::item;
    static const KitItems items = [] {
        KitItems k {
            item ("deluxe", "Amps/Guitar/Fender Deluxe Reverb", "Fender Deluxe Reverb 1965 (amp head)", "clean, blues, Mayer clean, ambient",
                  "https://www.tone3000.com/tones/fender-deluxe-reverb-1965-hyper-accuracy-6289", { "deluxe" }),
            item ("ac30", "Amps/Guitar/Vox AC30", "Vox AC30S1 head-only 10-pack", "chime, brit pop, indie",
                  "https://www.tone3000.com/tones/ac30s1-head-only-10-pack-eq-neutral-55221", { "ac30", "vox" }),
            item ("plexi", "Amps/Guitar/Marshall 1959 Plexi", "Marshall 1959BJA plexi (amp head)", "crunch, classic rock, Green Day, lead",
                  "https://www.tone3000.com/tones/marshall-1959bja-76884", { "1959", "plexi" }),
            item ("jcm800", "Amps/Guitar/Marshall JCM800 2203", "Marshall JCM800 2203 (amp head)", "punk, alternative, grunge",
                  "https://www.tone3000.com/tones/marshall-jcm-800-2203-1071", { "2203", "jcm" }),
            item ("orange", "Amps/Guitar/Orange Rockerverb MK3", "Orange Rockerverb MK3 (amp head)", "pop punk, alternative",
                  "https://www.tone3000.com/tones/orange-rockerverb-mk3-v2-canov-arnold-1844", { "orange", "rockerverb" }),
            item ("6505", "Amps/Guitar/Peavey 6505+", "Peavey 6505+ gain range pack (amp head)", "high gain, modern punk, metal",
                  "https://www.tone3000.com/tones/6505-gain-range-pack-high-gain-29230", { "6505", "peavey" }),
            item ("ts9", "Pedals/Ibanez TS9", "Ibanez TS9 Tube Screamer", "boost in front of the high-gain amp",
                  "https://www.tone3000.com/tones/ibanez-ts9-tube-screamer-36827", { "ts9", "tube screamer" }),
            item ("bassman", "Cabs/Guitar/Fender Bassman 2x12", "1966 Fender Bassman 2x12, Jensen", "cabinet for the clean sounds",
                  "https://www.tone3000.com/tones/1966-fender-bassman-cabinet-jensen-c12na-speaker-56792", { "bassman", "c12na" }),
            item ("greenback", "Cabs/Guitar/Marshall 4x12 Greenback", "Marshall 1960TV 4x12, Greenbacks", "cabinet for the Marshalls and the AC30",
                  "https://www.tone3000.com/tones/celestion-greenback-marshall-1960tv-4x12-sm57-45022", { "greenback", "1960" }),
            item ("v30", "Cabs/Guitar/Mesa OS 4x12 V30", "Mesa Oversized 4x12, V30 (SM57 + M160)", "cabinet for the 6505, Orange and metal",
                  "https://www.tone3000.com/tones/mesa-os-4x12-ir-1612", { "v30", "mesa", "vintage 30" }),
            // One more amp and one more cab, each with its own preset; optional, the core presets do not need them.
            item ("dumble", "Amps/Guitar/Dumble ODS 102 Ford", "Dumble ODS #102 Ford (amp head)", "smooth overdrive, Mayer / Robben Ford blues",
                  "https://www.tone3000.com/tones/dumble-ods-102-ford-hyper-accuracy-30435", { "dumble" }, true),
            item ("alnicoblue", "Cabs/Guitar/Vox AC30 Alnico Blue 2x12", "Vox AC30 2x12, Alnico Blues (mix ready)", "cabinet for the AC30 chime",
                  "https://www.tone3000.com/tones/vox-ac30-mix-ready-27468", { "ac30 blue", "alnico", "mix ready", "mix-ready" }, true),
            // Electric made acoustic: a NAM capture of the Zoom AC-3 Acoustic Creator into a Boss Acoustic Singer, miked
            // (amp and speaker in the capture, so the Cab stays off). For the Acoustic - Sim presets; optional.
            item ("ac3", "Amps/Guitar/Acoustic Sim Zoom AC-3 (full rig)", "Zoom AC-3 into Boss Acoustic Singer (full rig)",
                  "acoustic guitar from an electric", "https://www.tone3000.com/tones/acoustic-guitar-26817", { "acoustic", "ac-3", "zoom" }, true),
            // Full rigs (#34): amp, cabinet and mic in one capture, so the Cab stays off. Each one is the most downloaded
            // full rig for its job (docs/sound-kit.md); optional, for the "Full Rig" presets.
            item ("superreverb", "Amps/Guitar/Fender Super Reverb 1965 (full rig)", "Fender Super Reverb 1965, 4x10 (full rig)",
                  "clean, blues, edge of breakup", "https://www.tone3000.com/tones/fender-super-reverb-1965-edge-of-breakup-a2-88775",
                  { "super reverb", "bfsr" }, true),
            item ("jcm800rig", "Amps/Guitar/Marshall JCM800 V30 (full rig)", "Marshall JCM800 + 1960 4x12 V30 (full rig)", "crunch, punk",
                  "https://www.tone3000.com/tones/marshall-jcm800-v30-1960-87735", { "jcm800 + v30", "v30 1960" }, true),
            item ("5150rig", "Amps/Guitar/Peavey 5150 Mesa 4x12 (full rig)", "Peavey 5150 + Mesa OS 4x12 (full rig)", "high gain, metal",
                  "https://www.tone3000.com/tones/full-rig-peavey-5150-mesa-4x12-32868", { "full rig peavey 5150" }, true),
        };
        diesl::addKitItems (k, diesl::spaceKitItems());
        return k;
    }();
    return items;
}

// The kit item a downloaded file (or zip) belongs to, judged by its name (diesl::kitItemForFile).
inline const KitItem* kitItemForFile (const juce::File& file) { return diesl::kitItemForFile (soundKit(), file); }

// Files of a kit item that are already in its folder (any depth).
using diesl::kitFiles;

// The kit item a space file belongs to (by its folder), nullptr for a space added by hand.
inline const KitItem* kitItemForSpace (const juce::File& file)
{
    for (const auto& item : soundKit())
        if (item.folder.startsWith ("Spaces/") && file.isAChildOf (item.directory()))
            return &item;
    return nullptr;
}

} // namespace ampstack
