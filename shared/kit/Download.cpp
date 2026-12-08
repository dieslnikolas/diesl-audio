#include "Download.h"

namespace diesl::kit
{

bool downloadFile (const juce::URL& url, const juce::File& target, juce::int64 expectedBytes, const Progress& cb, juce::String& error)
{
    auto stop = [&cb] { return cb.shouldStop != nullptr && cb.shouldStop(); };
    const auto part = target.getSiblingFile (target.getFileName() + ".part");
    if (! target.getParentDirectory().createDirectory())
    {
        error = "Cannot create " + target.getParentDirectory().getFullPathName();
        return false;
    }
    juce::int64 have = part.existsAsFile() ? part.getSize() : 0;
    if (expectedBytes > 0 && have > expectedBytes)
    {
        part.deleteFile();
        have = 0;
    }
    if (expectedBytes <= 0 || have < expectedBytes)
    {
        int status = 0;
        auto options = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                           .withConnectionTimeoutMs (20000)
                           .withStatusCode (&status)
                           .withExtraHeaders (have > 0 ? "Range: bytes=" + juce::String (have) + "-" : juce::String());
        auto stream = url.createInputStream (options);
        if (stream == nullptr || (status != 200 && status != 206))
        {
            error = "Download failed" + (status != 0 ? " (HTTP " + juce::String (status) + ")" : juce::String (": no connection"));
            return false;
        }
        if (status == 200 && have > 0) // the server sent the whole file: start over
        {
            part.deleteFile();
            have = 0;
        }
        // The size, when the caller does not know it: what the server says is left, plus what is here.
        if (expectedBytes <= 0)
            if (const auto left = stream->getTotalLength(); left > 0)
                expectedBytes = left + have;
        juce::FileOutputStream out (part); // appends
        if (! out.openedOk())
        {
            error = "Cannot write " + part.getFullPathName();
            return false;
        }
        juce::HeapBlock<char> chunk (1 << 20);
        while (expectedBytes <= 0 || have < expectedBytes)
        {
            if (stop())
            {
                error = "Stopped";
                return false;
            }
            const int got = stream->read (chunk, 1 << 20);
            if (got <= 0)
                break;
            if (! out.write (chunk, (size_t) got))
            {
                error = "Cannot write " + part.getFullPathName() + " (disk full?)";
                return false;
            }
            have += got;
            if (cb.progress != nullptr && expectedBytes > 0)
                cb.progress ((float) ((double) have / (double) expectedBytes));
        }
        out.flush();
    }
    if (expectedBytes > 0 ? have != expectedBytes : have == 0)
    {
        error = "The download broke off at " + juce::File::descriptionOfSizeInBytes (have) + "; Download goes on from there";
        return false;
    }
    target.deleteFile();
    if (! part.moveFileTo (target))
    {
        error = "Cannot rename " + part.getFileName();
        return false;
    }
    return true;
}

} // namespace diesl::kit
