#pragma once

#include "../PluginProcessor.h"
#include "../Storage.h"
#include "../Tone3000.h"
#include "shared/ui/LookAndFeel.h"
#include "shared/ui/Widgets.h"

#include <atomic>

namespace ampstack
{

// The TONE3000 window: sign in once (device code in the browser), browse trending tones, your favourites and
// downloads, or search; pick a tone to see its picture, creator, gear, licence and models. Try downloads one model
// and plays it in its block right away, Download fetches every model into the library. The Sound kit opens it on
// one tone, and then the files go into that kit item's folder. Every network call runs on a background thread.
// The Storage tab lists the downloads (ampstack::storage): size per pack, the total, which ones are in use (a preset,
// a favourite or the files loaded now) and Remove unused, which asks first and names what it deletes.
class Tone3000Panel : public juce::Component, private juce::ListBoxModel, private juce::Timer
{
public:
    explicit Tone3000Panel (AmpStackProcessor& p);
    ~Tone3000Panel() override;

    void setOpen (bool open);
    bool isOpen() const { return isVisible(); }
    // Opens on one tone; its downloads go into folder (a Sound kit item's) instead of the tone's own library folder.
    void openTone (int toneId, const juce::File& folder);
    std::function<void()> onClose;

    // What the list and the preview show (also how tests and screenshots fill them without the network).
    void showPage (const t3k::Page& page);
    void showTone (const t3k::Tone& tone, const juce::Array<t3k::Model>& models);
    const t3k::Tone& getSelected() const { return selected; }
    const juce::String& getStatus() const { return status; }
    int getNumTones() const { return page.tones.size(); }
    // A listed tone that is in the library with all its models (the "in library" mark; a part of them shows as
    // "3 of 10 in"). Read from the downloads' manifests, so a Sound kit folder counts too.
    bool isInLibrary (int row) const;
    // Where Try and Download write the selected tone: the kit folder it was opened for, else the folder it was
    // downloaded to before (so a second download completes it instead of starting a copy), else a new one.
    juce::File targetFolder() const;
    // Rereads which tones are downloaded (after a download, or when the list changes).
    void refreshStored();
    // What the header's state mark says: no key, not signed in, signing in, signed in, or the last problem.
    juce::String getConnectionText() const;
    // The step-by-step guide for the key and the sign-in; shows by itself while there is no key, the ? opens it.
    void showGuide (bool show);
    bool isGuideShown() const { return guideShown || client.getClientId().isEmpty(); }
    // Plain words for what went wrong with the key or the sign-in, and what to do next.
    static juce::String signInProblem (const juce::String& error);
    t3k::Client& getClient() { return client; }

    // The Storage tab: opens it and reads the library on the pool (scanStorage), or shows packs as given.
    void showStorageTab();
    void scanStorage();
    void showStorage (const juce::Array<storage::Pack>& packs);
    const juce::Array<storage::Pack>& getPacks() const { return packs; }
    bool isStorageShown() const { return storageShown; }
    // What the processor plays now plus the presets and favourites: what keeps a pack.
    juce::StringArray storageReferences() const;
    // The confirmation Remove unused shows: every pack it deletes, by name and size. Empty when none is unused.
    juce::String removeUnusedQuestion() const;
    // Deletes the unused packs (after the question) and rescans the library; returns the bytes freed.
    juce::int64 removeUnused();
    // The folders a pack must sit directly in to be listed and removed (the library's; tests use their own).
    juce::Array<juce::File> storageRoots = storage::defaultRoots();

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    // The Storage tab's rows.
    struct PackRows : juce::ListBoxModel
    {
        explicit PackRows (Tone3000Panel& o) : owner (o) {}
        int getNumRows() override { return owner.packs.size(); }
        void paintListBoxItem (int row, juce::Graphics&, int width, int height, bool selected) override;
        Tone3000Panel& owner;
    };

    int getNumRows() override { return page.tones.size(); }
    void paintListBoxItem (int row, juce::Graphics&, int width, int height, bool selected) override;
    void selectedRowsChanged (int row) override;
    void timerCallback() override;

    // Runs job on the pool; the function it returns runs on the message thread, unless the window is gone by then.
    void background (std::function<std::function<void()>()> job, juce::ThreadPool* on = nullptr);
    void setStatus (const juce::String& text, bool problem = false);
    void updateControls();
    void fetchPage();
    void fetchTone (int id);
    void fetchDetails();
    void startSignIn();
    void download (bool tryOne);
    void fetchSizes();
    // The selected tone's models together, once every size is known; -1 before.
    juce::int64 downloadBytes() const;
    // Where the guide's four steps go, each with room for its control.
    juce::Array<juce::Rectangle<int>> guideSteps() const;

    AmpStackProcessor& processor;
    t3k::Client client;
    juce::ThreadPool pool { 1 }; // after client: it stops (waiting for its jobs) before the client goes
    juce::ThreadPool sizePool { 1 }; // the models' sizes, apart so they never hold up the rest
    std::atomic<int> sizingFor { 0 }; // the tone whose sizes are being asked; another value stops it

    juce::TextButton closeButton { "Done" }, signInButton { "Sign in" }, signOutButton { "Sign out" },
        openSignInPage { "Open the sign-in page" }, saveKey { "Save and sign in" };
    juce::TextEditor keyEditor;
    juce::TextButton openKeysPage { "Open TONE3000 settings" }, pasteKey { "Paste" }, helpButton { "?" }, apiPage { "About the API" };
    bool guideShown = false;
    juce::String connectionProblem; // the last key / sign-in problem, for the state mark
    juce::TextButton trendingTab { "Trending" }, searchTab { "Search" }, favouritesTab { "Favourites" },
        downloadedTab { "Downloaded" }, storageTab { "Storage" };
    juce::ComboBox gearBox;
    juce::TextEditor searchBox;
    juce::ListBox list { "tones", this };
    PackRows packRows { *this };
    juce::ListBox packList { "packs", &packRows };
    juce::TextButton removeUnusedButton { "Remove unused" };
    juce::TextButton prevPage { "<" }, nextPage { ">" };
    juce::TextButton tryButton { "Try" }, downloadButton { "Download" }, favouriteButton { "Favourite" },
        webButton { "Open on tone3000.com" };

    t3k::Source source = t3k::Source::trending;
    t3k::Page page;
    std::map<int, t3k::Stored> stored; // downloaded tones by id
    t3k::Tone selected;
    juce::Array<t3k::Model> models;
    juce::Image picture;
    juce::String status;
    bool statusProblem = false;
    bool downloading = false;
    std::atomic<bool> stopRequested { false };
    int ticket = 0; // the newest list / tone request; older answers are dropped

    juce::Array<storage::Pack> packs;
    bool storageShown = false, scanning = false;

    // The kit item the window was opened for: its tone and the folder that gets the files.
    int kitToneId = 0;
    juce::File kitFolder;

    t3k::DeviceCode code;
    bool signingIn = false, polling = false;
    juce::int64 signInDeadline = 0;
};

} // namespace ampstack
