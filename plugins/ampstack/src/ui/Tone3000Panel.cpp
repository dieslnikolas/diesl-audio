#include "Tone3000Panel.h"

namespace ampstack
{

namespace
{
    constexpr int top = 122, listWidth = 500;

    juce::String count (int n)
    {
        return n >= 1000 ? juce::String (n / 1000.0, 1) + "k" : juce::String (n);
    }
} // namespace

Tone3000Panel::Tone3000Panel (AmpStackProcessor& p) : processor (p), client (p.getLibrary())
{
    closeButton.onClick = [this] { if (onClose) onClose(); };
    signInButton.setTooltip ("Signs in with your free TONE3000 account: the page opens in the browser, confirm the code there");
    signInButton.onClick = [this] { startSignIn(); };
    signOutButton.onClick = [this] {
        client.signOut();
        page = {};
        list.updateContent();
        setStatus ("Signed out.");
        updateControls();
    };
    openSignInPage.onClick = [this] {
        juce::URL (code.verificationUriComplete.isNotEmpty() ? code.verificationUriComplete : code.verificationUri).launchInDefaultBrowser();
    };
    keyEditor.setTextToShowWhenEmpty ("Publishable key (client_id)", palette::textDim);
    keyEditor.setFont (DieslLookAndFeel::font (14.0f));
    keyEditor.setIndents (10, 8);
    keyEditor.onReturnKey = [this] { saveKey.triggerClick(); };
    keyEditor.onTextChange = [this] { saveKey.setEnabled (keyEditor.getText().trim().isNotEmpty()); };
    saveKey.setTooltip ("Saves the key and starts the sign-in, which also checks that TONE3000 accepts the key");
    saveKey.onClick = [this] {
        const auto key = keyEditor.getText().trim();
        if (key.isEmpty())
            return;
        if (key.containsAnyOf (" \t\r\n"))
        {
            connectionProblem = "That does not look like a key (it has spaces in it). Copy only the Publishable key.";
            setStatus (connectionProblem, true);
            return;
        }
        client.setClientId (key);
        connectionProblem.clear();
        guideShown = false;
        updateControls();
        startSignIn();
    };
    openKeysPage.setTooltip ("Opens tone3000.com/settings in the browser, where your API keys are (sign in there with your free account)");
    openKeysPage.onClick = [] { juce::URL (juce::String (t3k::site) + "/settings").launchInDefaultBrowser(); };
    apiPage.setTooltip ("Opens tone3000.com/api: what the API is and its terms");
    apiPage.onClick = [] { juce::URL (juce::String (t3k::site) + "/api").launchInDefaultBrowser(); };
    pasteKey.setTooltip ("Pastes the key from the clipboard");
    pasteKey.onClick = [this] {
        keyEditor.setText (juce::SystemClipboard::getTextFromClipboard().trim(), true);
        keyEditor.grabKeyboardFocus();
    };
    helpButton.setTooltip ("How to connect AmpStack to TONE3000, step by step");
    helpButton.onClick = [this] { showGuide (! guideShown); };

    for (auto* tab : { &trendingTab, &searchTab, &favouritesTab, &downloadedTab, &storageTab })
    {
        tab->setRadioGroupId (1);
        tab->setClickingTogglesState (true);
        addAndMakeVisible (*tab);
    }
    trendingTab.setToggleState (true, juce::dontSendNotification);
    auto setSource = [this] (t3k::Source s) {
        source = s;
        storageShown = false;
        guideShown = false;
        page = {};
        updateControls();
        fetchPage();
    };
    trendingTab.onClick = [setSource] { setSource (t3k::Source::trending); };
    searchTab.onClick = [this, setSource] {
        setSource (t3k::Source::search);
        searchBox.grabKeyboardFocus();
    };
    favouritesTab.onClick = [setSource] { setSource (t3k::Source::favourites); };
    downloadedTab.onClick = [setSource] { setSource (t3k::Source::downloaded); };

    gearBox.addItemList ({ "All gear", "Amps", "Full rigs", "Pedals", "Cabinet IRs" }, 1);
    gearBox.setSelectedId (1, juce::dontSendNotification);
    gearBox.onChange = [this] {
        page = {};
        fetchPage();
    };
    searchBox.setTextToShowWhenEmpty ("Search: amp, pedal, cabinet, creator...", palette::textDim);
    searchBox.setFont (DieslLookAndFeel::font (15.0f));
    searchBox.setIndents (12, 7);
    storageTab.setTooltip ("The TONE3000 downloads in your library: how much room each takes and which ones are in use");
    storageTab.onClick = [this] { showStorageTab(); };
    searchBox.onReturnKey = [this] {
        source = t3k::Source::search;
        storageShown = false;
        searchTab.setToggleState (true, juce::dontSendNotification);
        page = {};
        fetchPage();
    };
    list.setRowHeight (52);
    list.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
    packList.setRowHeight (52);
    packList.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
    removeUnusedButton.setTooltip ("Deletes the downloads no preset, favourite or loaded file uses; asks first");
    removeUnusedButton.onClick = [this] {
        const auto question = removeUnusedQuestion();
        if (question.isEmpty())
            return;
        juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                          .withIconType (juce::MessageBoxIconType::QuestionIcon)
                                          .withTitle ("Remove unused downloads")
                                          .withMessage (question)
                                          .withButton ("Remove")
                                          .withButton ("Cancel")
                                          .withAssociatedComponent (this),
                                      [safe = juce::Component::SafePointer<Tone3000Panel> (this)] (int result) {
                                          if (result == 1 && safe != nullptr)
                                              safe->removeUnused();
                                      });
    };
    prevPage.onClick = [this] {
        page.page = juce::jmax (1, page.page - 1);
        fetchPage();
    };
    nextPage.onClick = [this] {
        page.page = juce::jmin (page.totalPages, page.page + 1);
        fetchPage();
    };

