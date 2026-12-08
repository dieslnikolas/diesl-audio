#pragma once

#include <juce_core/juce_core.h>

#include <algorithm>
#include <mutex>

namespace diesl
{

// The user-visible library shared by AmpStack and the Diesl plugins: Music/AmpStack on every system
// (~/Music on Linux and macOS, %USERPROFILE%\Music on Windows), with Amps, Pedals, Cabs and Presets inside
// (Amps and Cabs split into Guitar and Bass).
// AMPSTACK_HOME moves it elsewhere (the tests use it to stay out of the real one).
inline juce::File libraryFolder()
{
    const auto home = juce::SystemStats::getEnvironmentVariable ("AMPSTACK_HOME", {});
    if (home.isNotEmpty())
        return juce::File (home);
    return juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("AmpStack");
}

// Guitar amps and cabs live in Amps/Guitar and Cabs/Guitar, next to Amps/Bass and Cabs/Bass (since 2026-12-09; before
// that the guitar packs sat loose in Amps and Cabs). A folder from before ("Amps/Marshall JCM800", in presets and saved
// projects) maps to its place in Guitar.
inline juce::String libraryPath (const juce::String& folder)
{
    for (const juce::String top : { "Amps/", "Cabs/" })
        if (folder.startsWith (top))
        {
            const auto first = folder.substring (top.length()).upToFirstOccurrenceOf ("/", false, false);
            if (first.isNotEmpty() && first != "Bass" && first != "Guitar")
                return top + "Guitar/" + folder.substring (top.length());
        }
    return folder;
}

// Moves what still sits loose in Amps and Cabs (packs from before the Guitar folders) into Amps/Guitar and
// Cabs/Guitar. Once per library and process; a pack already in Guitar keeps its files, the loose copy adds what
// it lacks. Message thread (file moves).
inline void tidyLibrary (const juce::File& root)
{
    static std::mutex lock;
    static juce::StringArray done;
    {
        const std::scoped_lock l (lock);
        if (done.contains (root.getFullPathName()))
            return;
        done.add (root.getFullPathName());
    }
    for (auto top : { "Amps", "Cabs" })
    {
        const auto dir = root.getChildFile (top);
        if (! dir.isDirectory())
            continue;
        const auto guitar = dir.getChildFile ("Guitar");
        for (const auto& item : dir.findChildFiles (juce::File::findFilesAndDirectories, false))
        {
            const auto name = item.getFileName();
            if (name == "Bass" || name == "Guitar" || name.startsWith ("."))
                continue;
            guitar.createDirectory();
            const auto target = guitar.getChildFile (name);
            if (! target.exists())
            {
                item.moveFileTo (target);
                continue;
            }
            if (item.isDirectory())
                for (const auto& child : item.findChildFiles (juce::File::findFilesAndDirectories, false))
                    if (! target.getChildFile (child.getFileName()).exists())
                        child.moveFileTo (target.getChildFile (child.getFileName()));
            if (item.isDirectory() && item.findChildFiles (juce::File::findFilesAndDirectories, true).isEmpty())
                item.deleteRecursively();
        }
    }
}

inline constexpr const char* irExtensions = "*.wav;*.aif;*.aiff;*.flac";
inline constexpr const char* captureExtensions = "*.nam";

// A library reference ("@<folder inside the library>|<keyword in the file name>") as presets store files, so
// they work on any machine and pick up a download that arrives later. Anything else is a plain path.
inline bool isLibraryReference (const juce::String& s) { return s.startsWith ("@"); }

// The file a reference (or path) points at: the first file in the folder whose name contains the keyword
// (a "full" variant before a "lite" one), else, unless strict, any file in the folder. Empty when nothing fits.
inline juce::File resolveLibraryReference (const juce::String& reference, bool strict = false)
{
    if (! isLibraryReference (reference))
        return reference.isEmpty() ? juce::File() : juce::File (reference);

    const auto folder = libraryPath (reference.substring (1).upToFirstOccurrenceOf ("|", false, false));
    const auto keyword = reference.fromFirstOccurrenceOf ("|", false, false).trim().toLowerCase();
    const auto dir = libraryFolder().getChildFile (folder);
    const auto pattern = folder.startsWith ("Cabs") || folder.startsWith ("Spaces") ? irExtensions : captureExtensions;

    juce::Array<juce::File> all, matches;
    for (const auto& entry : juce::RangedDirectoryIterator (dir, true, pattern, juce::File::findFiles))
    {
        all.add (entry.getFile());
        if (keyword.isEmpty() || entry.getFile().getFileNameWithoutExtension().toLowerCase().contains (keyword))
            matches.add (entry.getFile());
    }
    if (matches.isEmpty() && ! strict)
        matches = all;
    if (matches.isEmpty())
        return {};

    std::sort (matches.begin(), matches.end(), [] (const juce::File& a, const juce::File& b) {
        auto score = [] (const juce::File& f) {
            const auto n = f.getFileName().toLowerCase();
            return (n.contains ("full") ? 0 : 1) + (n.contains ("lite") ? 2 : 0);
        };
        const int sa = score (a), sb = score (b);
        return sa != sb ? sa < sb : a.getFullPathName().compareNatural (b.getFullPathName()) < 0;
    });
    return matches.getFirst();
}

// The reference for a file inside the library ("@Spaces/York Minster|minster1"); empty outside it.
inline juce::String libraryReferenceFor (const juce::File& file)
{
    if (! file.isAChildOf (libraryFolder()))
        return {};
    return "@" + file.getParentDirectory().getRelativePathFrom (libraryFolder()).replaceCharacter ('\\', '/') + "|"
           + file.getFileNameWithoutExtension();
}

} // namespace diesl
