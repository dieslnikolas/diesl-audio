#pragma once

#include <juce_core/juce_core.h>

#include <functional>

namespace diesl::kit
{

// What a long job (a download, unpacking a kit) is told and tells: shouldStop is polled, progress gets 0..1.
struct Progress
{
    std::function<bool()> shouldStop;
    std::function<void (float)> progress;
};

// Downloads url into target through target.part, which survives a stop or a failure and is continued next time
// (HTTP Range). Done when the size is expectedBytes; with expectedBytes <= 0 the size the server names (or the end
// of the stream). Blocks: run it on a worker thread.
bool downloadFile (const juce::URL& url, const juce::File& target, juce::int64 expectedBytes, const Progress&, juce::String& error);

} // namespace diesl::kit