    tryButton.setTooltip ("Downloads one model of this tone into your library and plays it in its block right away");
    tryButton.onClick = [this] { download (true); };
    downloadButton.setTooltip ("Downloads every model of this tone into your library (with its creator and licence)");
    downloadButton.onClick = [this] {
        if (downloading)
            stopRequested = true;
        else
            download (false);
    };
    favouriteButton.setClickingTogglesState (true);
    favouriteButton.onClick = [this] {
        const auto id = selected.id;
        const bool on = favouriteButton.getToggleState();
        background ([this, id, on] {
            const auto r = client.setFavourite (id, on);
            return [this, r, id, on] {
                if (r.failed())
                    setStatus ("Favourite: " + r.getErrorMessage(), true);
                else if (selected.id == id)
                    selected.favourite = on;
                favouriteButton.setToggleState (selected.favourite, juce::dontSendNotification);
            };
        });
    };
    webButton.onClick = [this] {
        juce::URL (selected.url.isNotEmpty() ? selected.url : juce::String (t3k::site)).launchInDefaultBrowser();
    };

    for (auto* c : std::initializer_list<juce::Component*> { &closeButton, &signInButton, &signOutButton, &openSignInPage,
                                                              &saveKey, &keyEditor, &gearBox, &searchBox, &list, &prevPage,
                                                              &nextPage, &tryButton, &downloadButton, &favouriteButton, &webButton,
                                                              &packList, &removeUnusedButton, &openKeysPage, &pasteKey,
                                                              &helpButton, &apiPage })
        addAndMakeVisible (c);

    setVisible (false);
    setOpaque (true);
    updateControls();
}

Tone3000Panel::~Tone3000Panel()
{
    stopRequested = true;
    sizingFor = 0;
    sizePool.removeAllJobs (true, 30000);
    pool.removeAllJobs (true, 30000);
}

void Tone3000Panel::setOpen (bool open)
{
    setVisible (open);
    if (! open)
    {
        stopTimer();
        signingIn = false;
        return;
    }
    toFront (true);
    updateControls();
    if (storageShown)
        scanStorage();
    else if (page.tones.isEmpty() && kitToneId == 0)
        fetchPage();
}

void Tone3000Panel::openTone (int toneId, const juce::File& folder)
{
    kitToneId = toneId;
    kitFolder = folder;
    setOpen (true);
    t3k::Tone placeholder;
    placeholder.id = toneId;
    placeholder.url = juce::String (t3k::site) + "/tones/" + juce::String (toneId);
    showTone (placeholder, {});
    fetchTone (toneId);
}

juce::File Tone3000Panel::targetFolder() const
{
    if (selected.id != 0 && selected.id == kitToneId && kitFolder != juce::File())
        return kitFolder;
    if (const auto it = stored.find (selected.id); selected.id != 0 && it != stored.end() && it->second.folder.isDirectory())
        return it->second.folder;
    return t3k::folderFor (selected);
}

bool Tone3000Panel::isInLibrary (int row) const
{
    if (! juce::isPositiveAndBelow (row, page.tones.size()))
        return false;
    const auto it = stored.find (page.tones.getReference (row).id);
    return it != stored.end() && it->second.isComplete() && it->second.files > 0;
}

void Tone3000Panel::refreshStored()
{
    stored = t3k::findStored (storageRoots);
    list.repaint();
}

juce::String Tone3000Panel::signInProblem (const juce::String& error)
{
    const auto e = error.toLowerCase();
    if (e.contains ("no tone3000 key"))
        return "No key yet: follow the steps on the left to add one.";
    if (e.contains ("invalid_client") || e.contains ("client") || e.contains ("unknown key"))
        return "TONE3000 did not accept this key. Copy the Publishable key (client_id) from tone3000.com/settings, not the secret one.";
    if (e.contains ("no connection"))
        return "No connection to tone3000.com. Check the internet connection, then press Sign in again.";
    if (e.contains ("expired"))
        return "The sign-in code expired before it was confirmed. Press Sign in and confirm the code in the browser.";
    if (e.contains ("declined") || e.contains ("denied"))
        return "The sign-in was declined in the browser. Press Sign in to try again.";
    if (e.contains ("not allowed") || e.contains ("sign in again"))
        return "The sign-in is no longer valid. Press Sign in again.";
    if (e.contains ("slow down"))
        return error;
    return "Sign-in: " + error;
}

juce::String Tone3000Panel::getConnectionText() const
{
    if (client.getClientId().isEmpty())
        return "No key yet";
    if (connectionProblem.isNotEmpty())
        return "Problem";
    if (signingIn)
        return "Waiting for the browser";
    if (client.isSignedIn())
        return "Signed in as " + client.getUserName();
    return "Not signed in";
}

void Tone3000Panel::showGuide (bool show)
{
    guideShown = show;
    if (show && keyEditor.getText().isEmpty())
        keyEditor.setText (client.getClientId(), false);
    updateControls();
}

void Tone3000Panel::background (std::function<std::function<void()>()> job, juce::ThreadPool* on)
{
    (on != nullptr ? *on : pool).addJob ([safe = juce::Component::SafePointer<Tone3000Panel> (this), job] {
        auto done = job();
        juce::MessageManager::callAsync ([safe, done] {
            if (safe != nullptr)
                done();
        });
    });
}

void Tone3000Panel::setStatus (const juce::String& text, bool problem)
{
    status = text;
    statusProblem = problem;
    repaint();
}

