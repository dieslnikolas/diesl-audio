#include "BlockPresets.h"

#include "shared/core/EffectModule.h"
#include "shared/core/LibraryFolder.h"

namespace diesl
{

namespace
{
    constexpr auto rootTag = "BlockPreset";
} // namespace

BlockPresetSpec BlockPresetSpec::forModule (const EffectModule& m)
{
    const auto& info = m.getInfo();
    const juce::String enableId (info.enableId);
    BlockPresetSpec spec { juce::String (info.pluginName).fromFirstOccurrenceOf ("Diesl ", false, false),
                           enableId.upToFirstOccurrenceOf ("_", true, false), enableId, m.getFactoryPresets() };
    spec.paramIds = m.getPresetParameterIds();
    if (auto upgrade = m.getStateUpgrade())
        spec.upgrade = upgrade;
    if (m.usesFile())
    {
        auto* module = const_cast<EffectModule*> (&m);
        spec.currentFile = [module] { return module->getFileReference(); };
        spec.loadFile = [module] (const juce::String& ref) { module->loadFileReference (ref); };
    }
    return spec;
}

juce::File BlockPresets::defaultRoot() { return libraryFolder().getChildFile ("Presets"); }

BlockPresets::BlockPresets (juce::AudioProcessorValueTreeState& s, BlockPresetSpec sp, juce::File root)
    : state (s), spec (std::move (sp)),
      factoryDir (root.getChildFile (spec.folder).getChildFile ("Factory")),
      userDir (root.getChildFile (spec.folder).getChildFile ("User"))
{
    for (auto* p : state.processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p))
            if ((spec.paramIds.isEmpty() ? ranged->paramID.startsWith (spec.idPrefix) : spec.paramIds.contains (ranged->paramID))
                && ranged->paramID != spec.enableId)
                paramIds.add (ranged->paramID);
    jassert (! paramIds.isEmpty());
    refresh();
}

juce::File BlockPresets::fileIn (const juce::File& dir, const juce::String& name) const
{
    return dir.getChildFile (juce::File::createLegalFileName (name.trim()) + extension);
}

BlockPresets::Values BlockPresets::read (const juce::File& file, juce::String& fileRef)
{
    Values values;
    fileRef = {};
    if (auto xml = juce::XmlDocument::parse (file); xml != nullptr && xml->hasTagName (rootTag))
    {
        fileRef = xml->getStringAttribute ("file");
        for (auto* child : xml->getChildWithTagNameIterator ("PARAM"))
            values[child->getStringAttribute ("id")] = (float) child->getDoubleAttribute ("value");
    }
    return values;
}

void BlockPresets::refresh()
{
    factoryDir.createDirectory();
    userDir.createDirectory();

    // Factory files belong to the plugin: written when missing and rewritten when the shipped preset changed, so an
    // update reaches them. Your own presets live in User and are never touched.
    for (const auto& preset : spec.factory)
    {
        const auto file = fileIn (factoryDir, preset.name);
        juce::XmlElement xml (rootTag);
        xml.setAttribute ("block", spec.folder);
        if (juce::String (preset.file).isNotEmpty())
            xml.setAttribute ("file", preset.file);
        for (const auto& id : paramIds)
        {
            auto* p = state.getParameter (id);
            float value = p->convertFrom0to1 (p->getDefaultValue());
            for (const auto& [setId, v] : preset.values)
                if (id == setId)
                    value = v;
            auto* child = xml.createNewChildElement ("PARAM");
            child->setAttribute ("id", id);
            child->setAttribute ("value", value);
        }
        if (const auto text = xml.toString(); file.loadFileAsString() != text)
            file.replaceWithText (text);
    }

    cache.clear();
    files.clear();
    auto scan = [this] (const juce::File& dir, juce::StringArray& names) {
        names.clear();
        for (const auto& f : dir.findChildFiles (juce::File::findFiles, false, juce::String ("*") + extension))
        {
            names.add (f.getFileNameWithoutExtension());
            juce::String fileRef;
            auto values = read (f, fileRef);
            if (spec.upgrade)
            {
                // A preset from before some parameters existed: the module fills in what follows from the old ones.
                juce::ValueTree tree ("PRESET");
                for (const auto& [id, v] : values)
                {
                    juce::ValueTree child ("PARAM");
                    child.setProperty ("id", id, nullptr);
                    child.setProperty ("value", v, nullptr);
                    tree.appendChild (child, nullptr);
                }
                spec.upgrade (tree);
                for (const auto& child : tree)
                    values[child.getProperty ("id").toString()] = (float) child.getProperty ("value");
            }
            cache[f.getFileNameWithoutExtension()] = values;
            if (fileRef.isNotEmpty())
                files[f.getFileNameWithoutExtension()] = fileRef;
            else
                files.erase (f.getFileNameWithoutExtension());
        }
        names.sortNatural();
    };
    scan (factoryDir, factoryNames);
    scan (userDir, userNames);

    // The chain presets' versions of the block: only this block's values; a name taken by a block preset stays it.
    derivedNames.clear();
    for (const auto& d : spec.derived)
    {
        if (cache.count (d.name) > 0 || derivedNames.contains (d.name))
            continue;
        Values values;
        for (const auto& [id, v] : d.values)
            if (paramIds.contains (id))
                values[id] = v;
        cache[d.name] = values;
        if (d.file.isNotEmpty() && spec.currentFile)
            files[d.name] = d.file;
        derivedNames.add (d.name);
    }
}

