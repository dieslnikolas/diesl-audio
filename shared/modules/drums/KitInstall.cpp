#include "KitInstall.h"

namespace diesl::drums
{

juce::File kitZip (const KitSpec& spec)
{
    return kitFolder (spec).getParentDirectory().getChildFile (juce::URL (spec.url).getFileName());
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
