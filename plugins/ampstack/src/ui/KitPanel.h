#pragma once

#include "../PluginProcessor.h"
#include "../SoundKit.h"
#include "../Tone3000.h"
#include "shared/ui/Widgets.h"

#include <atomic>

namespace ampstack
{

// Guided setup for the free sound kit: one row per amp / cabinet the factory presets use, with a tick
// once its files are in place, a button to the download page and one to the folder they belong in.
// Watches the folders while open (zips are unpacked), and reloads the current preset once all is there.
// Downloads can be dropped straight onto the window: onto a row they go into that item's folder, anywhere
// else into the folder their name points to. The next missing item is highlighted. The rows scroll once the kit
// holds more of them than fit (the header and the Done bar stay put).
class KitPanel : public juce::Component, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    explicit KitPanel (AmpStackProcessor& p);
    ~KitPanel() override;

    void setOpen (bool open);
    bool isOpen() const { return isVisible(); }
    bool isComplete() const;
    std::function<void()> onClose;
    // Download on a TONE3000 row: the TONE3000 window on that tone, writing into the row's folder (unset: the browser).
    std::function<void (int toneId, const juce::File& folder)> onOpenTone;
    // Download all without a TONE3000 sign-in: opens the TONE3000 window on its connect steps.
    std::function<void()> onSignInNeeded;

    // Download all: every TONE3000 item that is not complete yet, one after another on a background thread,
    // skipping what is there, going on past a failure and naming the failures at the end. Pressed again it stops.
    // The OpenAIR spaces are not on TONE3000 and stay with their own Download button.
    void downloadAll();
    // The items Download all would fetch now (TONE3000 ones that are missing or incomplete).
    juce::Array<const KitItem*> itemsToDownload() const;
    bool isDownloadingAll() const { return downloadingAll; }
    const juce::String& getAllStatus() const { return allStatus; }

    void paint (juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragMove (const juce::StringArray&, int x, int y) override;
    void fileDragExit (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;
    // Copies the files into the kit folders; row (or -1: judged by name). Returns what happened, for the window.
    juce::String addFiles (const juce::StringArray& files, int row);
    // Scrolls the list so the row is in view (the next missing one when the panel opens).
    void showRow (int row);

private:
    struct Row
    {
        const KitItem* item;
        juce::TextButton download { "Download" }, folder { "Open folder" }, check { "Check" };
        int files = 0;
        juce::int64 bytes = 0; // on disk
        enum class State { missing, unchecked, ok, problem } state = State::missing;
        juce::String result; // what the last check found
    };

    // The scrolled part: the rows with their buttons, painted by the panel.
    struct RowList : juce::Component
    {
        explicit RowList (KitPanel& p) : panel (p) {}
        void paint (juce::Graphics& g) override { panel.paintRows (g); }
        KitPanel& panel;
    };

    void timerCallback() override;
    void paintRows (juce::Graphics&);
    void refresh();
    // Really tries the files: every capture must load, every IR must read, and every preset that uses this
    // folder must find its file by keyword.
    void check (Row& row);

    void startDownloadAll (juce::Array<const KitItem*> items);
    void setAllStatus (const juce::String& text, bool problem);

    AmpStackProcessor& processor;
    t3k::Client client;
    juce::ThreadPool pool { 1 }; // after client: it stops (waiting for its job) before the client goes
    std::atomic<bool> stopAll { false };
    bool downloadingAll = false;
    juce::String allStatus;
    bool allProblem = false;
    juce::OwnedArray<Row> rows;
    RowList rowList { *this };
    juce::Viewport viewport;
    juce::TextButton closeButton { "Done" }, recheckAll { "Recheck all" }, downloadAllButton { "Download all" };
    OnOffButton showAtStart { "Show at start while something is missing" };
    bool wasComplete = false;
    int dragRow = -2;          // row under a file drag, -1 = elsewhere on the window, -2 = no drag
    juce::String dropMessage;  // result of the last drop
    bool dropProblem = false;

    int rowAt (int y) const; // y in the panel's coordinates
    int rowHeight() const;
    int nextMissing() const;
};

} // namespace ampstack
