#pragma once

#include "Download.h"

#include <juce_core/juce_core.h>

#include <functional>
#include <vector>

namespace diesl
{

namespace t3k { class Client; }

// The Sound kit: the free downloads a Diesl plugin plays, one row each, the same in every plugin that has any. Each
// plugin brings its own items (a block brings what it plays: the Reverb its spaces, BassStack's amp its captures,
// Diesl Drums its acoustic kit), and the Sound kit panel (SoundKitPanel.h) shows them with a mark, Download, Open
// folder and Check, plus Download all and Recheck all.
//
// Nothing is shipped: every file comes from where it is published (TONE3000, the OpenAIR library, DrumGizmo) into the
// user's library (Music/AmpStack), each item into its own folder.
struct KitItem
{
    enum class Type
    {
        capture, // NAM captures (.nam): amps, pedals, full rigs
        ir,      // impulse responses (.wav, .aif, .flac): cabinets, spaces
        archive, // something an install function unpacks (a drum kit); isInstalled says when it is there
    };

    juce::String id;
    Type type = Type::capture;
    juce::String folder;  // relative to the library: Amps/..., Cabs/..., Spaces/..., Drums/...
    juce::String title;
    juce::String usedFor;
    juce::String url;     // a TONE3000 tone page, or the file itself
    juce::String credit;  // authors and licence, for downloads that must be credited (CC BY)
    bool optional = false;
    // Words in the file names of its downloads, for a file dropped anywhere on the panel (not onto its row).
    juce::StringArray keywords;
    juce::int64 bytes = 0; // the download's size when it is known up front (0: not known)

    // An archive's own download (runs on the panel's worker thread); unset: downloaded by url.
    std::function<bool (const kit::Progress&, juce::String& error)> install;
    // When an archive counts as there; unset: any file of the type in its folder.
    std::function<bool()> isInstalled;
    // More to check than that the files read (AmpStack: each preset that uses the folder finds its file).
    std::function<juce::StringArray()> extraCheck;

    bool isTone3000() const;
    int toneId() const;
    // A full rig (amp, cabinet and mic in one capture): its keywords win over the amp's and the cab's.
    bool isFullRig() const { return folder.endsWith ("(full rig)"); }
    juce::File directory() const;
    // The file patterns of its type.
    juce::String extensions() const;
};

using KitItems = std::vector<KitItem>;

// Adds the items not there yet (by id), keeping the order.
void addKitItems (KitItems& to, const KitItems& items);

// Files of an item that are in its folder (any depth).
juce::Array<juce::File> kitFiles (const KitItem&);
// Whether an item is there: its install check, else any file in its folder.
bool isKitItemThere (const KitItem&);

// The item a downloaded file (or zip) belongs to, judged by its name; nullptr when no item or more than one
// matches. Captures inside packs often do not name the amp (the AC30 pack: "02. Historic Chime ..."), so a drop onto
// the item's own row is the sure way, this is the guess for a drop anywhere else. A full rig's keywords are whole
// phrases from its tone, and they win over the amp and cab rows the same name also hits. A capture keyword on an IR
// (or an IR keyword on a capture) does not count, so "VOX AC30 BLUE 1.wav" is the Alnico Blue cab, not the AC30 amp.
const KitItem* kitItemForFile (const KitItems&, const juce::File&);
// Whether a file is the kind an item takes (a capture for a capture row, an IR for an IR row, a zip for any).
bool fitsKitItem (const KitItem&, const juce::File&);

// What Check found: problems (empty when all is well) and a line to show.
struct KitCheck
{
    juce::StringArray problems;
    juce::String summary;
    int files = 0;
    juce::int64 bytes = 0;
};
// Really tries the files: every IR must read, every capture must load (with loadCapture, which returns an error;
// unset: it must be whole JSON), then the item's extraCheck.
KitCheck checkKitItem (const KitItem&, const std::function<juce::String (const juce::File&)>& loadCapture = {});

// Downloads one item on the calling thread (a worker): a TONE3000 tone with all its models (needs the sign-in), a
// plain file by its url, an archive by its install function. What is complete already is not fetched again.
bool downloadKitItem (const KitItem&, t3k::Client&, const kit::Progress&, juce::String& error);
// Whether an item is missing anything Download would fetch (a TONE3000 folder with only some of its models counts).
bool needsDownload (const KitItem&);

} // namespace diesl