void Tone3000Panel::updateControls()
{
    const bool hasKey = client.getClientId().isNotEmpty(), signedIn = client.isSignedIn();
    const bool guide = isGuideShown();
    // The guide's key steps while there is no working sign-in; signed in, it only explains.
    const bool keySteps = guide && ! signedIn && ! signingIn;
    for (auto* c : std::initializer_list<juce::Component*> { &keyEditor, &saveKey, &pasteKey, &openKeysPage })
        c->setVisible (keySteps);
    apiPage.setVisible (guide);
    saveKey.setEnabled (keyEditor.getText().trim().isNotEmpty());
    helpButton.setToggleState (guideShown, juce::dontSendNotification);
    list.setVisible (! guide && ! storageShown);
    packList.setVisible (! guide && storageShown);
    removeUnusedButton.setVisible (! guide && storageShown);
    // The Storage tab has its total and Remove unused where the gear filter and the search box are.
    gearBox.setVisible (! storageShown);
    searchBox.setVisible (! storageShown);
    signInButton.setVisible (hasKey && ! signedIn && ! signingIn && ! keySteps);
    openSignInPage.setVisible (signingIn);
    signOutButton.setVisible (signedIn);

    const bool tone = selected.id != 0 && selected.title.isNotEmpty();
    const bool playable = tone && t3k::isPlayable (selected);
    tryButton.setEnabled (signedIn && playable && ! downloading && t3k::pickModel (models) >= 0);
    downloadButton.setEnabled (downloading || (signedIn && playable && ! models.isEmpty()));
    downloadButton.setButtonText (downloading ? "Stop" : "Download");
    favouriteButton.setEnabled (signedIn && tone);
    favouriteButton.setToggleState (selected.favourite, juce::dontSendNotification);
    webButton.setEnabled (selected.id != 0 || ! signedIn);
    for (auto* c : std::initializer_list<juce::Component*> { &trendingTab, &searchTab, &favouritesTab, &downloadedTab, &gearBox, &searchBox })
        c->setEnabled (signedIn);
    prevPage.setVisible (page.totalPages > 1);
    nextPage.setVisible (page.totalPages > 1);
    prevPage.setEnabled (page.page > 1);
    nextPage.setEnabled (page.page < page.totalPages);
    resized();
    repaint();
}

void Tone3000Panel::fetchPage()
{
    if (! client.isSignedIn())
        return;
    static const char* gears[] { "", "amp", "full-rig", "pedal", "ir" };
    const auto gear = juce::String (gears[juce::jlimit (0, 4, gearBox.getSelectedId() - 1)]);
    const auto query = searchBox.getText().trim();
    if (source == t3k::Source::search && query.isEmpty())
    {
        setStatus ("Type what you are looking for and press Enter.");
        return;
    }
    const auto s = source;
    const int number = juce::jmax (1, page.page), mine = ++ticket;
    setStatus ("Loading...");
    background ([this, s, query, gear, number, mine] {
        auto out = std::make_shared<t3k::Page>();
        const auto r = client.list (s, query, gear, number, *out);
        return [this, r, out, mine] {
            if (mine != ticket)
                return;
            if (r.failed())
                return setStatus (r.getErrorMessage(), true);
            showPage (*out);
            setStatus (out->tones.isEmpty() ? "Nothing here." : juce::String (out->total) + " tones");
        };
    });
}

void Tone3000Panel::fetchTone (int id)
{
    if (! client.isSignedIn())
    {
        setStatus (client.getClientId().isEmpty() ? "Follow the steps on the left to add a key and sign in (free), then download this tone here (or open it on tone3000.com)."
                                                  : "Sign in (free) to download this tone here, or open it on tone3000.com.");
        return;
    }
    const int mine = ++ticket;
    setStatus ("Loading the tone...");
    background ([this, id, mine] {
        auto tone = std::make_shared<t3k::Tone>();
        const auto r = client.tone (id, *tone);
        return [this, r, tone, mine] {
            if (mine != ticket)
                return;
            if (r.failed())
                return setStatus (r.getErrorMessage(), true);
            showTone (*tone, {});
            fetchDetails();
        };
    });
}

void Tone3000Panel::fetchDetails()
{
    if (! client.isSignedIn() || selected.id == 0)
        return;
    const auto tone = selected;
    background ([this, tone] {
        auto found = std::make_shared<juce::Array<t3k::Model>>();
        const auto r = client.models (tone.id, *found);
        auto image = std::make_shared<juce::Image>();
        if (! tone.images.isEmpty() && tone.images[0].startsWith ("https://"))
            if (auto stream = juce::URL (tone.images[0]).createInputStream (
                    juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress).withConnectionTimeoutMs (10000)))
                *image = juce::ImageFileFormat::loadFrom (*stream);
        return [this, r, found, image, id = tone.id] {
            if (selected.id != id)
                return;
            if (r.failed())
                setStatus ("Models: " + r.getErrorMessage(), true);
            models = *found;
            picture = *image;
            updateControls();
            fetchSizes();
        };
    });
}

void Tone3000Panel::fetchSizes()
{
    if (models.isEmpty() || ! client.isSignedIn())
        return;
    // Asked on a pool of its own, so a tone with many models does not hold up Try, Download or the list. A tone
    // picked after this one stops it.
    const auto id = selected.id;
    sizingFor = id;
    auto asked = std::make_shared<juce::Array<t3k::Model>>();
    for (int i = 0; i < juce::jmin (models.size(), 120); ++i)
        asked->add (models.getReference (i));
    background ([this, id, asked] {
        client.sizes (*asked, [this, id] { return sizingFor.load() == id; });
        return [this, id, asked] {
            if (selected.id != id)
                return;
            for (auto& m : models)
                for (const auto& a : *asked)
                    if (a.id == m.id && a.bytes >= 0)
                        m.bytes = a.bytes;
            repaint();
        };
    }, &sizePool);
}

