#pragma once

#include "Library.h"

namespace ampstack::storage
{

// The TONE3000 downloads in the library: how much room each pack takes, which ones are in use and removing the
// rest. A pack is a folder with a tone3000.json manifest directly under one of the library folders; anything else
// (the user's own captures, the sound kit) is never listed and never removed. Reads the disk, so off the audio thread.

struct Pack
{
    juce::File folder;
    juce::String title, creator;
    int toneId = 0;
    juce::int64 bytes = 0;
    int files = 0;
    bool inUse = false;
};

// Amps, Pedals, Cabs and Spaces under the library.
juce::Array<juce::File> defaultRoots();

// The files a preset or host state points at: its "model", "pedal", "pedal2", "pedal3", "impulse" and "space"
// attributes, as stored (library references or plain paths).
juce::StringArray referencesIn (const juce::XmlElement& state);
// The same for every preset under presetDirectory (Factory and User).
juce::StringArray presetReferences (const juce::File& presetDirectory);

// What keeps a pack: a file loaded now, one a preset uses or a favourite. References may be library references
// ("@Amps/<pack>|keyword") or plain paths.
bool isUsed (const juce::File& folder, const juce::StringArray& references);

// The packs under roots, largest first, with inUse set from references.
juce::Array<Pack> scan (const juce::StringArray& references, const juce::Array<juce::File>& roots = defaultRoots());
juce::int64 totalBytes (const juce::Array<Pack>& packs);
// "820 KB", "12.4 MB", "1.2 GB".
juce::String sizeText (juce::int64 bytes);

// Deletes the pack's folder; refuses one that is in use, has no manifest or is not directly under one of roots.
juce::Result remove (const Pack& pack, const juce::Array<juce::File>& roots = defaultRoots());
// Removes every pack that is not in use; returns the bytes freed.
juce::int64 removeUnused (const juce::Array<Pack>& packs, const juce::Array<juce::File>& roots = defaultRoots());

// Everything that keeps a pack in this session: the presets, the library's favourites and the files loaded now.
juce::StringArray references (const Library& library, const juce::File& presetDirectory, const juce::StringArray& loaded);

} // namespace ampstack::storage
