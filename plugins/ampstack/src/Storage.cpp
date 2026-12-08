#include "Storage.h"

#include "Tone3000.h"
#include "shared/core/LibraryFolder.h"

#include <algorithm>

namespace ampstack::storage
{

namespace
{
    // What each reference points at: the file it plays now and, for a library reference, its folder too (so a
    // pack stays in use while a preset names it, even when the keyword matches no file in it).
    juce::Array<juce::File> targets (const juce::StringArray& references)
    {
        juce::Array<juce::File> out;
        for (const auto& r : references)
        {
            if (diesl::isLibraryReference (r))
            {
                const auto folder = r.substring (1).upToFirstOccurrenceOf ("|", false, false);
                if (folder.isNotEmpty())
                    out.addIfNotAlreadyThere (diesl::libraryFolder().getChildFile (folder));
            }
            else if (! juce::File::isAbsolutePath (r))
            {
                continue; // empty, or not a path at all
            }
            if (const auto f = diesl::resolveLibraryReference (r); f != juce::File())
                out.addIfNotAlreadyThere (f);
        }
        return out;
    }

    bool inside (const juce::File& folder, const juce::Array<juce::File>& used)
    {
        for (const auto& f : used)
            if (f == folder || f.isAChildOf (folder))
                return true;
        return false;
    }

    bool removable (const juce::File& folder, const juce::Array<juce::File>& roots)
    {
        return folder.isDirectory() && folder.getChildFile (t3k::manifestName).existsAsFile()
               && roots.contains (folder.getParentDirectory());
    }
} // namespace

juce::Array<juce::File> defaultRoots()
{
    juce::Array<juce::File> roots;
    for (auto kind : { Library::Kind::amp, Library::Kind::pedal, Library::Kind::cab })
        roots.add (Library::standardFolder (kind));
    roots.add (Library::dataDirectory().getChildFile ("Amps/Bass"));
    roots.add (Library::dataDirectory().getChildFile ("Cabs/Bass"));
    roots.add (Library::dataDirectory().getChildFile ("Spaces"));
    return roots;
}

juce::StringArray referencesIn (const juce::XmlElement& state)
{
    juce::StringArray out;
    for (auto name : { "model", "pedal", "pedal2", "pedal3", "impulse", "space" })
        if (const auto value = state.getStringAttribute (name); value.isNotEmpty())
            out.addIfNotAlreadyThere (value);
    return out;
}

juce::StringArray presetReferences (const juce::File& presetDirectory)
{
    juce::StringArray out;
    for (const auto& entry : juce::RangedDirectoryIterator (presetDirectory, true, "*.ampstack", juce::File::findFiles))
        if (const auto xml = juce::XmlDocument::parse (entry.getFile()))
            for (const auto& r : referencesIn (*xml))
                out.addIfNotAlreadyThere (r);
    return out;
}

bool isUsed (const juce::File& folder, const juce::StringArray& references)
{
    return inside (folder, targets (references));
}

juce::Array<Pack> scan (const juce::StringArray& references, const juce::Array<juce::File>& roots)
{
    const auto used = targets (references);
    juce::Array<Pack> packs;
    for (const auto& root : roots)
    {
        for (const auto& folder : root.findChildFiles (juce::File::findDirectories, false))
        {
            if (! folder.getChildFile (t3k::manifestName).existsAsFile())
                continue;
            const auto tone = t3k::readManifest (folder);
            Pack pack;
            pack.folder = folder;
            pack.title = tone.title.isNotEmpty() ? tone.title : folder.getFileName();
            pack.creator = tone.creator;
            pack.toneId = tone.id;
            for (const auto& entry : juce::RangedDirectoryIterator (folder, true, "*", juce::File::findFiles))
            {
                pack.bytes += entry.getFileSize();
                if (entry.getFile().getFileName() != t3k::manifestName)
                    ++pack.files;
            }
            pack.inUse = inside (folder, used);
            packs.add (pack);
        }
    }
    std::stable_sort (packs.begin(), packs.end(), [] (const Pack& a, const Pack& b) { return a.bytes > b.bytes; });
    return packs;
}

juce::int64 totalBytes (const juce::Array<Pack>& packs)
{
    juce::int64 total = 0;
    for (const auto& p : packs)
        total += p.bytes;
    return total;
}

juce::String sizeText (juce::int64 bytes)
{
    constexpr double kb = 1024.0, mb = kb * 1024.0, gb = mb * 1024.0;
    const auto b = (double) bytes;
    if (b >= gb)
        return juce::String (b / gb, 1) + " GB";
    if (b >= mb)
        return juce::String (b / mb, 1) + " MB";
    return juce::String (juce::jmax (b > 0 ? 1 : 0, juce::roundToInt (b / kb))) + " KB";
}

juce::Result remove (const Pack& pack, const juce::Array<juce::File>& roots)
{
    if (pack.inUse)
        return juce::Result::fail ("\"" + pack.title + "\" is in use");
    if (! removable (pack.folder, roots))
        return juce::Result::fail ("\"" + pack.folder.getFullPathName() + "\" is not a TONE3000 download");
    if (! pack.folder.deleteRecursively())
        return juce::Result::fail ("Could not delete \"" + pack.folder.getFullPathName() + "\"");
    return juce::Result::ok();
}

juce::int64 removeUnused (const juce::Array<Pack>& packs, const juce::Array<juce::File>& roots)
{
    juce::int64 freed = 0;
    for (const auto& p : packs)
        if (! p.inUse && remove (p, roots).wasOk())
            freed += p.bytes;
    return freed;
}

juce::StringArray references (const Library& library, const juce::File& presetDirectory, const juce::StringArray& loaded)
{
    auto out = presetReferences (presetDirectory);
    for (const auto& r : loaded)
        out.addIfNotAlreadyThere (r);
    for (auto kind : { Library::Kind::amp, Library::Kind::pedal, Library::Kind::cab })
        for (const auto& item : library.getItems (kind))
            if (library.isFavourite (item.file))
                out.addIfNotAlreadyThere (item.file.getFullPathName());
    return out;
}

} // namespace ampstack::storage
