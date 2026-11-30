#pragma once

#include <juce_core/juce_core.h>
#include <juce_data_structures/juce_data_structures.h>

#include <map>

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
        // A capture pack listed as one entry: its steps in order (empty for a single file); file is the first step.
        juce::Array<juce::File> steps;
        bool isPack() const { return steps.size() > 1; }
        bool contains (const juce::File& f) const { return f == file || steps.contains (f); }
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
    // What the browser lists: the scanned files, with the captures of an amp pack merged into one entry
    // ("Vox AC30S1 - 10 steps"). Pedals and IRs are listed file by file.
    const juce::Array<Item>& getEntries (Kind kind) const { return kind == Kind::amp ? ampEntries : getItems (kind); }
    static juce::Array<Item> mergePacks (const juce::Array<Item>& items);
    // The entry a file is listed under (its pack's entry for a pack step), -1 when it is not listed.
    int entryIndex (Kind kind, const juce::File& f) const;
    // The file that picking an entry loads: current when it belongs to the entry, else the step of that pack
    // played last (this session, then the recent list), else its first file.
    juce::File fileFor (Kind kind, const Item& entry, const juce::File& current) const;
    // Called when a pack step plays, so coming back to the pack returns to it.
    void rememberStep (const juce::File& f);

    bool isFavourite (const juce::File& f) const;
    void setFavourite (const juce::File& f, bool favourite);

    juce::StringArray getRecent (Kind kind) const;
    void markUsed (Kind kind, const juce::File& f);

    // Neighbour of current in the entry list (wraps around, a pack counts once); used by the prev/next arrows.
    juce::File step (Kind kind, const juce::File& current, int delta) const;

    // Plain on/off preferences from the menu (shared by every instance).
    bool getSetting (const juce::String& name, bool fallback) const { return props->getBoolValue ("setting_" + name, fallback); }
    void setSetting (const juce::String& name, bool value)
    {
        props->setValue ("setting_" + name, value);
        props->saveIfNeeded();
        sendChangeMessage();
    }
    // Plain text values (the TONE3000 key and sign-in), not announced to listeners.
    juce::String getText (const juce::String& name) const { return props->getValue ("text_" + name); }
    void setText (const juce::String& name, const juce::String& value)
    {
        props->setValue ("text_" + name, value);
        props->saveIfNeeded();
    }

    // Presets point at library files by reference, not by absolute path, so they work on every machine:
    //   "@Amps/Marshall JCM800|no cab"  = the file under that library folder whose name contains the keyword
    // (case-insensitive; with several matches an "A2-Full" / "full" variant wins). Absolute paths still work.
    // Returns an empty File when nothing matches.
    // strict = false: when no name matches the keyword, take the folder's first file rather than nothing,
    // so a preset still plays after a pack renamed its files.
    static juce::File resolve (const juce::String& reference, bool strict = false);
    static bool isReference (const juce::String& s) { return s.startsWith ("@"); }

    // A capture pack: the captures in one folder whose names carry an order ("01. Pedal Clean - Gain 1, ...",
    // "Crunch Gain 3"), sorted by it, so the Amp block's Gain can step through them. A folder is a pack when the
    // capture itself and at least one sibling have an order; captures without one are left out.
    struct Pack
    {
        juce::Array<juce::File> files;
        int index = -1; // of the capture the pack was found from
        bool isPack() const { return files.size() > 1 && index >= 0; }
    };
    static Pack findPack (const juce::File& capture);
    // The order a capture name carries: a leading number (up to 3 digits) or "Gain N"; -1 when it has none.
    static int packOrder (const juce::String& name);
    // A short name for one pack step: "04. Hair Clip - Gain 4, Treble 5" gives "Hair Clip".
    static juce::String packStepName (const juce::String& name);
    // Sorts pack steps by their order, ties by name.
    static void sortPack (juce::Array<juce::File>& files);

    // Unpacks .zip downloads found in the library folders (next to the zip, once).
    static void unpackZips (const juce::File& folder);

    // A full-rig capture has the cabinet (and mic) inside: amp + cab in one file, so the CAB block must not add a
    // second one. Judged by the NAM metadata (gear_type amp_cab, amp_pedal_cab, ...), else by the name ("full rig",
    // "+ cab", "4x12", never "no cab" or "head"). Reads only the start of the file; cached per file and date.
    static bool isFullRig (const juce::File& capture);
    // The same from a file's name alone (no metadata).
    static bool nameSaysFullRig (const juce::String& name);

    static juce::String extensionsFor (Kind kind) { return kind == Kind::cab ? "*.wav;*.aif;*.aiff;*.flac" : "*.nam"; }

private:
    juce::String key (Kind kind, const char* what) const;
    juce::StringArray readList (const juce::String& k) const;
    void writeList (const juce::String& k, const juce::StringArray& list);
    void seedDefaults();

    std::unique_ptr<juce::PropertiesFile> props;
    juce::Array<Item> amps, pedals, cabs, ampEntries;
    juce::CriticalSection stepLock;
    std::map<juce::String, juce::File> lastSteps; // pack folder -> step played last
};

} // namespace ampstack
