#pragma once

#include <juce_core/juce_core.h>

#include <algorithm>

namespace diesl
{

// The user-visible library shared by AmpStack and the Diesl plugins: Music/AmpStack on every system
// (~/Music on Linux and macOS, %USERPROFILE%\Music on Windows), with Amps, Pedals, Cabs and Presets inside.
// AMPSTACK_HOME moves it elsewhere (the tests use it to stay out of the real one).
inline juce::File libraryFolder()
{
    const auto home = juce::SystemStats::getEnvironmentVariable ("AMPSTACK_HOME", {});
    if (home.isNotEmpty())
        return juce::File (home);
    return juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("AmpStack");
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

    const auto folder = reference.substring (1).upToFirstOccurrenceOf ("|", false, false);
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
