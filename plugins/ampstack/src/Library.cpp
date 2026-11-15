#include "Library.h"

namespace ampstack
{

namespace
{
    juce::File xdg (const char* var, const char* fallback)
    {
        const auto v = juce::SystemStats::getEnvironmentVariable (var, {});
        return v.isNotEmpty() ? juce::File (v) : juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile (fallback);
    }

    constexpr int maxRecent = 20;
} // namespace

// AMPSTACK_HOME moves settings and presets elsewhere (the tests use it to stay out of the real ones).
juce::File Library::defaultSettingsFile()
{
    const auto home = juce::SystemStats::getEnvironmentVariable ("AMPSTACK_HOME", {});
    if (home.isNotEmpty())
        return juce::File (home).getChildFile ("AmpStack.settings");
    return xdg ("XDG_CONFIG_HOME", ".config").getChildFile ("DieslAudio").getChildFile ("AmpStack.settings");
}

juce::File Library::dataDirectory()
{
    const auto home = juce::SystemStats::getEnvironmentVariable ("AMPSTACK_HOME", {});
    if (home.isNotEmpty())
        return juce::File (home);
    return xdg ("XDG_DATA_HOME", ".local/share").getChildFile ("DieslAudio").getChildFile ("AmpStack");
}

Library::Library (juce::File settingsFile)
{
    juce::PropertiesFile::Options options;
    options.millisecondsBeforeSaving = 500;
    options.storageFormat = juce::PropertiesFile::storeAsXML;
    settingsFile.getParentDirectory().createDirectory();
    props = std::make_unique<juce::PropertiesFile> (settingsFile, options);
    seedDefaults();
    rescan (Kind::amp);
    rescan (Kind::cab);
}

void Library::seedDefaults()
{
    if (props->containsKey (key (Kind::amp, "folders")))
        return;

    const auto home = juce::File::getSpecialLocation (juce::File::userHomeDirectory);
    const auto music = home.getChildFile ("Music");
    juce::StringArray ampFolders, cabFolders;
    for (auto name : { "Amp Models", "NAM", "Tone3000" })
        if (music.getChildFile (name).isDirectory())
            ampFolders.add (music.getChildFile (name).getFullPathName());
    for (auto name : { "IR", "IRs", "Impulse Responses", "Cabs", "Amp Models" })
        if (music.getChildFile (name).isDirectory())
            cabFolders.add (music.getChildFile (name).getFullPathName());

    writeList (key (Kind::amp, "folders"), ampFolders);
    writeList (key (Kind::cab, "folders"), cabFolders);
}

juce::String Library::key (Kind kind, const char* what) const
{
    return juce::String (kind == Kind::amp ? "amp_" : "cab_") + what;
}

juce::StringArray Library::readList (const juce::String& k) const
{
    juce::StringArray list;
    list.addLines (props->getValue (k));
    list.removeEmptyStrings();
    return list;
}

void Library::writeList (const juce::String& k, const juce::StringArray& list)
{
    props->setValue (k, list.joinIntoString ("\n"));
    props->saveIfNeeded();
}

juce::StringArray Library::getFolders (Kind kind) const { return readList (key (kind, "folders")); }

void Library::addFolder (Kind kind, const juce::File& folder)
{
    auto list = getFolders (kind);
    list.addIfNotAlreadyThere (folder.getFullPathName());
    writeList (key (kind, "folders"), list);
    rescan (kind);
}

void Library::removeFolder (Kind kind, const juce::String& path)
{
    auto list = getFolders (kind);
    list.removeString (path);
    writeList (key (kind, "folders"), list);
    rescan (kind);
}

void Library::rescan (Kind kind)
{
    auto& items = kind == Kind::amp ? amps : cabs;
    items.clearQuick();

    for (const auto& root : getFolders (kind))
    {
        const juce::File rootDir (root);
        for (const auto& entry : juce::RangedDirectoryIterator (rootDir, true, extensionsFor (kind), juce::File::findFiles))
        {
            const auto& f = entry.getFile();
            auto folder = f.getParentDirectory().getRelativePathFrom (rootDir);
            folder = folder == "." ? rootDir.getFileName() : rootDir.getFileName() + " / " + folder.replace ("/", " / ");
            items.add ({ f, f.getFileNameWithoutExtension(), folder });
        }
    }

    std::sort (items.begin(), items.end(), [] (const Item& a, const Item& b) {
        const int c = a.folder.compareNatural (b.folder);
        return c != 0 ? c < 0 : a.name.compareNatural (b.name) < 0;
    });
    sendChangeMessage();
}

bool Library::isFavourite (const juce::File& f) const
{
    return readList ("favourites").contains (f.getFullPathName());
}

void Library::setFavourite (const juce::File& f, bool favourite)
{
    auto list = readList ("favourites");
    if (favourite)
        list.addIfNotAlreadyThere (f.getFullPathName());
    else
        list.removeString (f.getFullPathName());
    writeList ("favourites", list);
    sendChangeMessage();
}

juce::StringArray Library::getRecent (Kind kind) const { return readList (key (kind, "recent")); }

void Library::markUsed (Kind kind, const juce::File& f)
{
    auto list = getRecent (kind);
    list.removeString (f.getFullPathName());
    list.insert (0, f.getFullPathName());
    while (list.size() > maxRecent)
        list.remove (list.size() - 1);
    writeList (key (kind, "recent"), list);
}

juce::File Library::step (Kind kind, const juce::File& current, int delta) const
{
    const auto& items = getItems (kind);
    if (items.isEmpty())
        return {};

    int index = -1;
    for (int i = 0; i < items.size(); ++i)
        if (items.getReference (i).file == current)
            index = i;

    if (index < 0)
        return items.getReference (delta >= 0 ? 0 : items.size() - 1).file;
    return items.getReference ((index + delta + items.size()) % items.size()).file;
}

} // namespace ampstack
