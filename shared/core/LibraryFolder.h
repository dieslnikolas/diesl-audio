#pragma once

#include <juce_core/juce_core.h>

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

} // namespace diesl
