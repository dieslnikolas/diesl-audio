#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace ampstack
{

class AmpStackProcessor;

// Presets are plain XML files (*.ampstack) in the library (Music/AmpStack/Presets), so they
// can be copied, synced or put into git. A preset stores every parameter plus the model, pedal and IR
// paths; a preset without a model keeps whatever amp is loaded.
//
//   Presets/Factory  shipped presets; the plugin never overwrites or deletes them
//   Presets/User     your own; "Save" on a factory preset always becomes "save as" into User
class PresetManager : public juce::ChangeBroadcaster
{
public:
    static constexpr const char* extension = ".ampstack";

    PresetManager (AmpStackProcessor& processor, juce::File directory = defaultDirectory());

    static juce::File defaultDirectory();
    // Creates the folders, moves presets from older versions into place and writes the built-in
    // factory presets that are missing.
    void ensureFactoryPresets();

    juce::StringArray getPresetNames() const; // factory and user, sorted
    juce::StringArray getFactoryNames() const { return namesIn (factoryDir); }
    juce::StringArray getUserNames() const { return namesIn (userDir); }
    bool isFactory (const juce::String& name) const;
    juce::String getCurrentName() const { return currentName; }

    // Saves into User. Refuses a factory name, so a factory preset can never be overwritten.
    bool save (const juce::String& name);
    bool load (const juce::String& name);
    bool remove (const juce::String& name); // user presets only
    void step (int delta);
    // A free user-preset name based on the given one ("Crunch" -> "Crunch (my)", "Crunch (my 2)").
    juce::String suggestUserName (const juce::String& base) const;

    // Marks the loaded preset as edited (shown with an asterisk until it is saved again).
    void setDirty (bool d);
    bool isDirty() const { return dirty; }
    void restoreName (const juce::String& name) { currentName = name; }

    juce::File fileFor (const juce::String& name) const;
    // Subfolder the preset sits in under Factory or User ("Pop Punk", "Special", "Nikous"), empty at the top.
    juce::String groupOf (const juce::String& name) const;
    juce::File getUserDirectory() const { return userDir; }

private:
    static juce::StringArray namesIn (const juce::File& dir);
    juce::File fileIn (const juce::File& dir, const juce::String& name) const;
    void writeFactoryPresets();

    AmpStackProcessor& processor;
    juce::File directory, factoryDir, userDir;
    juce::String currentName;
    bool dirty = false;
};

} // namespace ampstack
