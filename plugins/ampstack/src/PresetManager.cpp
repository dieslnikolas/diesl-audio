#include "PresetManager.h"

#include "Library.h"
#include "Parameters.h"
#include "PluginProcessor.h"

namespace ampstack
{

juce::File PresetManager::defaultDirectory() { return Library::dataDirectory().getChildFile ("Presets"); }

PresetManager::PresetManager (AmpStackProcessor& p, juce::File dir) : processor (p), directory (std::move (dir)) {}

void PresetManager::ensureFactoryPresets()
{
    if (directory.isDirectory())
        return;
    directory.createDirectory();
    writeFactoryPresets();
}

juce::File PresetManager::fileFor (const juce::String& name) const
{
    return directory.getChildFile (juce::File::createLegalFileName (name) + extension);
}

juce::StringArray PresetManager::getPresetNames() const
{
    juce::StringArray names;
    for (const auto& f : directory.findChildFiles (juce::File::findFiles, false, juce::String ("*") + extension))
        names.add (f.getFileNameWithoutExtension());
    names.sortNatural();
    return names;
}

bool PresetManager::save (const juce::String& name)
{
    if (name.trim().isEmpty())
        return false;
    auto xml = processor.createStateXml (true);
    if (! xml->writeTo (fileFor (name)))
        return false;
    currentName = name.trim();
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
    if (! fileFor (name).deleteFile())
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
    // Chain settings only: no model or IR, so they work with whatever amp is loaded.
    struct Factory
    {
        const char* name;
        std::vector<std::pair<const char*, float>> values;
    };

    const std::vector<Factory> factory {
        { "Clean Stereo", { { ids::gateOn, 1 }, { ids::gateThreshold, -70 }, { ids::compOn, 1 }, { ids::compThreshold, -26 },
                            { ids::compRatio, 3 }, { ids::dblOn, 1 }, { ids::dblMix, 0.55f }, { ids::dblSpread, 18 } } },
        { "Tight Rhythm Double", { { ids::gateOn, 1 }, { ids::gateThreshold, -55 }, { ids::gateRelease, 40 }, { ids::eqOn, 1 },
                                   { ids::eqLowCut, 90 }, { ids::eqMid1, -2.5f }, { ids::eqMid1Freq, 400 }, { ids::eqHighCut, 9000 },
                                   { ids::dblOn, 1 }, { ids::dblMix, 1 }, { ids::dblSpread, 12 }, { ids::dblHumanize, 0.35f } } },
        { "Lead Mono", { { ids::gateOn, 1 }, { ids::gateThreshold, -62 }, { ids::compOn, 1 }, { ids::compThreshold, -20 },
                         { ids::compRatio, 4 }, { ids::eqMid2, 2 }, { ids::eqMid2Freq, 1600 }, { ids::dblOn, 0 } } },
        { "Octave Down Fuzz", { { ids::pitchOn, 1 }, { ids::pitchMode, 0 }, { ids::octDown, 0.8f }, { ids::octUp, 0 },
                                { ids::octDry, 0.8f }, { ids::gateOn, 1 } } },
        { "Guitar + Bass", { { ids::bassOn, 1 }, { ids::bassLevel, -4 }, { ids::bassTone, 450 }, { ids::bassDrive, 0.35f },
                             { ids::dblOn, 1 }, { ids::dblMix, 0.6f }, { ids::gateOn, 1 } } },
        { "Drop D Shift", { { ids::pitchOn, 1 }, { ids::pitchMode, 1 }, { ids::shiftSemitones, -2 }, { ids::shiftMix, 1 } } },
    };

    auto& apvts = processor.getState();
    const auto saved = apvts.copyState();

    for (const auto& preset : factory)
    {
        for (auto* p : processor.getParameters())
            if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p))
                ranged->setValueNotifyingHost (ranged->getDefaultValue());

        for (const auto& [id, value] : preset.values)
            if (auto* p = apvts.getParameter (id))
                p->setValueNotifyingHost (p->convertTo0to1 (value));

        processor.createStateXml (false)->writeTo (fileFor (preset.name));
    }

    apvts.replaceState (saved);
}

} // namespace ampstack
