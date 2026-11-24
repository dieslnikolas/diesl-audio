#pragma once

#include "shared/core/LibraryFolder.h"

#include <array>

namespace diesl
{

// The measured spaces for the Reverb's Real space mode: stereo impulse responses from the OpenAIR library
// (University of York, CC BY 4.0, so each one names its authors wherever it is chosen). openairlib.net itself is
// offline; the University of York still serves the files, so the links go straight to each stereo file. They
// live in the library's Spaces folder, one folder each; any other stereo IR put there works too.
struct OpenAirSpace
{
    const char* id;
    const char* folder; // relative to the library
    const char* title;
    const char* usedFor;
    const char* url;
    const char* credit;
};

inline const std::array<OpenAirSpace, 4>& openAirSpaces()
{
    static const std::array<OpenAirSpace, 4> spaces { {
        { "typing", "Spaces/Terrys Typing Room", "Terry's Typing Room (OpenAIR)", "small room: a tight, natural ambience",
          "https://webfiles.york.ac.uk/OPENAIR/IRs/terrys-typing-room/stereo/terrys_typing_ortf.wav",
          "Audiolab, University of York, Dr. Damian T. Murphy - openairlib.net, CC BY 4.0" },
        { "stairway", "Spaces/Stairway York", "Stairway, University of York (OpenAIR)", "chamber: a bright stairwell, like an echo chamber",
          "https://webfiles.york.ac.uk/OPENAIR/IRs/stairway-university-york/stereo/stairwell_ortf.wav",
          "Audiolab, University of York, Simon Shelley - openairlib.net, CC BY 4.0" },
        { "spokane", "Spaces/Spokane Womans Club", "Spokane Woman's Club hall (OpenAIR)", "hall: a lively hall, wooden floor",
          "https://webfiles.york.ac.uk/OPENAIR/IRs/spokane-womans-club/stereo/spokane_womans_club_ir.wav",
          "James Cadwallader - openairlib.net, CC BY 4.0" },
        { "minster", "Spaces/York Minster", "York Minster (OpenAIR)", "big ambient space: a gothic cathedral",
          "https://webfiles.york.ac.uk/OPENAIR/IRs/york-minster/stereo/minster1_000_ortf_48k.wav",
          "Audiolab, University of York, Damian T. Murphy - openairlib.net, CC BY 4.0" },
    } };
    return spaces;
}

inline juce::File spacesFolder() { return libraryFolder().getChildFile ("Spaces"); }

// Every IR under the Spaces folder (any depth), sorted by path.
inline juce::Array<juce::File> spaceFiles()
{
    juce::Array<juce::File> files;
    for (const auto& entry : juce::RangedDirectoryIterator (spacesFolder(), true, irExtensions, juce::File::findFiles))
        files.add (entry.getFile());
    files.sort();
    return files;
}

// The OpenAIR space a file belongs to (by its folder), nullptr for a space added by hand.
inline const OpenAirSpace* openAirSpaceFor (const juce::File& file)
{
    for (const auto& s : openAirSpaces())
        if (file.isAChildOf (libraryFolder().getChildFile (s.folder)))
            return &s;
    return nullptr;
}

// A short name for a space: its title, or the file name for a space added by hand.
inline juce::String spaceName (const juce::File& file)
{
    if (const auto* s = openAirSpaceFor (file))
        return juce::String (s->title).upToLastOccurrenceOf (" (OpenAIR)", false, false);
    return file.getFileNameWithoutExtension();
}

// The library reference a preset stores for a space: "@Spaces/<folder>|<file name>"; empty outside Spaces.
inline juce::String spaceReference (const juce::File& file)
{
    return file.isAChildOf (spacesFolder()) ? libraryReferenceFor (file) : juce::String();
}

} // namespace diesl
