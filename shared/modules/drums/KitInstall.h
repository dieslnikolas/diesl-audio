#pragma once

#include "DrumKit.h"

namespace diesl::drums
{

// Getting the free kit into the library: download the zip (resuming a broken download), unpack the parts the plugin
// plays, delete the zip. Runs on a worker thread; shouldStop is polled, progress gets 0..1.
struct InstallCallbacks
{
    std::function<bool()> shouldStop;
    std::function<void (float)> progress;
};

// Downloads url into target through target.part, which survives a stop or a failure and is continued next time
// (HTTP Range). Done when the size is expectedBytes.
bool downloadFile (const juce::URL& url, const juce::File& target, juce::int64 expectedBytes, const InstallCallbacks&, juce::String& error);

// Unpacks the entries the kit needs from its zip into a folder (the library's Drums folder: the zip's top folder
// lands as spec.folder).
bool unpackKit (const KitSpec&, const juce::File& zip, const juce::File& into, const InstallCallbacks&, juce::String& error);

// The kit's zip in the Drums folder (where a download goes, and where one downloaded by hand can be put).
juce::File kitZip (const KitSpec&);

} // namespace diesl::drums