juce::int64 Tone3000Panel::downloadBytes() const
{
    juce::int64 total = 0;
    for (const auto& m : models)
    {
        if (m.bytes < 0)
            return -1;
        total += m.bytes;
    }
    return models.isEmpty() ? -1 : total;
}

void Tone3000Panel::showPage (const t3k::Page& p)
{
    page = p;
    refreshStored();
    list.updateContent();
    list.deselectAllRows();
    updateControls();
}

void Tone3000Panel::showTone (const t3k::Tone& tone, const juce::Array<t3k::Model>& m)
{
    selected = tone;
    models = m;
    picture = {};
    sizingFor = 0;
    updateControls();
}

void Tone3000Panel::selectedRowsChanged (int row)
{
    if (! juce::isPositiveAndBelow (row, page.tones.size()))
        return;
    showTone (page.tones[row], {});
    fetchDetails();
}

void Tone3000Panel::startSignIn()
{
    setStatus ("Asking TONE3000 for a sign-in code...");
    background ([this] {
        auto c = std::make_shared<t3k::DeviceCode>();
        const auto r = client.startSignIn (*c);
        return [this, r, c] {
            if (r.failed())
            {
                connectionProblem = signInProblem (r.getErrorMessage());
                if (! r.getErrorMessage().containsIgnoreCase ("no connection"))
                    guideShown = true; // the key is the likely culprit: show the steps with the key in them
                setStatus (connectionProblem, true);
                return updateControls();
            }
            connectionProblem.clear();
            code = *c;
            signingIn = true;
            signInDeadline = juce::Time::currentTimeMillis() + (juce::int64) code.expiresIn * 1000;
            openSignInPage.triggerClick();
            setStatus ("Confirm the code " + code.userCode + " on the TONE3000 page in your browser.");
            updateControls();
            startTimer (code.interval * 1000);
        };
    });
}

void Tone3000Panel::timerCallback()
{
    if (! signingIn || polling)
        return;
    if (juce::Time::currentTimeMillis() > signInDeadline)
    {
        stopTimer();
        signingIn = false;
        connectionProblem = signInProblem ("expired");
        setStatus (connectionProblem, true);
        updateControls();
        return;
    }
    polling = true;
    const auto c = code;
    background ([this, c] {
        auto error = std::make_shared<juce::String>();
        const auto result = client.pollSignIn (c, *error);
        return [this, result, error] {
            polling = false;
            using Poll = t3k::Client::Poll;
            if (result == Poll::pending || ! signingIn)
                return;
            if (result == Poll::slowDown)
            {
                code.interval += 5;
                startTimer (code.interval * 1000);
                return;
            }
            stopTimer();
            signingIn = false;
            if (result == Poll::done)
            {
                connectionProblem.clear();
                guideShown = false;
                setStatus ("Signed in as " + client.getUserName() + ".");
                if (kitToneId != 0 && selected.id == kitToneId)
                    fetchTone (kitToneId);
                else
                    fetchPage();
            }
            else
            {
                connectionProblem = signInProblem (result == Poll::denied ? "declined" : result == Poll::expired ? "expired" : *error);
                setStatus (connectionProblem, true);
            }
            updateControls();
        };
    });
}

void Tone3000Panel::download (bool tryOne)
{
    juce::Array<t3k::Model> chosen;
    if (tryOne)
    {
        if (const int i = t3k::pickModel (models); i >= 0)
            chosen.add (models[i]);
    }
    else
        chosen = models;
    if (chosen.isEmpty() || downloading)
        return;

    const auto tone = selected;
    const auto folder = targetFolder();
    downloading = true;
    stopRequested = false;
    setStatus ("Downloading " + tone.title + "...");
    updateControls();
    background ([this, tone, folder, chosen, tryOne] {
        auto written = std::make_shared<juce::Array<juce::File>>();
        juce::Component::SafePointer<Tone3000Panel> safe (this);
        const auto r = client.download (tone, chosen, folder, [this, safe, title = tone.title] (int done, int total) {
            if (total > 1)
                juce::MessageManager::callAsync ([safe, title, done, total] {
                    if (safe != nullptr)
                        safe->setStatus ("Downloading " + title + ": " + juce::String (done) + " of " + juce::String (total));
                });
            auto* job = juce::ThreadPoolJob::getCurrentThreadPoolJob();
            return ! stopRequested && (job == nullptr || ! job->shouldExit());
        }, *written);
        return [this, r, written, tone, folder, tryOne] {
            downloading = false;
            const auto kind = t3k::kindFor (tone);
            if (tone.gear != "space")
                processor.getLibrary().rescan (kind);
            if (r.failed())
                setStatus (r.getErrorMessage() == "stopped" ? "Stopped; " + juce::String (written->size()) + " files kept in " + folder.getFileName()
                                                            : r.getErrorMessage(),
                           r.getErrorMessage() != "stopped");
            else if (tryOne && ! written->isEmpty())
            {
                if (tone.gear == "space")
                    processor.loadSpace (written->getFirst());
                else
                    processor.loadFile (kind, written->getFirst());
                setStatus ("Playing " + written->getFirst().getFileNameWithoutExtension() + " from " + tone.title
                           + ". Download gets all " + juce::String (models.size()) + " models.");
            }
            else
                setStatus ("All " + juce::String (written->size()) + (written->size() == 1 ? " file is" : " files are") + " in "
                           + folder.getFileName() + ".");
            if (storageShown)
                scanStorage();
            refreshStored();
            updateControls();
        };
    });
}

void Tone3000Panel::showStorageTab()
{
    storageShown = true;
    guideShown = false;
    ++ticket; // a list answer still on its way does not take the window back
    updateControls();
    scanStorage();
}

