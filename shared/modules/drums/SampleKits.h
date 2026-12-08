#pragma once

#include "DrumKit.h"
#include "SynthKits.h"
#include "shared/kit/Download.h"

namespace diesl::drums
{

// Kits played from one-shot samples: the free "80s Pop Drums" pack (Cyclick Samples, given away by MusicRadar's
// SampleRadar), four drum machine kits and 32 snares through real 80s gated reverbs. Free to use in music, not to
// re-distribute: the plugin never ships the files, the Sound kit downloads them from MusicRadar.
struct SampleKitSpec
{
    const char* id;
    const char* title;
    const char* folder; // relative to the library; the zip's top folder lands here
    const char* url;
    juce::int64 zipBytes;
    const char* licence;
    const char* credit;
};
const SampleKitSpec& pop80Kit();

inline bool isSampleKitChoice (KitChoice k) { return k >= KitChoice::pop80a && k <= KitChoice::gated80; }
inline juce::File sampleKitFolder() { return libraryFolder().getChildFile (pop80Kit().folder); }

// Every file the sample kits play, relative to the kit folder ("Drum Kits/Kit A/80PD_KitA-Kick01.wav").
juce::StringArray sampleKitFiles();
bool isSampleKitInstalled (const juce::File& folder);

// Reads one sample kit (on a loader thread, about 30 MB): each hit one sample, its stereo split into the close stem
// (the middle) and the overheads (the sides), plus a short room made here, so Overheads and Room work as on every kit.
std::unique_ptr<Kit> loadSampleKit (KitChoice, const juce::File& folder, const std::function<bool()>& shouldStop, juce::String& error);

// Download (resuming), unpack the kits and the gated snares (not the loops), delete the zip. On the calling thread.
bool installSampleKit (const std::function<bool()>& shouldStop, const std::function<void (float)>& progress, juce::String& error);
// The zip entries installSampleKit keeps.
bool isNeededSampleEntry (const juce::String& path);

} // namespace diesl::drums
