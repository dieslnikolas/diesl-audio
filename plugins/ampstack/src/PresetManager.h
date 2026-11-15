#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace ampstack
{

class AmpStackProcessor;

// Presets are plain XML files (*.ampstack) in ~/.local/share/DieslAudio/AmpStack/Presets, so they
// can be copied, synced or put into git. A preset stores every parameter plus the model and IR paths;
// a preset without a model keeps whatever amp is loaded.
class PresetManager : public juce::ChangeBroadcaster
{
public:
    static constexpr const char* extension = ".ampstack";

    PresetManager (AmpStackProcessor& processor, juce::File directory = defaultDirectory());

    static juce::File defaultDirectory();
    // Creates the preset folder with the factory presets on first run.
    void ensureFactoryPresets();

    juce::StringArray getPresetNames() const;
    juce::String getCurrentName() const { return currentName; }

    bool save (const juce::String& name);
    bool load (const juce::String& name);
    bool remove (const juce::String& name);
    void step (int delta);

    // Marks the loaded preset as edited (shown with an asterisk until it is saved again).
    void setDirty (bool d);
    bool isDirty() const { return dirty; }
    void restoreName (const juce::String& name) { currentName = name; }

    juce::File fileFor (const juce::String& name) const;

private:
    void writeFactoryPresets();

    AmpStackProcessor& processor;
    juce::File directory;
    juce::String currentName;
    bool dirty = false;
};

} // namespace ampstack
