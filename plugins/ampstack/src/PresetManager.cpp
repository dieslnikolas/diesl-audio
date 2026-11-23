#include "PresetManager.h"

#include "Library.h"
#include "Parameters.h"
#include "PluginProcessor.h"

namespace ampstack
{

juce::File PresetManager::defaultDirectory() { return Library::dataDirectory().getChildFile ("Presets"); }

PresetManager::PresetManager (AmpStackProcessor& p, juce::File dir)
    : processor (p), directory (std::move (dir)),
      factoryDir (directory.getChildFile ("Factory")), userDir (directory.getChildFile ("User"))
{
}

void PresetManager::ensureFactoryPresets()
{
   #if JUCE_LINUX || JUCE_BSD
    // Up to 0.2 the presets lived in ~/.local/share/DieslAudio/AmpStack/Presets; they now sit in the
    // library next to the amps and cabs. Move them over once.
    if (juce::SystemStats::getEnvironmentVariable ("AMPSTACK_HOME", {}).isEmpty() && ! directory.exists())
    {
        const auto old = juce::File::getSpecialLocation (juce::File::userHomeDirectory)
                             .getChildFile (".local/share/DieslAudio/AmpStack/Presets");
        if (old.isDirectory())
        {
            directory.getParentDirectory().createDirectory();
            if (! old.moveFileTo (directory))
                old.copyDirectoryTo (directory);
        }
    }
   #endif

    factoryDir.createDirectory();
    userDir.createDirectory();
    writeFactoryPresets();

    // Versions before the Factory/User split kept everything in one folder. A file whose name is a
    // factory preset is an old copy of it; anything else was saved by the user.
    for (const auto& f : directory.findChildFiles (juce::File::findFiles, false, juce::String ("*") + extension))
    {
        if (fileIn (factoryDir, f.getFileNameWithoutExtension()).existsAsFile())
            f.deleteFile();
        else
            f.moveFileTo (userDir.getChildFile (f.getFileName()));
    }
}

// Presets may sit in subfolders (Factory/Pop Punk/..., User/Nikous/...); a name is unique per root.
juce::File PresetManager::fileIn (const juce::File& dir, const juce::String& name) const
{
    const auto fileName = juce::File::createLegalFileName (name) + extension;
    const auto direct = dir.getChildFile (fileName);
    if (direct.existsAsFile())
        return direct;
    for (const auto& f : dir.findChildFiles (juce::File::findFiles, true, fileName))
        return f;
    return direct;
}

juce::String PresetManager::groupOf (const juce::String& name) const
{
    for (const auto& root : { userDir, factoryDir })
    {
        const auto f = fileIn (root, name);
        if (f.existsAsFile())
            return f.getParentDirectory() == root ? juce::String() : f.getParentDirectory().getRelativePathFrom (root);
    }
    return {};
}

juce::File PresetManager::fileFor (const juce::String& name) const
{
    const auto user = fileIn (userDir, name);
    return user.existsAsFile() ? user : fileIn (factoryDir, name);
}

bool PresetManager::isFactory (const juce::String& name) const
{
    return fileIn (factoryDir, name).existsAsFile() && ! fileIn (userDir, name).existsAsFile();
}

juce::StringArray PresetManager::namesIn (const juce::File& dir)
{
    juce::StringArray names;
    for (const auto& f : dir.findChildFiles (juce::File::findFiles, true, juce::String ("*") + extension))
        names.add (f.getFileNameWithoutExtension());
    names.sortNatural();
    return names;
}

juce::StringArray PresetManager::getPresetNames() const
{
    auto names = getFactoryNames();
    names.addArray (getUserNames());
    names.removeDuplicates (false);
    names.sortNatural();
    return names;
}

juce::String PresetManager::suggestUserName (const juce::String& base) const
{
    const auto root = base.trim().isEmpty() ? juce::String ("My preset") : base.trim();
    for (int n = 1;; ++n)
    {
        const auto candidate = root + (n == 1 ? " (my)" : " (my " + juce::String (n) + ")");
        if (! fileIn (factoryDir, candidate).existsAsFile() && ! fileIn (userDir, candidate).existsAsFile())
            return candidate;
    }
}

bool PresetManager::save (const juce::String& name)
{
    const auto clean = name.trim();
    if (clean.isEmpty() || fileIn (factoryDir, clean).existsAsFile())
        return false;
    auto xml = processor.createStateXml (true);
    if (! xml->writeTo (fileIn (userDir, clean)))
        return false;
    currentName = clean;
    processor.markPresetClean();
    dirty = false;
    sendChangeMessage();
    return true;
}

bool PresetManager::load (const juce::String& name)
{
    auto xml = juce::XmlDocument::parse (fileFor (name));
    if (xml == nullptr)
        return false;
    processor.applyStateXml (*xml, true);
    currentName = name;
    dirty = false;
    sendChangeMessage();
    return true;
}

bool PresetManager::remove (const juce::String& name)
{
    if (! fileIn (userDir, name).deleteFile())
        return false;
    if (currentName == name)
        currentName = {};
    sendChangeMessage();
    return true;
}

void PresetManager::step (int delta)
{
    const auto names = getPresetNames();
    if (names.isEmpty())
        return;
    int index = names.indexOf (currentName);
    index = index < 0 ? (delta > 0 ? 0 : names.size() - 1) : (index + delta + names.size()) % names.size();
    load (names[index]);
}

void PresetManager::setDirty (bool d)
{
    if (dirty == d)
        return;
    dirty = d;
    sendChangeMessage();
}

void PresetManager::writeFactoryPresets()
{
    // Chain settings only: they keep whatever amp, pedal and cab are loaded.
    struct Factory
    {
        const char* name;
        std::vector<std::pair<const char*, float>> values;
    };

    const std::vector<Factory> factory {
        { "General - Clean Stereo", { { ids::gateOn, 1 }, { ids::gateThreshold, -70 }, { ids::compOn, 1 }, { ids::compThreshold, -26 },
                            { ids::compRatio, 3 }, { ids::dblOn, 1 }, { ids::dblMix, 0.55f }, { ids::dblSpread, 18 } } },
        { "General - Tight Rhythm Double", { { ids::gateOn, 1 }, { ids::gateThreshold, -55 }, { ids::gateRelease, 40 }, { ids::eqOn, 1 },
                                   { ids::eqLowCut, 90 }, { ids::eqMid1, -2.5f }, { ids::eqMid1Freq, 400 }, { ids::eqHighCut, 9000 },
                                   { ids::dblOn, 1 }, { ids::dblMix, 1 }, { ids::dblSpread, 12 }, { ids::dblHumanize, 0.35f } } },
        { "General - Lead Mono", { { ids::gateOn, 1 }, { ids::gateThreshold, -62 }, { ids::compOn, 1 }, { ids::compThreshold, -20 },
                         { ids::compRatio, 4 }, { ids::eqMid2, 2 }, { ids::eqMid2Freq, 1600 }, { ids::dblOn, 0 } } },
        { "General - Octave Down Fuzz", { { ids::pitchOn, 1 }, { ids::shiftSemitones, -12 }, { ids::shiftMix, 0.5f },
                                { ids::pitchTone, 20000 }, { ids::gateOn, 1 } } },
        { "General - Guitar + Bass", { { ids::pitchOn, 1 }, { ids::shiftSemitones, -12 }, { ids::shiftMix, 0.4f }, { ids::pitchTone, 450 },
                             { ids::dblOn, 1 }, { ids::dblMix, 0.6f }, { ids::gateOn, 1 } } },
        { "General - Drop D Shift", { { ids::pitchOn, 1 }, { ids::shiftSemitones, -2 }, { ids::shiftMix, 1 }, { ids::pitchTone, 20000 } } },
    };

    // Chain-only presets (chain="1"): the listed values, the other chain settings at their defaults, and
    // the amp, pedal, cab and levels as they are (see applyStateXml). Rewritten whenever they differ, so an
    // older copy (before 0.4 they carried a whole state with the cab off) is replaced.
    const auto special = factoryDir.getChildFile ("Special");
    special.createDirectory();
    // Before 0.3 these sat loose in Factory under their short names.
    for (auto old : { "General - Clean Stereo", "Tight Rhythm Double", "Lead Mono", "Octave Down Fuzz", "Guitar + Bass", "Drop D Shift" })
        factoryDir.getChildFile (juce::String (old) + extension).deleteFile();

    for (const auto& preset : factory)
    {
        juce::XmlElement xml (processor.getState().state.getType());
        xml.setAttribute ("chain", 1);
        for (const auto& [id, value] : preset.values)
        {
            auto* child = xml.createNewChildElement ("PARAM");
            child->setAttribute ("id", id);
            child->setAttribute ("value", value);
        }
        const auto file = special.getChildFile (juce::String (preset.name) + extension);
        if (const auto text = xml.toString(); file.loadFileAsString() != text)
            file.replaceWithText (text);
    }
}

} // namespace ampstack
