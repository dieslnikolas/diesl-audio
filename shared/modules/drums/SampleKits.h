#pragma once

#include "DrumKit.h"
#include "SynthKits.h"
#include "shared/kit/Download.h"

namespace diesl::drums
{

// Kits played from one-shot samples, from free packs MusicRadar's SampleRadar gives away (free to use in music, not
// to re-distribute: the plugin never ships the files, the Sound kit downloads them from MusicRadar):
//   80s Pop Drums (Cyclick Samples): four 80s drum machine kits and 32 snares through real 80s gated reverbs.
//   Drum Hardware: real machines; the plugin plays the Roland TR-8 (House) and the Jomox Airbase 99 (Techno).
struct SampleKitSpec
{
    const char* id;
    const char* title;
    const char* folder; // relative to the library; the zip's top folder lands here
    const char* url;
    juce::int64 zipBytes;
    const char* licence;
    const char* credit;
    const char* usedFor;
    juce::StringArray keep; // the zip folders unpacked (below its top folder); the rest stays in the zip
};
const SampleKitSpec& pop80Kit();
const SampleKitSpec& hardwareKit();
const std::vector<const SampleKitSpec*>& sampleKitSpecs();

inline bool isSampleKitChoice (KitChoice k)
{
    return (k >= KitChoice::pop80a && k <= KitChoice::gated80) || k == KitChoice::tr8 || k == KitChoice::airbase;
}
// The pack a sample kit comes from.
const SampleKitSpec& specFor (KitChoice);
// Where a pack lives: in the library, or below root (the tests' copy) when one is given.
juce::File sampleKitFolder (const SampleKitSpec&, const juce::File& root = {});

// Every file a pack's kits play, relative to its folder ("Drum Kits/Kit A/80PD_KitA-Kick01.wav").
juce::StringArray sampleKitFiles (const SampleKitSpec&);
bool isSampleKitInstalled (const SampleKitSpec&, const juce::File& folder);

// Reads one sample kit (on a loader thread, tens of MB): each hit one sample, its stereo split into the close stem
// (the middle) and the overheads (the sides), plus a short room made here, so Overheads and Room work as on every kit.
std::unique_ptr<Kit> loadSampleKit (KitChoice, const juce::File& folder, const std::function<bool()>& shouldStop, juce::String& error);

// Download (resuming), unpack the hits (not the loops), delete the zip. On the calling thread.
bool installSampleKit (const SampleKitSpec&, const std::function<bool()>& shouldStop, const std::function<void (float)>& progress,
                       juce::String& error);
// The zip entries installSampleKit keeps.
bool isNeededSampleEntry (const SampleKitSpec&, const juce::String& path);

} // namespace diesl::drums
