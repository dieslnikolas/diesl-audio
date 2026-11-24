#pragma once

#include <juce_data_structures/juce_data_structures.h>

#include <map>
#include <memory>

namespace diesl
{

// Settings of a plugin that hold for every instance (not saved in a project): Low latency, the tuner's mute, asking
// before leaving a preset. One file per plugin next to AmpStack's (~/.config/DieslAudio on Linux); with
// AMPSTACK_HOME set (the tests) inside that folder instead.
inline juce::PropertiesFile& pluginSettings (const juce::String& name)
{
    static std::map<juce::String, std::unique_ptr<juce::PropertiesFile>> files;
    auto& f = files[name];
    if (f == nullptr)
    {
        juce::PropertiesFile::Options o;
        o.applicationName = name;
        o.filenameSuffix = ".settings";
        o.folderName = "DieslAudio";
        o.osxLibrarySubFolder = "Application Support";
        o.storageFormat = juce::PropertiesFile::storeAsXML;
        o.millisecondsBeforeSaving = 500;
        juce::File dir;
        if (const auto home = juce::SystemStats::getEnvironmentVariable ("AMPSTACK_HOME", {}); home.isNotEmpty())
            dir = juce::File (home);
        else
        {
           #if JUCE_LINUX || JUCE_BSD
            const auto xdg = juce::SystemStats::getEnvironmentVariable ("XDG_CONFIG_HOME", {});
            dir = (xdg.isNotEmpty() ? juce::File (xdg) : juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile (".config"))
                      .getChildFile ("DieslAudio");
           #elif JUCE_MAC
            dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Application Support").getChildFile ("Diesl Audio");
           #else
            dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Diesl Audio");
           #endif
        }
        dir.createDirectory();
        f = std::make_unique<juce::PropertiesFile> (dir.getChildFile (name + ".settings"), o);
    }
    return *f;
}

} // namespace diesl
