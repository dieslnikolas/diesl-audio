#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <map>
#include <vector>

namespace diesl
{

class EffectModule;

// A shipped block preset: the values it sets (plain values, as the knobs show them). Parameters of the block
// that are not listed go to their defaults. source groups the menu (what the preset is for: Guitar, Vox, later
// Bus, Drums, Instruments), hint is a few words on what it suits, shown next to it in the menu. A source whose
// presets have a category (the synth's styles: Ambient > Pads) becomes a submenu with one submenu per category.
struct FactoryBlockPreset
{
    const char* name;
    std::vector<std::pair<const char*, float>> values;
    const char* source = "Guitar";
    const char* hint = "";
    // A file the preset plays with, as the host stores it (AmpStack: a library reference like
    // "@Spaces/York Minster|minster1"); empty for presets that are only values.
    const char* file = "";
    const char* category = ""; // "Pads", "Bass": the submenu inside the source; empty for a flat source
};

// Menu order of the sources; anything else comes after these.
inline const juce::StringArray& blockPresetSources()
{
    static const juce::StringArray sources { "Basic", "Guitar", "Vox", "Bus", "Drums", "Instruments",
                                                     "Ambient", "Synthwave", "Lo-fi" };
    return sources;
}

// A block preset that is part of a whole-chain preset (VoxStack's "Pop lead", AmpStack's genre presets): what that
// preset sets in this block, under the chain preset's name. Not written as a file; the stacks pass them in, so a
// block loaded with a chain preset shows its name and the block can be set to any chain preset's version of it.
struct DerivedBlockPreset
{
    juce::String name, source; // "Pop lead", "VoxStack presets"
    std::map<juce::String, float> values; // may hold other blocks' values too: only this block's are used
    juce::String file;
};

// What a block's presets cover: the folder under Presets, the parameters (every id with the prefix except the
// on/off switch) and the shipped presets.
struct BlockPresetSpec
{
    juce::String folder;   // "EQ" -> Presets/EQ/Factory, Presets/EQ/User
    juce::String idPrefix; // "eq_"
    juce::String enableId; // "eq_on": not stored; loading a preset switches the block on
    std::vector<FactoryBlockPreset> factory;
    juce::StringArray paramIds; // when set, these instead of every id with idPrefix
    std::vector<DerivedBlockPreset> derived; // the chain presets' versions of this block (last in the menu)

    // Blocks that play a file (the Reverb's space): what the block plays now (stored with a saved preset,
    // compared when matching) and how to load a preset's file. Unset: presets carry values only.
    std::function<juce::String()> currentFile;
    std::function<void (const juce::String&)> loadFile;
    // Brings a preset saved before some parameters existed up to date (EffectModule::upgradeState); unset: as stored.
    std::function<void (juce::ValueTree&)> upgrade;

    // Folder from the plugin name ("Diesl EQ" -> "EQ"), prefix from the on/off id, presets from the module;
    // a module that plays a file gets currentFile / loadFile wired to it.
    static BlockPresetSpec forModule (const EffectModule&);
};

// Presets for one block of the chain, as plain XML files next to the chain presets:
//
//   Presets/<Block>/Factory  shipped presets; written when missing or changed by an update, never deleted
//   Presets/<Block>/User     your own; saving under a factory name is refused
//
// AmpStack's block pages and the standalone Diesl plugins read and write the same files, so a preset saved in
// one shows up in the other. Loading one only changes that block's parameters, nothing else in the chain.
// Message thread only (file access, parameter changes with host notification).
class BlockPresets
{
public:
    static constexpr const char* extension = ".blockpreset";

    BlockPresets (juce::AudioProcessorValueTreeState& state, BlockPresetSpec spec, juce::File presetsRoot = defaultRoot());

    static juce::File defaultRoot(); // <library>/Presets

    const BlockPresetSpec& getSpec() const { return spec; }
    juce::StringArray getFactoryNames() const { return factoryNames; }
    juce::StringArray getUserNames() const { return userNames; }
    juce::StringArray getAllNames() const; // factory by source, then user: the menu and prev / next order
    // Factory presets of one source, in menu order (category by category where it has them); the sources that
    // have presets, in menu order.
    juce::StringArray getFactoryNames (const juce::String& source) const;
    juce::StringArray getSources() const;
    // The categories of a source in the shipped order (empty for a flat source) and the presets of one of them.
    juce::StringArray getCategories (const juce::String& source) const;
    juce::StringArray getFactoryNames (const juce::String& source, const juce::String& category) const;
    juce::String sourceOf (const juce::String& name) const; // empty for user presets
    juce::String categoryOf (const juce::String& name) const; // empty for user presets and flat sources
    juce::String hintOf (const juce::String& name) const;
    bool isFactory (const juce::String& name) const
    {
        return (factoryNames.contains (name) || derivedNames.contains (name)) && ! userNames.contains (name);
    }
    juce::File getUserDirectory() const { return userDir; }
    juce::File getFactoryDirectory() const { return factoryDir; }
    juce::StringArray getParameterIds() const { return paramIds; }

    // Sets the block's parameters from the preset (and switches the block on). False if it does not exist.
    bool load (const juce::String& name);
    // Saves the block's current values as a user preset. Refuses empty and factory names.
    bool save (const juce::String& name);
    bool remove (const juce::String& name); // user presets only
    // A free user-preset name based on the given one ("Scoop" -> "Scoop (my)", "Scoop (my 2)").
    juce::String suggestUserName (const juce::String& base) const;
    // The neighbour of a preset in getAllNames(), wrapping around; the first or last one for an unknown name.
    juce::String neighbour (const juce::String& name, int delta) const;

    // Name of a preset whose values equal the block's current ones (the given name first, if it matches),
    // empty when the block has been changed away from every preset.
    juce::String findMatch (const juce::String& preferred = {}) const;

    // The parameters whose value differs from the preset's (with the block's defaults for the ones it does not name).
    juce::StringArray differences (const juce::String& name) const;

    // Writes missing factory presets and re-reads both folders.
    void refresh();

private:
    using Values = std::map<juce::String, float>; // id -> plain value
    juce::File fileIn (const juce::File& dir, const juce::String& name) const;
    bool matches (const juce::String& name) const;
    static Values read (const juce::File&, juce::String& file);

    juce::AudioProcessorValueTreeState& state;
    BlockPresetSpec spec;
    juce::File factoryDir, userDir;
    juce::StringArray paramIds, factoryNames, userNames, derivedNames;
    std::map<juce::String, Values> cache; // user entries replace factory ones of the same name
    std::map<juce::String, juce::String> files; // the preset's file, where it has one
};

} // namespace diesl