juce::StringArray Tone3000Panel::storageReferences() const
{
    juce::StringArray loaded;
    if (const auto state = processor.createStateXml (true))
        loaded = storage::referencesIn (*state);
    return storage::references (processor.getLibrary(), processor.getPresets().getUserDirectory().getParentDirectory(), loaded);
}

void Tone3000Panel::scanStorage()
{
    if (scanning)
        return;
    scanning = true;
    setStatus ("Reading the library...");
    updateControls();
    // The references come from the processor and the library (message thread); sizing the folders runs on the pool.
    background ([refs = storageReferences(), roots = storageRoots, this] {
        auto found = std::make_shared<juce::Array<storage::Pack>> (storage::scan (refs, roots));
        return [this, found] {
            scanning = false;
            showStorage (*found);
        };
    });
}

void Tone3000Panel::showStorage (const juce::Array<storage::Pack>& p)
{
    packs = p;
    packList.updateContent();
    packList.repaint();
    int used = 0;
    for (const auto& pack : packs)
        used += pack.inUse ? 1 : 0;
    if (storageShown)
        setStatus (packs.isEmpty() ? juce::String()
                                   : juce::String (used) + " of " + juce::String (packs.size())
                                         + " in use by a preset, a favourite or what plays now; the rest can go.");
    updateControls();
}

juce::String Tone3000Panel::removeUnusedQuestion() const
{
    juce::Array<storage::Pack> unused;
    for (const auto& p : packs)
        if (! p.inUse)
            unused.add (p);
    if (unused.isEmpty())
        return {};
    // Largest first, as listed; a long tail is summed up so the question still fits on the screen.
    constexpr int shown = 20;
    juce::StringArray lines;
    for (int i = 0; i < juce::jmin (shown, unused.size()); ++i)
        lines.add (unused[i].title + " (" + unused[i].folder.getParentDirectory().getFileName() + ", "
                   + storage::sizeText (unused[i].bytes) + ")");
    if (unused.size() > shown)
    {
        juce::Array<storage::Pack> rest;
        for (int i = shown; i < unused.size(); ++i)
            rest.add (unused[i]);
        lines.add ("and " + juce::String (rest.size()) + " smaller ones (" + storage::sizeText (storage::totalBytes (rest)) + ")");
    }
    return "This deletes " + juce::String (unused.size()) + (unused.size() == 1 ? " download" : " downloads") + " ("
           + storage::sizeText (storage::totalBytes (unused)) + ") from your library:\n\n" + lines.joinIntoString ("\n")
           + "\n\nPacks a preset, a favourite or the loaded files use stay, and so do your own captures. "
             "You can download a removed tone again.";
}

juce::int64 Tone3000Panel::removeUnused()
{
    // Checked again: something may have been loaded from a pack since the list was read.
    const auto refs = storageReferences();
    auto checked = packs;
    for (auto& p : checked)
        p.inUse = p.inUse || storage::isUsed (p.folder, refs);
    const auto freed = storage::removeUnused (checked, storageRoots);
    for (auto kind : { Library::Kind::amp, Library::Kind::pedal, Library::Kind::cab })
        processor.getLibrary().rescan (kind);

    juce::Array<storage::Pack> left;
    for (const auto& p : checked)
        if (p.folder.isDirectory())
            left.add (p);
    const int removed = checked.size() - left.size();
    showStorage (left);
    setStatus ("Removed " + juce::String (removed) + (removed == 1 ? " download, " : " downloads, ") + storage::sizeText (freed)
               + " freed.");
    return freed;
}

void Tone3000Panel::PackRows::paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool isSelected)
{
    if (! juce::isPositiveAndBelow (row, owner.packs.size()))
        return;
    const auto& p = owner.packs.getReference (row);
    auto r = juce::Rectangle<int> (width, height).reduced (2, 3);
    g.setColour (isSelected ? palette::panelRaised : palette::panel);
    g.fillRoundedRectangle (r.toFloat(), 8.0f);
    r = r.reduced (12, 5);

    // The size on the right, the in-use badge before it.
    auto right = r.removeFromRight (150);
    g.setColour (palette::text);
    g.setFont (DieslLookAndFeel::font (14.0f, true));
    g.drawText (storage::sizeText (p.bytes), right.removeFromRight (74), juce::Justification::centredRight);
    if (p.inUse)
    {
        const auto badge = right.withSizeKeepingCentre (62, 20).toFloat();
        g.setColour (palette::accent);
        g.drawRoundedRectangle (badge.reduced (0.5f), 10.0f, 1.0f);
        g.setFont (DieslLookAndFeel::font (11.0f, true));
        g.drawText ("IN USE", badge, juce::Justification::centred);
    }

    g.setColour (palette::text);
    g.setFont (DieslLookAndFeel::font (14.5f, true));
    auto line = r.removeFromTop (r.getHeight() / 2);
    g.drawFittedText (p.title, line, juce::Justification::bottomLeft, 1, 0.8f);
    g.setColour (palette::textDim);
    g.setFont (DieslLookAndFeel::font (12.5f));
    juce::StringArray parts { p.creator, p.folder.getParentDirectory().getFileName(),
                              juce::String (p.files) + (p.files == 1 ? " file" : " files") };
    parts.removeEmptyStrings();
    g.drawFittedText (parts.joinIntoString ("  |  "), r, juce::Justification::topLeft, 1, 0.8f);
}

