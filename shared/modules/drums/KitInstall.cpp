#include "KitInstall.h"

namespace diesl::drums
{

juce::File kitZip (const KitSpec& spec)
{
    return kitFolder (spec).getParentDirectory().getChildFile (juce::URL (spec.url).getFileName());
}

bool downloadFile (const juce::URL& url, const juce::File& target, juce::int64 expectedBytes, const InstallCallbacks& cb, juce::String& error)
{
    auto stop = [&cb] { return cb.shouldStop != nullptr && cb.shouldStop(); };
    const auto part = target.getSiblingFile (target.getFileName() + ".part");
    if (! target.getParentDirectory().createDirectory())
    {
        error = "Cannot create " + target.getParentDirectory().getFullPathName();
        return false;
    }
    juce::int64 have = part.existsAsFile() ? part.getSize() : 0;
    if (have > expectedBytes)
    {
        part.deleteFile();
        have = 0;
    }
    if (have < expectedBytes)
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
        juce::FileOutputStream out (part); // appends
        if (! out.openedOk())
        {
            error = "Cannot write " + part.getFullPathName();
            return false;
        }
        juce::HeapBlock<char> chunk (1 << 20);
        while (have < expectedBytes)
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
            if (cb.progress != nullptr)
                cb.progress ((float) ((double) have / (double) expectedBytes));
        }
        out.flush();
    }
    if (have != expectedBytes)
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

bool unpackKit (const KitSpec& spec, const juce::File& zipFile, const juce::File& into, const InstallCallbacks& cb, juce::String& error)
{
    juce::ZipFile zip (zipFile);
    const auto top = kitFolder (spec).getFileName() + "/";
    juce::int64 total = 0, done = 0;
    for (int i = 0; i < zip.getNumEntries(); ++i)
        if (const auto* e = zip.getEntry (i); e->filename.startsWith (top) && isNeededEntry (spec, e->filename))
            total += e->uncompressedSize;
    if (total == 0)
    {
        error = zipFile.getFileName() + " is not the " + spec.title + " zip";
        return false;
    }
    for (int i = 0; i < zip.getNumEntries(); ++i)
    {
        const auto* e = zip.getEntry (i);
        if (! e->filename.startsWith (top) || ! isNeededEntry (spec, e->filename) || e->filename.endsWith ("/"))
            continue;
        if (cb.shouldStop != nullptr && cb.shouldStop())
        {
            error = "Stopped";
            return false;
        }
        if (const auto result = zip.uncompressEntry (i, into, true); result.failed())
        {
            error = result.getErrorMessage();
            return false;
        }
        done += e->uncompressedSize;
        if (cb.progress != nullptr)
            cb.progress ((float) ((double) done / (double) total));
    }
    return true;
}

} // namespace diesl::drums
