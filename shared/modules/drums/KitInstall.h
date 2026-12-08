#pragma once

#include "DrumKit.h"
#include "shared/kit/Download.h"

namespace diesl::drums
{

// Getting the free kit into the library: download the zip (resuming a broken download), unpack the parts the plugin
// plays, delete the zip. Runs on a worker thread; shouldStop is polled, progress gets 0..1.
using InstallCallbacks = kit::Progress;
// The download itself (resuming a broken one): shared/kit/Download.h.
using kit::downloadFile;

// Unpacks the entries the kit needs from its zip into a folder (the library's Drums folder: the zip's top folder
// lands as spec.folder).
bool unpackKit (const KitSpec&, const juce::File& zip, const juce::File& into, const InstallCallbacks&, juce::String& error);

// The kit's zip in the Drums folder (where a download goes, and where one downloaded by hand can be put).
juce::File kitZip (const KitSpec&);

} // namespace diesl::drums