void Tone3000Panel::paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool isSelected)
{
    if (! juce::isPositiveAndBelow (row, page.tones.size()))
        return;
    const auto& t = page.tones.getReference (row);
    auto r = juce::Rectangle<int> (width, height).reduced (2, 3);
    g.setColour (isSelected ? palette::panelRaised : palette::panel);
    g.fillRoundedRectangle (r.toFloat(), 8.0f);
    if (isSelected)
    {
        g.setColour (palette::accent.withAlpha (0.8f));
        g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 8.0f, 1.2f);
    }
    r = r.reduced (12, 5);
    const bool playable = t3k::isPlayable (t);
    g.setColour (playable ? palette::text : palette::textDim);
    g.setFont (DieslLookAndFeel::font (14.5f, true));
    auto line = r.removeFromTop (r.getHeight() / 2);
    if (const auto it = stored.find (t.id); it != stored.end() && it->second.files > 0)
    {
        // Complete: "in library" and its size on disk; a part of it: how many of the models are in.
        const auto& st = it->second;
        g.setFont (DieslLookAndFeel::font (12.0f));
        g.setColour (st.isComplete() ? palette::accent : palette::textDim);
        g.drawText (st.isComplete() ? "in library, " + storage::sizeText (st.bytes)
                                    : juce::String (st.models.size()) + " of " + juce::String (st.total) + " in",
                    line.removeFromRight (130), juce::Justification::centredRight);
        g.setColour (palette::text);
        g.setFont (DieslLookAndFeel::font (14.5f, true));
    }
    g.drawFittedText (t.title, line, juce::Justification::bottomLeft, 1, 0.8f);
    g.setColour (palette::textDim);
    g.setFont (DieslLookAndFeel::font (12.5f));
    juce::StringArray parts { t.creator, t3k::gearLabel (t.gear), t.format.toUpperCase() };
    if (! playable)
        parts.set (2, t.format.toUpperCase() + " (not playable here)");
    parts.add (count (t.downloads) + " downloads");
    parts.removeEmptyStrings();
    g.drawFittedText (parts.joinIntoString ("  |  "), r, juce::Justification::topLeft, 1, 0.8f);
}

