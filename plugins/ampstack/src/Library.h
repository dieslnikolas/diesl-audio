#pragma once

#include <juce_core/juce_core.h>
#include <juce_data_structures/juce_data_structures.h>

namespace ampstack
{

// The model and IR collections on disk plus the per-user browsing state: watched folders,
// favourites and recently used files. The settings live in the system's per-user config folder and
// are shared by every instance of the plugin.
class Library : public juce::ChangeBroadcaster
{
public:
    enum class Kind { amp, pedal, cab };

    struct Item
    {
        juce::File file;
        juce::String name;   // file name without extension
        juce::String folder; // path relative to the watched root, for grouping and search
    };

    explicit Library (juce::File settingsFile = defaultSettingsFile());

    static juce::File defaultSettingsFile();
    static juce::File dataDirectory();
    // Music/AmpStack/Amps, .../Pedals, .../Cabs: created on first run and always watched.
    static juce::File standardFolder (Kind kind);

    // The standard folder first, then extra folders added by the user.
    juce::StringArray getFolders (Kind kind) const;
    void addFolder (Kind kind, const juce::File& folder);
    void removeFolder (Kind kind, const juce::String& path);

    // Rescans the watched folders. Cheap enough for a few thousand files.
    void rescan (Kind kind);
    const juce::Array<Item>& getItems (Kind kind) const { return kind == Kind::amp ? amps : (kind == Kind::pedal ? pedals : cabs); }

    bool isFavourite (const juce::File& f) const;
    void setFavourite (const juce::File& f, bool favourite);

    juce::StringArray getRecent (Kind kind) const;
    void markUsed (Kind kind, const juce::File& f);

    // Neighbour of current in the scanned list (wraps around); used by the prev/next arrows.
    juce::File step (Kind kind, const juce::File& current, int delta) const;

    // Plain on/off preferences from the menu (shared by every instance).
    bool getSetting (const juce::String& name, bool fallback) const { return props->getBoolValue ("setting_" + name, fallback); }
    void setSetting (const juce::String& name, bool value)
    {
        props->setValue ("setting_" + name, value);
        props->saveIfNeeded();
        sendChangeMessage();
    }

    static juce::String extensionsFor (Kind kind) { return kind == Kind::cab ? "*.wav;*.aif;*.aiff;*.flac" : "*.nam"; }

private:
    juce::String key (Kind kind, const char* what) const;
    juce::StringArray readList (const juce::String& k) const;
    void writeList (const juce::String& k, const juce::StringArray& list);
    void seedDefaults();

    std::unique_ptr<juce::PropertiesFile> props;
    juce::Array<Item> amps, pedals, cabs;
};

} // namespace ampstack
