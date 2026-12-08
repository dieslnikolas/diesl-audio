#include "SoundKit.h"

#include "Tone3000.h"
#include "shared/core/LibraryFolder.h"

#include <juce_audio_formats/juce_audio_formats.h>

namespace diesl
{

bool KitItem::isTone3000() const { return toneId() > 0; }
int KitItem::toneId() const { return t3k::toneIdFromUrl (url); }
juce::File KitItem::directory() const { return libraryFolder().getChildFile (folder); }

juce::String KitItem::extensions() const
{
    switch (type)
    {
        case Type::capture: return captureExtensions;
        case Type::ir: return irExtensions;
        case Type::archive: break;
    }
    return "*";
}

void addKitItems (KitItems& to, const KitItems& items)
{
    for (const auto& item : items)
        if (std::none_of (to.begin(), to.end(), [&] (const KitItem& k) { return k.id == item.id; }))
            to.push_back (item);
}

juce::Array<juce::File> kitFiles (const KitItem& item)
{
    juce::Array<juce::File> files;
    for (const auto& entry : juce::RangedDirectoryIterator (item.directory(), true, item.extensions(), juce::File::findFiles))
        if (! entry.getFile().getFileName().startsWithChar ('.') && ! entry.getFile().hasFileExtension ("part;json"))
            files.add (entry.getFile());
    return files;
}

bool isKitItemThere (const KitItem& item)
{
    if (item.isInstalled != nullptr)
        return item.isInstalled();
    return ! kitFiles (item).isEmpty();
}

bool fitsKitItem (const KitItem& item, const juce::File& file)
{
    if (file.hasFileExtension ("zip"))
        return true;
    switch (item.type)
    {
        case KitItem::Type::capture: return file.hasFileExtension ("nam");
        case KitItem::Type::ir: return file.hasFileExtension ("wav;aif;aiff;flac");
        case KitItem::Type::archive: return false;
    }
    return false;
}

const KitItem* kitItemForFile (const KitItems& items, const juce::File& file)
{
    const auto name = file.getFileName().toLowerCase();
    juce::Array<const KitItem*> matches;
    for (const auto& item : items)
        for (const auto& w : item.keywords)
            if (name.contains (w.toLowerCase()))
            {
                if (fitsKitItem (item, file))
                    matches.addIfNotAlreadyThere (&item);
                break;
            }
    if (std::any_of (matches.begin(), matches.end(), [] (const KitItem* i) { return i->isFullRig(); }))
        matches.removeIf ([] (const KitItem* i) { return ! i->isFullRig(); });
    return matches.size() == 1 ? matches.getFirst() : nullptr;
}

KitCheck checkKitItem (const KitItem& item, const std::function<juce::String (const juce::File&)>& loadCapture)
{
    KitCheck c;
    if (item.type == KitItem::Type::archive)
    {
        if (! isKitItemThere (item))
            return c;
        for (const auto& entry : juce::RangedDirectoryIterator (item.directory(), true, "*", juce::File::findFiles))
        {
            ++c.files;
            c.bytes += entry.getFileSize();
        }
    }
    else
    {
        const auto files = kitFiles (item);
        c.files = files.size();
        for (const auto& f : files)
            c.bytes += f.getSize();
        if (files.isEmpty())
            return c;
        if (item.type == KitItem::Type::ir)
        {
            juce::AudioFormatManager formats;
            formats.registerBasicFormats();
            for (const auto& f : files)
            {
                std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (f));
                if (reader == nullptr || reader->lengthInSamples < 16 || reader->numChannels > 2)
                    c.problems.add (f.getFileName() + " is not a usable IR");
            }
        }
        else
            for (const auto& f : files)
            {
                const auto error = loadCapture != nullptr ? loadCapture (f)
                                                          : (t3k::looksComplete (f) ? juce::String() : juce::String ("not a whole capture"));
                if (error.isNotEmpty())
                    c.problems.add (f.getFileName() + ": " + error);
            }
    }
    if (item.extraCheck != nullptr)
        c.problems.addArray (item.extraCheck());

    if (! c.problems.isEmpty())
        c.summary = c.problems[0] + (c.problems.size() > 1 ? " (+" + juce::String (c.problems.size() - 1) + " more)" : juce::String());
    else
        c.summary = "OK: " + juce::String (c.files)
                    + (item.type == KitItem::Type::ir ? " IRs read" : item.type == KitItem::Type::capture ? " captures load" : " files in place")
                    + (item.extraCheck != nullptr ? ", every preset finds its file" : juce::String());
    return c;
}

bool needsDownload (const KitItem& item)
{
    if (! isKitItemThere (item))
        return true;
    // A TONE3000 folder knows how many models its tone has (files from the browser have no manifest: there,
    // files at all count as done).
    if (item.isTone3000() && item.directory().getChildFile (t3k::manifestName).existsAsFile())
        return ! t3k::readStored (item.directory()).isComplete();
    return false;
}

bool downloadKitItem (const KitItem& item, t3k::Client& client, const kit::Progress& progress, juce::String& error)
{
    if (item.install != nullptr)
        return item.install (progress, error);

    if (item.isTone3000())
    {
        t3k::Tone tone;
        juce::Array<t3k::Model> models;
        auto r = client.tone (item.toneId(), tone);
        if (r.wasOk())
            r = client.models (tone.id, models);
        if (r.wasOk())
        {
            juce::Array<juce::File> written;
            r = client.download (tone, models, item.directory(),
                                 [&] (int n, int total) {
                                     if (progress.progress != nullptr && total > 0)
                                         progress.progress ((float) n / (float) total);
                                     return progress.shouldStop == nullptr || ! progress.shouldStop();
                                 },
                                 written);
        }
        if (r.failed())
            error = r.getErrorMessage();
        return r.wasOk();
    }

    // A plain file (an OpenAIR space): into the item's folder under its own name.
    const juce::URL url (item.url);
    const auto target = item.directory().getChildFile (url.getFileName());
    if (target.existsAsFile() && (item.bytes <= 0 || target.getSize() == item.bytes))
        return true;
    return kit::downloadFile (url, target, item.bytes, progress, error);
}

} // namespace diesl