void Tone3000Panel::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    g.setColour (palette::background);
    g.fillRoundedRectangle (bounds, 12.0f);
    g.setColour (palette::outline);
    g.drawRoundedRectangle (bounds.reduced (0.5f), 12.0f, 1.0f);

    auto area = getLocalBounds().reduced (40, 26);
    auto head = area.removeFromTop (32);
    g.setColour (palette::text);
    g.setFont (DieslLookAndFeel::font (24.0f, true));
    g.drawText ("TONE3000", head, juce::Justification::centredLeft);
    g.setColour (palette::textDim);
    g.setFont (DieslLookAndFeel::font (13.0f));
    g.drawText ("Powered by TONE3000", head.withTrimmedLeft (140), juce::Justification::centredLeft);
    // The state mark: a dot (grey no key, amber not signed in yet, green signed in, red a problem) and its words.
    {
        auto right = head.withTrimmedRight (40 + (client.isSignedIn() || ! signingIn ? 110 : 200));
        if (signingIn)
        {
            g.setColour (palette::accent);
            g.setFont (DieslLookAndFeel::font (18.0f, true));
            g.drawText (code.userCode, right.removeFromRight (110), juce::Justification::centredRight);
            right.removeFromRight (10);
        }
        const auto text = getConnectionText();
        const auto colour = client.getClientId().isEmpty() ? palette::textDim
                            : connectionProblem.isNotEmpty() ? palette::danger
                            : client.isSignedIn()            ? palette::on
                                                             : palette::accent;
        g.setFont (DieslLookAndFeel::font (13.0f));
        const int width = juce::roundToInt (juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), text)) + 4;
        g.setColour (palette::textDim);
        g.drawText (text, right.removeFromRight (width), juce::Justification::centredRight);
        right.removeFromRight (8);
        g.setColour (colour);
        g.fillEllipse (right.removeFromRight (10).withSizeKeepingCentre (10, 10).toFloat());
    }

    // The list, or what to do before there is one.
    const auto listArea = juce::Rectangle<int> (40, top, listWidth, getHeight() - top - 70);
    if (isGuideShown())
    {
        g.setColour (palette::panel);
        g.fillRoundedRectangle (listArea.toFloat(), 8.0f);
        auto r = listArea.reduced (20, 16);
        g.setColour (palette::text);
        g.setFont (DieslLookAndFeel::font (16.0f, true));
        g.drawText ("Connect TONE3000", r.removeFromTop (24), juce::Justification::centredLeft);
        g.setColour (palette::textDim);
        g.setFont (DieslLookAndFeel::font (13.0f));
        g.drawFittedText ("TONE3000 is a free library of amp, pedal and cabinet captures. AmpStack downloads them for you "
                          "once it is connected: a key that names your app, then a sign-in with your own account.",
                          r.removeFromTop (54), juce::Justification::topLeft, 3);
        const auto steps = guideSteps();
        const bool signedIn = client.isSignedIn();
        juce::StringArray texts { "Open tone3000.com/settings (sign in there, the account is free) and create an API key.",
                                  "Copy the Publishable key (client_id). Not the secret key: that one stays on the website.",
                                  "Paste it here.",
                                  "Save it. The browser opens: confirm the code you see in the top bar, and you are in." };
        if (signedIn)
        {
            texts.clearQuick();
            texts.add ("Done: AmpStack has a key.");
            texts.add ({});
            texts.add ({});
            texts.add ("Signed in as " + client.getUserName() + ". Sign out at the top right to switch accounts.");
        }
        for (int i = 0; i < steps.size(); ++i)
        {
            auto step = steps.getReference (i);
            if (texts[i].isEmpty())
                continue;
            auto number = step.removeFromLeft (28).removeFromTop (24).toFloat();
            g.setColour (palette::accent);
            g.drawEllipse (number.withSizeKeepingCentre (22, 22).reduced (0.5f), 1.2f);
            g.setFont (DieslLookAndFeel::font (12.5f, true));
            g.drawText (juce::String (i + 1), number, juce::Justification::centred);
            g.setColour (palette::text);
            g.setFont (DieslLookAndFeel::font (13.5f));
            g.drawFittedText (texts[i], step.removeFromTop (24).withTrimmedLeft (6), juce::Justification::centredLeft, 1, 0.8f);
        }
        if (connectionProblem.isNotEmpty())
        {
            g.setColour (palette::danger);
            g.setFont (DieslLookAndFeel::font (13.0f));
            g.drawFittedText (connectionProblem, juce::Rectangle<int> (listArea.getX() + 20, apiPage.getY() - 52, listArea.getWidth() - 40, 44),
                              juce::Justification::bottomLeft, 2);
        }
    }
    else if (storageShown)
    {
        if (packs.isEmpty())
        {
            g.setColour (palette::panel);
            g.fillRoundedRectangle (listArea.toFloat(), 8.0f);
            g.setColour (palette::textDim);
            g.setFont (DieslLookAndFeel::font (14.0f));
            g.drawFittedText (scanning ? "Reading the library..."
                                       : "No TONE3000 downloads in your library yet. Download a tone and it shows up here with its size.",
                              listArea.reduced (20), juce::Justification::centred, 4);
        }
        // The total where the search box is in the other tabs.
        g.setColour (palette::text);
        g.setFont (DieslLookAndFeel::font (15.0f, true));
        if (! packs.isEmpty())
            g.drawText (storage::sizeText (storage::totalBytes (packs)) + " in " + juce::String (packs.size())
                            + (packs.size() == 1 ? " download" : " downloads"),
                        searchBox.getBounds().withTrimmedRight (removeUnusedButton.getWidth() + 10), juce::Justification::centredLeft);
    }
    else if (page.tones.isEmpty())
    {
        g.setColour (palette::panel);
        g.fillRoundedRectangle (listArea.toFloat(), 8.0f);
        g.setColour (palette::textDim);
        g.setFont (DieslLookAndFeel::font (14.0f));
        const juce::String hint = client.getClientId().isEmpty()
            ? "AmpStack needs the publishable key of a TONE3000 API app before it can sign in. Create one (free) on "
              "tone3000.com under Settings > API and paste it above.\n\nWithout it, Open on tone3000.com downloads in the browser."
            : ! client.isSignedIn() ? "Sign in with your free TONE3000 account to browse and download amps, pedals and cabinets "
                                      "here. The files go into your library, with the creator and licence next to them."
                                    : "No tones to show.";
        g.drawFittedText (hint, listArea.reduced (20), juce::Justification::centred, 8);
    }

    // The preview of the selected tone.
    auto preview = juce::Rectangle<int> (40 + listWidth + 24, top, getWidth() - 80 - listWidth - 24, getHeight() - top - 70);
    g.setColour (palette::panel);
    g.fillRoundedRectangle (preview.toFloat(), 8.0f);
    preview = preview.reduced (18);
    if (selected.id == 0)
    {
        g.setColour (palette::textDim);
        g.setFont (DieslLookAndFeel::font (14.0f));
        g.drawFittedText ("Pick a tone to see it here.", preview, juce::Justification::centred, 2);
    }
    else
    {
        auto upper = preview.removeFromTop (150);
        auto image = upper.removeFromLeft (150);
        upper.removeFromLeft (16);
        g.setColour (palette::panelRaised);
        g.fillRoundedRectangle (image.toFloat(), 6.0f);
        if (picture.isValid())
            g.drawImageWithin (picture, image.getX(), image.getY(), image.getWidth(), image.getHeight(), juce::RectanglePlacement::centred);
        else
        {
            g.setColour (palette::textDim);
            g.setFont (DieslLookAndFeel::font (13.0f));
            g.drawText (t3k::gearLabel (selected.gear), image, juce::Justification::centred);
        }

        g.setColour (palette::text);
        g.setFont (DieslLookAndFeel::font (18.0f, true));
        g.drawFittedText (selected.title.isNotEmpty() ? selected.title : "Tone " + juce::String (selected.id), upper.removeFromTop (48),
                          juce::Justification::topLeft, 2);
        g.setFont (DieslLookAndFeel::font (13.5f));
        g.setColour (palette::textDim);
        auto row = [&] (const juce::String& label, const juce::String& value, juce::Colour colour) {
            if (value.isEmpty())
                return;
            auto r = upper.removeFromTop (20);
            g.setColour (palette::textDim);
            g.drawText (label, r.removeFromLeft (64), juce::Justification::centredLeft);
            g.setColour (colour);
            g.drawFittedText (value, r, juce::Justification::centredLeft, 1, 0.8f);
        };
        row ("By", selected.creator, palette::text);
        juce::StringArray gear { t3k::gearLabel (selected.gear), selected.format.toUpperCase() };
        gear.removeEmptyStrings();
        row ("Gear", gear.joinIntoString ("  |  "), palette::text);
        row ("Licence", selected.title.isNotEmpty() ? t3k::licenceLabel (selected.licence) : juce::String(), palette::text);
        if (selected.title.isNotEmpty())
            row ("Used", count (selected.downloads) + " downloads, " + count (selected.favourites) + " favourites", palette::textDim);

        preview.removeFromTop (12);
        juce::StringArray lines;
        if (! t3k::isPlayable (selected) && selected.title.isNotEmpty())
            lines.add ("AmpStack plays NAM captures and IRs; this tone is " + selected.format.toUpperCase() + ".");
        if (! selected.makes.isEmpty())
            lines.add ("Gear: " + selected.makes.joinIntoString (", "));
        if (! selected.tags.isEmpty())
            lines.add ("Tags: " + selected.tags.joinIntoString (", "));
        if (! models.isEmpty())
        {
            // Sizes where TONE3000's file host gave them, nothing where it did not; the total only once all are known.
            juce::StringArray names;
            for (const auto& m : models)
                names.add (m.bytes >= 0 ? m.name + " (" + storage::sizeText (m.bytes) + ")" : m.name);
            const auto total = downloadBytes();
            lines.add (juce::String (models.size()) + (models.size() == 1 ? " model" : " models")
                       + (total >= 0 ? ", " + storage::sizeText (total) : juce::String()) + ": " + names.joinIntoString (", "));
        }
        if (const auto it = stored.find (selected.id); it != stored.end() && it->second.files > 0)
            lines.add ("In your library: " + (it->second.isComplete() ? juce::String ("complete") : juce::String (it->second.models.size()) + " of "
                                                                                                    + juce::String (it->second.total) + " models")
                       + ", " + storage::sizeText (it->second.bytes) + " in " + it->second.folder.getFileName() + ".");
        if (selected.id == kitToneId && kitFolder != juce::File())
            lines.add ("For the Sound kit: the files go into " + kitFolder.getParentDirectory().getFileName() + "/" + kitFolder.getFileName() + ".");
        g.setColour (palette::textDim);
        g.setFont (DieslLookAndFeel::font (13.0f));
        const auto info = lines.joinIntoString ("\n");
        auto infoArea = preview.removeFromTop (juce::jmin (preview.getHeight() - 60, 20 * lines.size() + 4));
        g.drawFittedText (info, infoArea, juce::Justification::topLeft, lines.size() + 2, 0.85f);
        if (selected.description.isNotEmpty())
        {
            g.setColour (palette::text.withAlpha (0.8f));
            g.drawFittedText (selected.description, preview.withTrimmedBottom (52).withTrimmedTop (6), juce::Justification::topLeft, 8, 0.9f);
        }
    }

    if (status.isNotEmpty())
    {
        g.setFont (DieslLookAndFeel::font (13.0f));
        g.setColour (statusProblem ? palette::danger : palette::textDim);
        g.drawFittedText (status, juce::Rectangle<int> (40, getHeight() - 56, getWidth() - 80 - 300, 36), juce::Justification::centredLeft, 2);
    }
}