juce::String BlockPresets::sourceOf (const juce::String& name) const
{
    if (userNames.contains (name))
        return {};
    for (const auto& p : spec.factory)
        if (name == p.name)
            return p.source;
    if (derivedNames.contains (name))
        for (const auto& d : spec.derived)
            if (d.name == name)
                return d.source;
    return factoryNames.contains (name) ? "Guitar" : juce::String(); // a factory file from an older version
}

juce::String BlockPresets::categoryOf (const juce::String& name) const
{
    for (const auto& p : spec.factory)
        if (name == p.name && ! userNames.contains (name))
            return p.category;
    return {};
}

juce::String BlockPresets::hintOf (const juce::String& name) const
{
    for (const auto& p : spec.factory)
        if (name == p.name && ! userNames.contains (name))
            return p.hint;
    return {};
}

juce::StringArray BlockPresets::getSources() const
{
    juce::StringArray sources;
    for (const auto& n : factoryNames)
        if (const auto s = sourceOf (n); s.isNotEmpty())
            sources.addIfNotAlreadyThere (s);
    for (const auto& n : derivedNames)
        sources.addIfNotAlreadyThere (sourceOf (n));
    juce::StringArray ordered;
    for (const auto& s : blockPresetSources())
        if (sources.contains (s))
            ordered.add (s);
    for (const auto& s : sources)
        ordered.addIfNotAlreadyThere (s);
    return ordered;
}

juce::StringArray BlockPresets::getCategories (const juce::String& source) const
{
    juce::StringArray categories;
    for (const auto& p : spec.factory)
        if (source == p.source && *p.category != 0 && factoryNames.contains (p.name) && ! userNames.contains (p.name))
            categories.addIfNotAlreadyThere (p.category);
    return categories;
}

juce::StringArray BlockPresets::getFactoryNames (const juce::String& source, const juce::String& category) const
{
    juce::StringArray names;
    for (const auto& n : factoryNames)
        if (sourceOf (n) == source && categoryOf (n) == category)
            names.add (n);
    return names;
}

juce::StringArray BlockPresets::getFactoryNames (const juce::String& source) const
{
    juce::StringArray names;
    for (const auto& c : getCategories (source))
        names.addArray (getFactoryNames (source, c));
    for (const auto& n : factoryNames)
        if (sourceOf (n) == source)
            names.addIfNotAlreadyThere (n);
    for (const auto& n : derivedNames)
        if (sourceOf (n) == source)
            names.add (n);
    return names;
}

juce::StringArray BlockPresets::getAllNames() const
{
    juce::StringArray names;
    for (const auto& s : getSources())
        names.addArray (getFactoryNames (s));
    for (const auto& n : userNames)
        names.addIfNotAlreadyThere (n);
    return names;
}

