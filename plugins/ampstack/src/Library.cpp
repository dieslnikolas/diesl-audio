#include "Library.h"

#include "shared/core/LibraryFolder.h"

namespace ampstack
{

namespace
{
    constexpr int maxRecent = 20;

    juce::String overrideHome() { return juce::SystemStats::getEnvironmentVariable ("AMPSTACK_HOME", {}); }
} // namespace

// AMPSTACK_HOME moves settings, presets and the library elsewhere (the tests use it to stay out of the real ones).
juce::File Library::defaultSettingsFile()
{
    if (overrideHome().isNotEmpty())
        return juce::File (overrideHome()).getChildFile ("AmpStack.settings");

    // ~/.config on Linux (XDG_CONFIG_HOME respected), ~/Library on macOS, %APPDATA% on Windows.
   #if JUCE_LINUX || JUCE_BSD
    const auto xdg = juce::SystemStats::getEnvironmentVariable ("XDG_CONFIG_HOME", {});
    const auto base = (xdg.isNotEmpty() ? juce::File (xdg) : juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile (".config"))
                          .getChildFile ("DieslAudio");
   #elif JUCE_MAC
    const auto base = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                          .getChildFile ("Application Support").getChildFile ("Diesl Audio");
   #else
    const auto base = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Diesl Audio");
   #endif
    return base.getChildFile ("AmpStack.settings");
}

// The user-visible library: Music/AmpStack on every system (~/Music on Linux and macOS,
// %USERPROFILE%\Music on Windows), with Amps, Pedals, Cabs and Presets inside.
juce::File Library::dataDirectory()
{
    return diesl::libraryFolder();
}

juce::File Library::standardFolder (Kind kind)
{
    return dataDirectory().getChildFile (kind == Kind::amp ? "Amps" : (kind == Kind::pedal ? "Pedals" : "Cabs"));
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
    rescan (Kind::pedal);
    rescan (Kind::cab);
}

void Library::seedDefaults()
{
    // The standard folders always exist and are always watched; "Folders..." only adds extra ones.
    for (auto kind : { Kind::amp, Kind::pedal, Kind::cab })
        standardFolder (kind).createDirectory();

    // Settings from before the standard folders listed the guessed ones; keep only real extras.
    for (auto kind : { Kind::amp, Kind::pedal, Kind::cab })
    {
        auto extras = readList (key (kind, "folders"));
        for (int i = extras.size(); --i >= 0;)
        {
            const juce::File f (extras[i]);
            const auto resolved = f.isSymbolicLink() ? f.getLinkedTarget() : f;
            if (! f.isDirectory() || resolved == standardFolder (kind) || resolved.isAChildOf (dataDirectory()))
                extras.remove (i);
        }
        writeList (key (kind, "folders"), extras);
    }
}

juce::String Library::key (Kind kind, const char* what) const
{
    return juce::String (kind == Kind::amp ? "amp_" : (kind == Kind::pedal ? "pedal_" : "cab_")) + what;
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

juce::File Library::resolve (const juce::String& reference, bool strict)
{
    if (! isReference (reference))
        return reference.isEmpty() ? juce::File() : juce::File (reference);

    const auto folder = reference.substring (1).upToFirstOccurrenceOf ("|", false, false);
    const auto keyword = reference.fromFirstOccurrenceOf ("|", false, false).trim().toLowerCase();
    const auto dir = dataDirectory().getChildFile (folder);
    const auto pattern = folder.startsWith ("Cabs") || folder.startsWith ("Spaces") ? extensionsFor (Kind::cab) : extensionsFor (Kind::amp);

    juce::Array<juce::File> all, matches;
    for (const auto& entry : juce::RangedDirectoryIterator (dir, true, pattern, juce::File::findFiles))
    {
        all.add (entry.getFile());
        if (keyword.isEmpty() || entry.getFile().getFileNameWithoutExtension().toLowerCase().contains (keyword))
            matches.add (entry.getFile());
    }
    if (matches.isEmpty() && ! strict)
        matches = all;
    if (matches.isEmpty())
        return {};

    std::sort (matches.begin(), matches.end(), [] (const juce::File& a, const juce::File& b) {
        auto score = [] (const juce::File& f) {
            const auto n = f.getFileName().toLowerCase();
            return (n.contains ("full") ? 0 : 1) + (n.contains ("lite") ? 2 : 0);
        };
        const int sa = score (a), sb = score (b);
        return sa != sb ? sa < sb : a.getFullPathName().compareNatural (b.getFullPathName()) < 0;
    });
    return matches.getFirst();
}

int Library::packOrder (const juce::String& name)
{
    const auto n = name.trim();
    int digits = 0;
    while (digits < n.length() && juce::CharacterFunctions::isDigit (n[digits]))
        ++digits;
    // "01. Clean", "3 - Crunch", "10_Lead"; a bare number or a long one ("2203 Lead") is not an order.
    if (digits > 0 && digits <= 3 && digits < n.length() && juce::String (". -_)").containsChar (n[digits]))
        return n.substring (0, digits).getIntValue();

    const auto lower = n.toLowerCase();
    for (int at = lower.indexOf ("gain"); at >= 0; at = lower.indexOf (at + 4, "gain"))
    {
        auto rest = lower.substring (at + 4).trimCharactersAtStart (" _-");
        if (rest.isNotEmpty() && juce::CharacterFunctions::isDigit (rest[0]))
            return rest.getIntValue();
    }
    return -1;
}

juce::String Library::packStepName (const juce::String& name)
{
    auto n = name.trim();
    int digits = 0;
    while (digits < n.length() && juce::CharacterFunctions::isDigit (n[digits]))
        ++digits;
    if (digits > 0 && digits <= 3)
        n = n.substring (digits).trimCharactersAtStart (". -_)");
    if (n.contains (" - "))
        n = n.upToFirstOccurrenceOf (" - ", false, false);
    return n.isEmpty() ? name : n.trim();
}

Library::Pack Library::findPack (const juce::File& capture)
{
    Pack pack;
    if (packOrder (capture.getFileNameWithoutExtension()) < 0)
        return pack;

    for (const auto& entry : juce::RangedDirectoryIterator (capture.getParentDirectory(), false, extensionsFor (Kind::amp), juce::File::findFiles))
        if (packOrder (entry.getFile().getFileNameWithoutExtension()) >= 0)
            pack.files.add (entry.getFile());

    std::sort (pack.files.begin(), pack.files.end(), [] (const juce::File& a, const juce::File& b) {
        const int oa = packOrder (a.getFileNameWithoutExtension()), ob = packOrder (b.getFileNameWithoutExtension());
        return oa != ob ? oa < ob : a.getFileName().compareNatural (b.getFileName()) < 0;
    });
    pack.index = pack.files.indexOf (capture);
    if (! pack.isPack())
        return {};
    return pack;
}

void Library::unpackZips (const juce::File& folder)
{
    for (const auto& entry : juce::RangedDirectoryIterator (folder, true, "*.zip", juce::File::findFiles))
    {
        const auto zip = entry.getFile();
        const auto target = zip.getSiblingFile (zip.getFileNameWithoutExtension());
        if (target.exists())
            continue;
        juce::ZipFile archive (zip);
        if (archive.getNumEntries() > 0)
            archive.uncompressTo (target, false);
    }
}

juce::StringArray Library::getFolders (Kind kind) const
{
    auto list = readList (key (kind, "folders"));
    list.insert (0, standardFolder (kind).getFullPathName());
    return list;
}

void Library::addFolder (Kind kind, const juce::File& folder)
{
    if (folder == standardFolder (kind) || folder.isAChildOf (standardFolder (kind)))
        return;
    auto list = readList (key (kind, "folders"));
    list.addIfNotAlreadyThere (folder.getFullPathName());
    writeList (key (kind, "folders"), list);
    rescan (kind);
}

void Library::removeFolder (Kind kind, const juce::String& path)
{
    auto list = readList (key (kind, "folders"));
    list.removeString (path);
    writeList (key (kind, "folders"), list);
    rescan (kind);
}

void Library::rescan (Kind kind)
{
    auto& items = kind == Kind::amp ? amps : (kind == Kind::pedal ? pedals : cabs);
    items.clearQuick();

    for (const auto& root : getFolders (kind))
    {
        const juce::File rootDir (root);
        unpackZips (rootDir);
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