juce::Array<juce::Rectangle<int>> Tone3000Panel::guideSteps() const
{
    // Below the guide's title and intro; steps 1, 3 and 4 have a control under their line.
    auto r = juce::Rectangle<int> (40, top, listWidth, getHeight() - top - 70).reduced (20, 16).withTrimmedTop (24 + 54 + 6);
    juce::Array<juce::Rectangle<int>> out;
    for (int h : { 66, 30, 68, 66 })
    {
        out.add (r.removeFromTop (h));
        r.removeFromTop (6);
    }
    return out;
}

void Tone3000Panel::resized()
{
    auto area = getLocalBounds().reduced (40, 26);
    auto head = area.removeFromTop (32);
    helpButton.setBounds (head.removeFromRight (32));
    head.removeFromRight (8);
    signOutButton.setBounds (head.removeFromRight (100));
    signInButton.setBounds (juce::Rectangle<int> (100, 32).withPosition (head.getRight() - 100, head.getY()));
    openSignInPage.setBounds (juce::Rectangle<int> (190, 32).withPosition (head.getRight() - 190, head.getY()));

    // The guide's controls, each under its step.
    const auto steps = guideSteps();
    openKeysPage.setBounds (steps[0].withTrimmedLeft (34).withTrimmedTop (28).withHeight (30).withWidth (220));
    auto keyRow = steps[2].withTrimmedLeft (34).withTrimmedTop (28).withHeight (32);
    pasteKey.setBounds (keyRow.removeFromRight (80));
    keyRow.removeFromRight (8);
    keyEditor.setBounds (keyRow);
    saveKey.setBounds (steps[3].withTrimmedLeft (34).withTrimmedTop (28).withHeight (30).withWidth (170));
    const auto listArea = juce::Rectangle<int> (40, top, listWidth, getHeight() - top - 70).reduced (20, 16);
    apiPage.setBounds (listArea.withTop (listArea.getBottom() - 30).withWidth (150));

    area.removeFromTop (14);
    auto bar = area.removeFromTop (32);
    for (auto* tab : { &trendingTab, &searchTab, &favouritesTab, &downloadedTab, &storageTab })
    {
        tab->setBounds (bar.removeFromLeft (tab == &downloadedTab || tab == &favouritesTab ? 108 : 92));
        bar.removeFromLeft (6);
    }
    bar.removeFromLeft (10);
    gearBox.setBounds (bar.removeFromLeft (140));
    bar.removeFromLeft (10);
    searchBox.setBounds (bar);
    removeUnusedButton.setBounds (bar.removeFromRight (220));

    list.setBounds (40, top, listWidth, getHeight() - top - 70);
    packList.setBounds (list.getBounds());
    auto previewButtons = juce::Rectangle<int> (40 + listWidth + 24, top, getWidth() - 80 - listWidth - 24, getHeight() - top - 70)
                              .reduced (18)
                              .removeFromBottom (34);
    tryButton.setBounds (previewButtons.removeFromLeft (80));
    previewButtons.removeFromLeft (8);
    downloadButton.setBounds (previewButtons.removeFromLeft (110));
    previewButtons.removeFromLeft (8);
    favouriteButton.setBounds (previewButtons.removeFromLeft (100));
    webButton.setBounds (previewButtons.removeFromRight (180));

    auto bottom = getLocalBounds().reduced (40, 20).removeFromBottom (36);
    closeButton.setBounds (bottom.removeFromRight (120));
    bottom.removeFromRight (16);
    nextPage.setBounds (bottom.removeFromRight (40));
    bottom.removeFromRight (6);
    prevPage.setBounds (bottom.removeFromRight (40));
}

} // namespace ampstack