bool BlockPresets::load (const juce::String& name)
{
    const auto it = cache.find (name);
    if (it == cache.end())
        return false;

    auto set = [this] (const juce::String& id, float plain) {
        auto* p = state.getParameter (id);
        const float normalised = p->convertTo0to1 (plain);
        if (normalised == p->getValue())
            return;
        p->beginChangeGesture();
        p->setValueNotifyingHost (normalised);
        p->endChangeGesture();
    };
    for (const auto& id : paramIds)
    {
        auto* p = state.getParameter (id);
        const auto v = it->second.find (id);
        set (id, v != it->second.end() ? v->second : p->convertFrom0to1 (p->getDefaultValue()));
    }
    if (state.getParameter (spec.enableId) != nullptr)
        set (spec.enableId, 1.0f);
    if (const auto f = files.find (name); f != files.end() && spec.loadFile)
        spec.loadFile (f->second);
    return true;
}

bool BlockPresets::save (const juce::String& name)
{
    const auto clean = name.trim();
    if (clean.isEmpty() || factoryNames.contains (clean) || derivedNames.contains (clean) || juce::File::createLegalFileName (clean).isEmpty())
        return false;

    juce::XmlElement xml (rootTag);
    xml.setAttribute ("block", spec.folder);
    if (spec.currentFile)
        if (const auto f = spec.currentFile(); f.isNotEmpty())
            xml.setAttribute ("file", f);
    for (const auto& id : paramIds)
    {
        auto* child = xml.createNewChildElement ("PARAM");
        child->setAttribute ("id", id);
        child->setAttribute ("value", state.getRawParameterValue (id)->load());
    }
    userDir.createDirectory();
    if (! xml.writeTo (fileIn (userDir, clean)))
        return false;
    refresh();
    return true;
}

bool BlockPresets::remove (const juce::String& name)
{
    if (! userNames.contains (name) || ! fileIn (userDir, name).deleteFile())
        return false;
    refresh();
    return true;
}

juce::String BlockPresets::suggestUserName (const juce::String& base) const
{
    const auto root = base.trim().isEmpty() ? juce::String ("My preset") : base.trim();
    for (int n = 1;; ++n)
    {
        const auto candidate = root + (n == 1 ? " (my)" : " (my " + juce::String (n) + ")");
        if (! factoryNames.contains (candidate) && ! userNames.contains (candidate))
            return candidate;
    }
}

juce::String BlockPresets::neighbour (const juce::String& name, int delta) const
{
    const auto names = getAllNames();
    if (names.isEmpty())
        return {};
    const int index = names.indexOf (name);
    if (index < 0)
        return delta > 0 ? names[0] : names[names.size() - 1];
    return names[(index + delta % names.size() + names.size()) % names.size()];
}

bool BlockPresets::matches (const juce::String& name) const
{
    // A preset with a file matches only while the block plays that file.
    if (const auto f = files.find (name); f != files.end() && spec.currentFile && spec.currentFile() != f->second)
        return false;
    const auto& values = cache.at (name);
    for (const auto& id : paramIds)
    {
        auto* p = state.getParameter (id);
        const auto it = values.find (id);
        const float stored = p->convertTo0to1 (it != values.end() ? it->second : p->convertFrom0to1 (p->getDefaultValue()));
        if (std::abs (stored - p->getValue()) > 1.0e-4f)
            return false;
    }
    return true;
}

juce::StringArray BlockPresets::differences (const juce::String& name) const
{
    juce::StringArray changed;
    const auto it = cache.find (name);
    if (it == cache.end())
        return changed;
    for (const auto& id : paramIds)
    {
        auto* p = state.getParameter (id);
        const auto v = it->second.find (id);
        const float stored = p->convertTo0to1 (v != it->second.end() ? v->second : p->convertFrom0to1 (p->getDefaultValue()));
        if (std::abs (stored - p->getValue()) > 1.0e-4f)
            changed.add (id);
    }
    return changed;
}

juce::String BlockPresets::findMatch (const juce::String& preferred) const
{
    if (cache.count (preferred) > 0 && matches (preferred))
        return preferred;
    for (const auto& name : getAllNames())
        if (matches (name))
            return name;
    return {};
}

} // namespace diesl
