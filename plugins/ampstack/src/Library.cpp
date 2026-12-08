#include "Library.h"

#include "Parameters.h"
#include "shared/core/LibraryFolder.h"

#include <set>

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
    return dataDirectory().getChildFile (kind == Kind::amp ? "Amps/Guitar" : (kind == Kind::pedal ? "Pedals" : "Cabs/Guitar"));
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
    // The guitar packs from before Amps/Guitar and Cabs/Guitar move there first.
    diesl::tidyLibrary (dataDirectory());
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
    return diesl::resolveLibraryReference (reference, strict);
}

bool Library::nameSaysFullRig (const juce::String& name)
{
    const auto n = name.toLowerCase();
    for (auto no : { "no cab", "nocab", "no-cab", "without cab", "head only", "head-only", "amp head", " di ", "(di)", "di only" })
        if (n.contains (no))
            return false;
    for (auto yes : { "full rig", "fullrig", "full-rig", "+ cab", "+cab", "w/ cab", "with cab", "amp+cab", "amp + cab", "4x12",
                      "2x12", "1x12", "4x10", "2x10", "1x10", "cabinet", "combo mic", "sm57", "e906", "md421", "r121" })
        if (n.contains (yes))
            return true;
    return false;
}

bool Library::isFullRig (const juce::File& capture)
{
    static juce::CriticalSection lock;
    static std::map<juce::String, std::pair<juce::int64, bool>> cache;
    const auto key = capture.getFullPathName();
    const auto modified = capture.getLastModificationTime().toMilliseconds();
    {
        const juce::ScopedLock sl (lock);
        if (const auto it = cache.find (key); it != cache.end() && it->second.first == modified)
            return it->second.second;
    }

    // The metadata sits near the start of a .nam file (before the weights); 64 kB is plenty.
    bool full = false, known = false;
    if (juce::FileInputStream in (capture); in.openedOk())
    {
        juce::MemoryBlock head;
        in.readIntoMemoryBlock (head, 65536);
        const auto text = head.toString();
        // "gear_type": "amp_cab" (a null or missing value says nothing).
        if (const int at = text.indexOf ("\"gear_type\""); at >= 0)
        {
            const auto rest = text.substring (at + 11).trimStart();
            if (rest.startsWithChar (':'))
                if (const auto value = rest.substring (1).trimStart(); value.startsWithChar ('"'))
                {
                    known = true;
                    full = value.substring (1).upToFirstOccurrenceOf ("\"", false, false).toLowerCase().contains ("cab");
                }
        }
    }
    if (! known)
        full = nameSaysFullRig (capture.getFileNameWithoutExtension() + " " + capture.getParentDirectory().getFileName());

    const juce::ScopedLock sl (lock);
    cache[key] = { modified, full };
    return full;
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

void Library::sortPack (juce::Array<juce::File>& files)
{
    std::sort (files.begin(), files.end(), [] (const juce::File& a, const juce::File& b) {
        const int oa = packOrder (a.getFileNameWithoutExtension()), ob = packOrder (b.getFileNameWithoutExtension());
        return oa != ob ? oa < ob : a.getFileName().compareNatural (b.getFileName()) < 0;
    });
}

// The same rule as findPack, on the scanned list: two or more captures with an order in one folder are a pack.
// A folder with more steps than the Gain knob reaches stays file by file, so nothing becomes unreachable.
juce::Array<Library::Item> Library::mergePacks (const juce::Array<Item>& items)
{
    std::map<juce::String, juce::Array<juce::File>> ordered;
    for (const auto& item : items)
        if (packOrder (item.name) >= 0)
            ordered[item.file.getParentDirectory().getFullPathName()].add (item.file);

    juce::Array<Item> out;
    std::set<juce::String> merged;
    for (const auto& item : items)
    {
        const auto dir = item.file.getParentDirectory().getFullPathName();
        const auto it = packOrder (item.name) >= 0 ? ordered.find (dir) : ordered.end();
        if (it == ordered.end() || it->second.size() < 2 || it->second.size() > maxPackSteps)
        {
            out.add (item);
            continue;
        }
        if (! merged.insert (dir).second)
            continue; // the pack's entry is already in, where its first capture was
        auto steps = it->second;
        sortPack (steps);
        out.add ({ steps.getFirst(), item.file.getParentDirectory().getFileName() + " - " + juce::String (steps.size()) + " steps",
                   item.folder, steps });
    }
    return out;
}

int Library::entryIndex (Kind kind, const juce::File& f) const
{
    const auto& entries = getEntries (kind);
    for (int i = 0; i < entries.size(); ++i)
        if (entries.getReference (i).contains (f))
            return i;
    return -1;
}

void Library::rememberStep (const juce::File& f)
{
    const juce::ScopedLock sl (stepLock);
    lastSteps[f.getParentDirectory().getFullPathName()] = f;
}

juce::File Library::fileFor (Kind kind, const Item& entry, const juce::File& current) const
{
    if (! entry.isPack() || entry.contains (current))
        return entry.isPack() ? current : entry.file;
    {
        const juce::ScopedLock sl (stepLock);
        if (const auto it = lastSteps.find (entry.file.getParentDirectory().getFullPathName());
            it != lastSteps.end() && entry.steps.contains (it->second))
            return it->second;
    }
    for (const auto& path : getRecent (kind))
        if (entry.steps.contains (juce::File (path)))
            return juce::File (path);
    return entry.file;
}

Library::Pack Library::findPack (const juce::File& capture)
{
    Pack pack;
    if (packOrder (capture.getFileNameWithoutExtension()) < 0)
        return pack;

    for (const auto& entry : juce::RangedDirectoryIterator (capture.getParentDirectory(), false, extensionsFor (Kind::amp), juce::File::findFiles))
        if (packOrder (entry.getFile().getFileNameWithoutExtension()) >= 0)
            pack.files.add (entry.getFile());

    sortPack (pack.files);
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
    if (kind == Kind::amp)
        ampEntries = mergePacks (amps);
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
    const auto& entries = getEntries (kind);
    if (entries.isEmpty())
        return {};

    const int index = entryIndex (kind, current);
    if (index < 0)
        return fileFor (kind, entries.getReference (delta >= 0 ? 0 : entries.size() - 1), current);
    return fileFor (kind, entries.getReference ((index + delta + entries.size()) % entries.size()), current);
}

} // namespace ampstack
