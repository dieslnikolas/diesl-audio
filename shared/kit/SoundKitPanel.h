#pragma once

#include "SoundKit.h"
#include "Tone3000.h"
#include "shared/ui/Widgets.h"

#include <atomic>

namespace diesl
{

// How many of the items that are not optional are in place, of how many: a header's "SOUND KIT 3/10".
struct KitReadiness
{
    int ready = 0, required = 0;
    bool complete() const { return ready >= required; }
};
KitReadiness kitReadiness (const KitItems&);

// The Sound kit's button in a plugin's top bar, the same in every Diesl plugin with downloads: "SOUND KIT", or
// "SOUND KIT 3/10" on a warning colour while items that are not optional are missing (checked every 2 s).
class SoundKitButton : public juce::TextButton, private juce::Timer
{
public:
    explicit SoundKitButton (KitItems items);
    void update();
    bool isWarning() const { return warning; }

private:
    void timerCallback() override { update(); }
    KitItems items;
    bool warning = false;
};

// The Sound kit window, the same in every Diesl plugin that plays downloads: one row per item with a mark (green once
// its files are in place and checked), Download (straight into the row's folder: a TONE3000 tone, an OpenAIR space,
// the drum kit), Open folder and Check; Download all and Recheck all at the bottom. Watches the folders while open
// (zips are unpacked). Downloads can be dropped straight onto the window: onto a row they go into that item's
// folder, anywhere else into the folder their name points to. The next missing item is highlighted; the rows scroll
// once they do not fit.
//
// TONE3000 needs a free sign-in once, shared by every Diesl plugin (t3k::Settings). AmpStack shows its TONE3000
// window for it (onSignInNeeded); elsewhere the panel walks through it itself: paste the key, sign in with a code.
class SoundKitPanel : public juce::Component, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    struct Options
    {
        juce::String intro;  // what the items are for, while something is missing
        juce::String allSet; // when every item that is not optional is there
        // Loads a capture to check it, returning an error (the plugins that play NAM); unset: it must be whole JSON.
        std::function<juce::String (const juce::File&)> loadCapture;
        // "Show at start while something is missing" (AmpStack); unset: no such switch.
        std::function<bool()> getShowAtStart;
        std::function<void (bool)> setShowAtStart;
    };

    SoundKitPanel (KitItems items, Options options);
    ~SoundKitPanel() override;

    void setOpen (bool open);
    bool isOpen() const { return isVisible(); }
    bool isComplete() const;
    const KitItems& getItems() const { return items; }
    t3k::Client& getClient() { return client; }

    std::function<void()> onClose;
    // A TONE3000 download without a sign-in: the host's own way to sign in (AmpStack's window). Unset: the panel's.
    std::function<void()> onSignInNeeded;
    // Files arrived or went away (message thread): the host rescans its library, reloads what plays.
    std::function<void()> onChanged;

    // Download on a row: that item, on the background thread.
    void download (int row);
    // Download all: every item that is missing or incomplete, one after another, skipping what is there, going on past
    // a failure and naming the failures at the end. Pressed again (or Stop on the row) it stops after the current file.
    void downloadAll();
    // The items Download all would fetch now.
    juce::Array<const KitItem*> itemsToDownload() const;
    bool isDownloading() const { return downloading; }
    const juce::String& getStatus() const { return status; }
    // The panel's own TONE3000 sign-in steps (shown when a download needs them and there is no onSignInNeeded).
    bool isConnectShown() const;

    void paint (juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragMove (const juce::StringArray&, int x, int y) override;
    void fileDragExit (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;
    // Copies the files into the item folders; row (or -1: judged by name). Returns what happened, for the window.
    juce::String addFiles (const juce::StringArray& files, int row);
    // Scrolls the list so the row is in view (the next missing one when the panel opens).
    void showRow (int row);
    int getNumRows() const { return rows.size(); }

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
        explicit RowList (SoundKitPanel& p) : panel (p) {}
        void paint (juce::Graphics& g) override { panel.paintRows (g); }
        SoundKitPanel& panel;
    };

    class Connect;

    void timerCallback() override;
    void paintRows (juce::Graphics&);
    void refresh();
    void check (Row& row);
    void start (juce::Array<const KitItem*> items);
    void setStatus (const juce::String& text, bool problem);
    void updateButtons();
    bool needsSignIn (const juce::Array<const KitItem*>& items) const;
    void askSignIn (juce::Array<const KitItem*> then);
    int rowOf (const KitItem*) const;

    KitItems items;
    Options options;
    t3k::Client client;
    juce::ThreadPool pool { 1 }; // after client: it stops (waiting for its job) before the client goes
    std::atomic<bool> stop { false };
    bool downloading = false;
    std::atomic<int> activeRow { -1 };
    std::atomic<float> activeProgress { 0.0f };
    juce::String status;
    bool statusProblem = false;
    juce::OwnedArray<Row> rows;
    RowList rowList { *this };
    juce::Viewport viewport;
    juce::TextButton closeButton { "Done" }, recheckAll { "Recheck all" }, downloadAllButton { "Download all" };
    OnOffButton showAtStart { "Show at start while something is missing" };
    std::unique_ptr<Connect> connect;
    bool wasComplete = false;
    int dragRow = -2;          // row under a file drag, -1 = elsewhere on the window, -2 = no drag
    juce::String dropMessage;  // result of the last drop
    bool dropProblem = false;

    int rowAt (int y) const; // y in the panel's coordinates
    int rowHeight() const;
    int nextMissing() const;
};

} // namespace diesl
