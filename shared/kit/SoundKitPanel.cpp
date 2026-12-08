#include "SoundKitPanel.h"

#include "shared/ui/LookAndFeel.h"

namespace diesl
{

namespace
{
    constexpr int top = 128;
    constexpr int belowList = 100; // the status line and the Done bar

    juce::String sizeText (juce::int64 bytes)
    {
        return bytes >= 1000000000 ? juce::String ((double) bytes / 1.0e9, 1) + " GB"
               : bytes >= 1000000  ? juce::String ((double) bytes / 1.0e6, 1) + " MB"
                                   : juce::String (juce::jmax ((juce::int64) 1, bytes / 1000)) + " KB";
    }

    void unpackZips (const KitItem& item)
    {
        if (item.type == KitItem::Type::archive)
            return; // its install function unpacks it
        for (const auto& entry : juce::RangedDirectoryIterator (item.directory(), true, "*.zip", juce::File::findFiles))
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
} // namespace

KitReadiness kitReadiness (const KitItems& items)
{
    KitReadiness r;
    for (const auto& item : items)
        if (! item.optional)
        {
            ++r.required;
            r.ready += isKitItemThere (item) ? 1 : 0;
        }
    return r;
}

SoundKitButton::SoundKitButton (KitItems k) : items (std::move (k))
{
    setTooltip ("Sound kit: the free downloads this plugin plays, with Download, Check and the folder they go into");
    update();
    startTimer (2000);
}

void SoundKitButton::update()
{
    const auto r = kitReadiness (items);
    warning = ! r.complete();
    setButtonText (warning ? "SOUND KIT " + juce::String (r.ready) + "/" + juce::String (r.required) : juce::String ("SOUND KIT"));
    setColour (juce::TextButton::buttonColourId, warning ? palette::off.withAlpha (0.25f) : palette::panelRaised);
    setColour (juce::TextButton::textColourOffId, warning ? palette::text : palette::textDim);
    setTooltip (warning ? "Some downloads the presets need are not there yet. Click to see what, and get them in one go."
                        : "Sound kit: the free downloads this plugin plays, with Download, Check and the folder they go into");
}

// --- The TONE3000 sign-in, for the plugins without AmpStack's TONE3000 window -----------------------------

class SoundKitPanel::Connect : public juce::Component, private juce::Timer
{
public:
    explicit Connect (SoundKitPanel& p) : panel (p), client (p.client)
    {
        for (auto* b : { &openKeys, &paste, &save, &openPage, &cancel })
            addAndMakeVisible (b);
        addAndMakeVisible (keyEditor);
        keyEditor.setTextToShowWhenEmpty ("Publishable key (client_id)", palette::textDim);
        keyEditor.setColour (juce::TextEditor::backgroundColourId, palette::background);
        keyEditor.setColour (juce::TextEditor::outlineColourId, palette::outline);
        keyEditor.setColour (juce::TextEditor::textColourId, palette::text);
        keyEditor.onTextChange = [this] { save.setEnabled (keyEditor.getText().trim().isNotEmpty() || client.getClientId().isNotEmpty()); };
        openKeys.setTooltip ("Opens tone3000.com/settings, where your API keys are (sign in there with your free account)");
        openKeys.onClick = [] { juce::URL (juce::String (t3k::site) + "/settings").launchInDefaultBrowser(); };
        paste.onClick = [this] { keyEditor.setText (juce::SystemClipboard::getTextFromClipboard().trim(), true); };
        save.onClick = [this] {
            if (const auto key = keyEditor.getText().trim(); key.isNotEmpty())
                client.setClientId (key);
            signIn();
        };
        openPage.onClick = [this] {
            juce::URL (code.verificationUriComplete.isNotEmpty() ? code.verificationUriComplete : code.verificationUri).launchInDefaultBrowser();
        };
        cancel.onClick = [this] { finish (false); };
        setVisible (false);
    }

    ~Connect() override
    {
        stopTimer();
        jobs.removeAllJobs (true, 30000);
    }

    // Shows the steps; then runs once signed in (or with false when it was cancelled).
    void begin (std::function<void (bool)> done)
    {
        then = std::move (done);
        problem.clear();
        signingIn = false;
        keyEditor.setText (client.getClientId(), false);
        setVisible (true);
        toFront (true);
        update();
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (palette::background.withAlpha (0.97f));
        g.fillRoundedRectangle (r, 12.0f);
        g.setColour (palette::accent.withAlpha (0.7f));
        g.drawRoundedRectangle (r.reduced (1.0f), 12.0f, 1.5f);
        auto area = getLocalBounds().reduced (28, 20);
        g.setColour (palette::text);
        g.setFont (DieslLookAndFeel::font (20.0f, true));
        g.drawText ("Connect TONE3000 (free, once for every Diesl plugin)", area.removeFromTop (30), juce::Justification::centredLeft);
        g.setFont (DieslLookAndFeel::font (14.0f));
        g.setColour (palette::textDim);
        juce::String text;
        if (signingIn && code.userCode.isNotEmpty())
            text = "Open the sign-in page and enter the code   " + code.userCode + "\nThe download starts by itself once you confirm it there.";
        else if (signingIn)
            text = "Asking TONE3000 for a sign-in code...";
        else
            text = "1. Open tone3000.com/settings, sign in (or make a free account) and create an API key.\n"
                   "2. Copy its Publishable key (client_id) and paste it below.\n"
                   "3. Save and sign in: a code shows here, confirm it on the page that opens.";
        g.drawFittedText (text, area.removeFromTop (70), juce::Justification::topLeft, 3);
        if (problem.isNotEmpty())
        {
            g.setColour (palette::danger);
            g.drawFittedText (problem, problemArea, juce::Justification::topLeft, 2);
        }
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (28, 20);
        area.removeFromTop (106);
        auto line = area.removeFromTop (34);
        openKeys.setBounds (line.removeFromLeft (210));
        line.removeFromLeft (10);
        save.setBounds (line.removeFromRight (160));
        line.removeFromRight (8);
        paste.setBounds (line.removeFromRight (70));
        line.removeFromRight (8);
        keyEditor.setBounds (line);
        area.removeFromTop (10);
        auto bottom = area.removeFromBottom (34);
        cancel.setBounds (bottom.removeFromRight (110));
        openPage.setBounds (bottom.removeFromLeft (210));
        problemArea = area;
    }

private:
    void update()
    {
        const bool showCode = signingIn && code.userCode.isNotEmpty();
        openPage.setVisible (showCode);
        for (juce::Component* c : { (juce::Component*) &openKeys, (juce::Component*) &paste, (juce::Component*) &keyEditor })
            c->setEnabled (! signingIn);
        save.setEnabled (! signingIn && (keyEditor.getText().trim().isNotEmpty() || client.getClientId().isNotEmpty()));
        save.setButtonText (signingIn ? "Waiting..." : "Save and sign in");
        repaint();
    }

    void signIn()
    {
        if (client.getClientId().isEmpty())
        {
            problem = "Paste the Publishable key first.";
            return update();
        }
        signingIn = true;
        problem.clear();
        code = {};
        update();
        jobs.addJob ([this, safe = juce::Component::SafePointer<Connect> (this)] {
            t3k::DeviceCode c;
            const auto r = client.startSignIn (c);
            juce::MessageManager::callAsync ([safe, r, c] {
                if (safe == nullptr)
                    return;
                if (r.failed())
                {
                    safe->signingIn = false;
                    safe->problem = r.getErrorMessage().containsIgnoreCase ("client")
                                        ? "TONE3000 did not accept this key: copy the Publishable key (client_id), not the secret one."
                                        : "Sign-in failed: " + r.getErrorMessage();
                    return safe->update();
                }
                safe->code = c;
                safe->deadline = juce::Time::currentTimeMillis() + (juce::int64) c.expiresIn * 1000;
                juce::URL (c.verificationUriComplete.isNotEmpty() ? c.verificationUriComplete : c.verificationUri).launchInDefaultBrowser();
                safe->startTimer (c.interval * 1000);
                safe->update();
            });
        });
    }

    void timerCallback() override
    {
        if (! signingIn || polling)
            return;
        if (juce::Time::currentTimeMillis() > deadline)
        {
            stopTimer();
            signingIn = false;
            problem = "The code expired: press Save and sign in again.";
            return update();
        }
        polling = true;
        jobs.addJob ([this, c = code, safe = juce::Component::SafePointer<Connect> (this)] {
            juce::String error;
            const auto result = client.pollSignIn (c, error);
            juce::MessageManager::callAsync ([safe, result, error] {
                if (safe == nullptr)
                    return;
                safe->polling = false;
                using Poll = t3k::Client::Poll;
                if (result == Poll::pending || ! safe->signingIn)
                    return;
                if (result == Poll::slowDown)
                {
                    safe->code.interval += 5;
                    safe->startTimer (safe->code.interval * 1000);
                    return;
                }
                safe->stopTimer();
                safe->signingIn = false;
                if (result == Poll::done)
                    return safe->finish (true);
                safe->problem = result == Poll::denied ? "The sign-in was declined on the page." : result == Poll::expired ? "The code expired: sign in again." : error;
                safe->update();
            });
        });
    }

    void finish (bool signedIn)
    {
        stopTimer();
        signingIn = false;
        setVisible (false);
        if (auto done = std::exchange (then, nullptr))
            done (signedIn);
    }

    SoundKitPanel& panel;
    t3k::Client& client;
    juce::ThreadPool jobs { 1 };
    juce::TextButton openKeys { "Open tone3000.com/settings" }, paste { "Paste" }, save { "Save and sign in" },
        openPage { "Open the sign-in page" }, cancel { "Cancel" };
    juce::TextEditor keyEditor;
    t3k::DeviceCode code;
    juce::int64 deadline = 0;
    bool signingIn = false, polling = false;
    juce::String problem;
    juce::Rectangle<int> problemArea;
    std::function<void (bool)> then;
};

// --- The panel ---------------------------------------------------------------------------------------------

// Rows shrink when the window holds more of them; below 34 px a row puts its title and detail on one line. Below
// 26 px they stop shrinking and the list scrolls instead.
int SoundKitPanel::rowHeight() const
{
    return juce::jlimit (26, 48, (getHeight() - top - belowList) / std::max (1, rows.size()));
}

SoundKitPanel::SoundKitPanel (KitItems kitItems, Options o) : items (std::move (kitItems)), options (std::move (o))
{
    connect = std::make_unique<Connect> (*this);
    for (const auto& item : items)
    {
        auto* row = rows.add (new Row());
        row->item = &item;
        if (item.isTone3000())
            row->download.setTooltip ("Downloads this tone from TONE3000 into its folder (sign in once, free; shared by every Diesl plugin)");
        else if (item.type == KitItem::Type::archive)
            row->download.setTooltip ("Downloads it" + (item.bytes > 0 ? " (" + sizeText (item.bytes) + ")" : juce::String())
                                      + " and unpacks it into its folder; a broken download goes on where it stopped");
        else
            row->download.setTooltip ("Downloads the file into its folder (free, no sign-in"
                                      + (item.credit.isNotEmpty() ? ": " + item.credit : juce::String()) + ")");
        row->download.onClick = [this, row] { download (rows.indexOf (row)); };
        row->folder.setTooltip ("Opens the folder where these files belong. A downloaded .zip can go in as it is.");
        row->folder.onClick = [dir = item.directory()] {
            dir.createDirectory();
            dir.startAsProcess();
        };
        row->check.setTooltip ("Tries every file: captures must load, IRs must read, and what uses this folder must find its file.");
        row->check.onClick = [this, row] { check (*row); };
        rowList.addAndMakeVisible (row->download);
        rowList.addAndMakeVisible (row->folder);
        rowList.addAndMakeVisible (row->check);
    }
    viewport.setViewedComponent (&rowList, false);
    viewport.setScrollBarsShown (true, false);
    viewport.setScrollBarThickness (10);
    addAndMakeVisible (viewport);

    closeButton.onClick = [this] { if (onClose) onClose(); };
    addAndMakeVisible (closeButton);
    recheckAll.setTooltip ("Checks every item again: loads all captures and IRs and the files each preset needs");
    recheckAll.onClick = [this] {
        refresh();
        for (auto* row : rows)
            check (*row);
    };
    addAndMakeVisible (recheckAll);
    downloadAllButton.setTooltip ("Downloads every item that is missing or incomplete, one after another, skipping what is there");
    downloadAllButton.onClick = [this] { downloadAll(); };
    addAndMakeVisible (downloadAllButton);

    if (options.getShowAtStart != nullptr)
    {
        showAtStart.setToggleState (options.getShowAtStart(), juce::dontSendNotification);
        showAtStart.onClick = [this] { if (options.setShowAtStart) options.setShowAtStart (showAtStart.getToggleState()); };
        addAndMakeVisible (showAtStart);
    }
    addChildComponent (*connect);

    setVisible (false);
    setOpaque (true);
    refresh();
}

SoundKitPanel::~SoundKitPanel()
{
    stop = true;
    pool.removeAllJobs (true, 30000);
    connect.reset();
}

bool SoundKitPanel::isConnectShown() const { return connect != nullptr && connect->isVisible(); }

int SoundKitPanel::rowOf (const KitItem* item) const
{
    for (int i = 0; i < rows.size(); ++i)
        if (rows[i]->item == item)
            return i;
    return -1;
}

juce::Array<const KitItem*> SoundKitPanel::itemsToDownload() const
{
    juce::Array<const KitItem*> out;
    for (const auto& item : items)
        if (needsDownload (item))
            out.add (&item);
    return out;
}

void SoundKitPanel::setStatus (const juce::String& text, bool problem)
{
    status = text;
    statusProblem = problem;
    repaint();
}

bool SoundKitPanel::needsSignIn (const juce::Array<const KitItem*>& list) const
{
    if (client.isSignedIn())
        return false;
    return std::any_of (list.begin(), list.end(), [] (const KitItem* i) { return i->isTone3000(); });
}

void SoundKitPanel::askSignIn (juce::Array<const KitItem*> then)
{
    if (onSignInNeeded)
    {
        setStatus ("TONE3000 downloads need a sign-in (free, once): connect it in the window that opened, then press Download again.", true);
        onSignInNeeded();
        return;
    }
    connect->setBounds (getLocalBounds().reduced (60, 90));
    connect->begin ([this, then] (bool signedIn) {
        if (signedIn)
            start (then);
        else
            setStatus ("Not signed in to TONE3000: its rows can also be downloaded in the browser and dropped here.", true);
    });
}

void SoundKitPanel::download (int row)
{
    if (! juce::isPositiveAndBelow (row, rows.size()))
        return;
    if (downloading)
    {
        stop = true;
        setStatus ("Stopping after the file that is downloading now...", false);
        return;
    }
    const juce::Array<const KitItem*> one { rows[row]->item };
    if (needsSignIn (one))
        return askSignIn (one);
    start (one);
}

void SoundKitPanel::downloadAll()
{
    if (downloading)
    {
        stop = true;
        setStatus ("Stopping after the file that is downloading now...", false);
        return;
    }
    const auto list = itemsToDownload();
    if (list.isEmpty())
        return setStatus ("Every item is in place already.", false);
    // TONE3000 rows need the sign-in first (once): the downloads start when it is done.
    if (needsSignIn (list))
        return askSignIn (list);
    juce::StringArray names;
    juce::int64 known = 0;
    for (auto* item : list)
    {
        names.add (item->title + (item->optional ? " (optional)" : "") + (item->bytes > 0 ? ", " + sizeText (item->bytes) : juce::String()));
        known += item->bytes;
    }
    const bool anyTone3000 = std::any_of (list.begin(), list.end(), [] (const KitItem* i) { return i->isTone3000(); });
    juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                      .withIconType (juce::MessageBoxIconType::QuestionIcon)
                                      .withTitle ("Download all")
                                      .withMessage ("This downloads " + juce::String (list.size()) + (list.size() == 1 ? " item" : " items")
                                                    + " into the Sound kit's folders:\n\n" + names.joinIntoString ("\n")
                                                    + (anyTone3000 ? "\n\nTONE3000 does not say the sizes before a download; a capture is about "
                                                                     "0.3 MB, an IR well under that." : juce::String())
                                                    + (known > 1000000000 ? "\n\nThat is " + sizeText (known) + " at least: it can take a while, "
                                                                            "and a broken download goes on later." : juce::String())
                                                    + "\nWhat is complete already is skipped.")
                                      .withButton ("Download")
                                      .withButton ("Cancel")
                                      .withAssociatedComponent (this),
                                  [safe = juce::Component::SafePointer<SoundKitPanel> (this), list] (int result) {
                                      if (result == 1 && safe != nullptr)
                                          safe->start (list);
                                  });
}

void SoundKitPanel::start (juce::Array<const KitItem*> list)
{
    if (downloading || list.isEmpty())
        return;
    downloading = true;
    stop = false;
    updateButtons();
    setStatus ("Starting...", false);
    pool.addJob ([this, list, safe = juce::Component::SafePointer<SoundKitPanel> (this)] {
        auto post = [safe] (juce::String text, bool problem) {
            juce::MessageManager::callAsync ([safe, text, problem] {
                if (safe != nullptr)
                    safe->setStatus (text, problem);
            });
        };
        juce::StringArray failed;
        int done = 0;
        for (int i = 0; i < list.size() && ! stop; ++i)
        {
            const auto& item = *list[i];
            const auto prefix = (list.size() > 1 ? juce::String (i + 1) + " of " + juce::String (list.size()) + ": " : juce::String()) + item.title;
            post (prefix + "...", false);
            activeRow = rowOf (&item);
            activeProgress = 0.0f;
            kit::Progress progress;
            progress.shouldStop = [this] { return stop.load(); };
            int shown = -1;
            progress.progress = [&, prefix] (float p) {
                activeProgress = p;
                if (const int percent = juce::roundToInt (p * 100.0f); percent != shown)
                {
                    shown = percent;
                    post (prefix + ", " + juce::String (percent) + " %", false);
                }
            };
            juce::String error;
            const bool ok = downloadKitItem (item, client, progress, error);
            if (ok)
                ++done;
            else if (! stop)
                failed.add (item.title + " (" + error + ")");
            juce::MessageManager::callAsync ([safe] {
                if (safe != nullptr)
                {
                    safe->refresh();
                    if (safe->onChanged)
                        safe->onChanged();
                }
            });
        }
        activeRow = -1;
        const bool stopped = stop.load();
        juce::MessageManager::callAsync ([safe, failed, done, stopped, total = list.size()] {
            if (safe == nullptr)
                return;
            safe->downloading = false;
            safe->updateButtons();
            safe->refresh();
            if (! failed.isEmpty())
                safe->setStatus (juce::String (done) + " of " + juce::String (total) + " downloaded. Failed: " + failed.joinIntoString ("; ")
                                     + ". Press Download again to retry.",
                                 true);
            else
                safe->setStatus (stopped ? "Stopped: " + juce::String (done) + " of " + juce::String (total) + " downloaded; Download goes on from there."
                                         : "Done: " + juce::String (done) + (done == 1 ? " item" : " items") + " downloaded.",
                                 false);
        });
    });
}

void SoundKitPanel::updateButtons()
{
    downloadAllButton.setButtonText (downloading ? "Stop" : "Download all");
    for (auto* row : rows)
    {
        const bool there = row->state == Row::State::ok || row->state == Row::State::unchecked;
        row->download.setButtonText (downloading ? "Stop"
                                     : there && ! needsDownload (*row->item) ? "Again"
                                     : row->item->bytes > 0 ? "Download " + sizeText (row->item->bytes) : juce::String ("Download"));
    }
}

bool SoundKitPanel::isComplete() const
{
    return kitReadiness (items).complete();
}

void SoundKitPanel::setOpen (bool open)
{
    setVisible (open);
    if (open)
    {
        for (const auto& item : items)
            if (item.type != KitItem::Type::archive)
                item.directory().createDirectory();
        wasComplete = isComplete();
        dropMessage.clear();
        refresh();
        if (const int next = nextMissing(); next >= 0)
            showRow (next);
        toFront (false);
        startTimer (1500);
    }
    else
        stopTimer();
}

void SoundKitPanel::refresh()
{
    for (auto* row : rows)
    {
        unpackZips (*row->item);
        const bool there = isKitItemThere (*row->item);
        const int files = there ? (row->item->type == KitItem::Type::archive ? 1 : kitFiles (*row->item).size()) : 0;
        if (! there)
        {
            row->state = Row::State::missing;
            row->result.clear();
        }
        else if (files != row->files || row->state == Row::State::missing)
        {
            row->files = files;
            check (*row); // new files arrived: check them right away
        }
        row->files = files;
    }
    updateButtons();
    repaint();
}

void SoundKitPanel::check (Row& row)
{
    if (! isKitItemThere (*row.item))
    {
        row.state = Row::State::missing;
        row.result = {};
        row.bytes = 0;
        return repaint();
    }
    const auto result = checkKitItem (*row.item, options.loadCapture);
    row.bytes = result.bytes;
    row.state = result.problems.isEmpty() ? Row::State::ok : Row::State::problem;
    row.result = result.summary;
    repaint();
}

int SoundKitPanel::rowAt (int y) const
{
    if (y < viewport.getY() || y >= viewport.getBottom())
        return -1;
    const int i = (y - viewport.getY() + viewport.getViewPositionY()) / rowHeight();
    return i < rows.size() ? i : -1;
}

void SoundKitPanel::showRow (int row)
{
    const int h = rowHeight(), y = row * h, view = viewport.getViewPositionY(), visible = viewport.getMaximumVisibleHeight();
    if (y < view)
        viewport.setViewPosition (0, y);
    else if (y + h > view + visible)
        viewport.setViewPosition (0, y + h - visible);
}

int SoundKitPanel::nextMissing() const
{
    for (int i = 0; i < rows.size(); ++i)
        if (rows[i]->state == Row::State::missing && ! rows[i]->item->optional)
            return i;
    return -1;
}

bool SoundKitPanel::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
        if (juce::File (f).hasFileExtension ("zip;nam;wav;aif;aiff;flac"))
            return true;
    return false;
}

void SoundKitPanel::fileDragMove (const juce::StringArray&, int x, int y)
{
    // Near the top or bottom edge of the list a drag scrolls it, so every row can take a drop.
    viewport.autoScroll (x - viewport.getX(), y - viewport.getY(), 24, 12);
    if (const int row = rowAt (y); row != dragRow)
    {
        dragRow = row;
        repaint();
    }
}

void SoundKitPanel::fileDragExit (const juce::StringArray&)
{
    dragRow = -2;
    repaint();
}

void SoundKitPanel::filesDropped (const juce::StringArray& files, int, int y)
{
    dragRow = -2;
    dropMessage = addFiles (files, rowAt (y));
    if (! downloading)
        status.clear();
    refresh();
    if (onChanged)
        onChanged();
}

juce::String SoundKitPanel::addFiles (const juce::StringArray& files, int row)
{
    int copied = 0;
    juce::StringArray unknown, wrongKind, names;
    juce::Array<const KitItem*> archives;
    for (const auto& path : files)
    {
        const juce::File file (path);
        if (! file.existsAsFile() || ! file.hasFileExtension ("zip;nam;wav;aif;aiff;flac"))
            continue;
        const KitItem* item = row >= 0 && row < rows.size() ? rows[row]->item : kitItemForFile (items, file);
        if (item == nullptr)
        {
            unknown.add (file.getFileName());
            continue;
        }
        if (! fitsKitItem (*item, file))
        {
            wrongKind.add (file.getFileName());
            continue;
        }
        // An archive's zip goes next to its folder, where its install looks for it (and unpacks it).
        const auto dir = item->type == KitItem::Type::archive ? item->directory().getParentDirectory() : item->directory();
        dir.createDirectory();
        const auto target = dir.getChildFile (file.getFileName());
        if (target != file && (target.existsAsFile() || file.copyFileTo (target)))
        {
            ++copied;
            names.addIfNotAlreadyThere (item->title);
            if (item->type == KitItem::Type::archive)
                archives.addIfNotAlreadyThere (item);
        }
    }
    if (! archives.isEmpty())
        start (archives);

    dropProblem = ! unknown.isEmpty() || ! wrongKind.isEmpty();
    juce::StringArray parts;
    if (copied > 0)
        parts.add ("Added " + juce::String (copied) + (copied == 1 ? " file to " : " files to ") + names.joinIntoString (", ") + ".");
    if (! unknown.isEmpty())
        parts.add ("Not sure where " + unknown[0] + (unknown.size() > 1 ? " and " + juce::String (unknown.size() - 1) + " more" : juce::String())
                   + " belongs: drop it onto its row.");
    if (! wrongKind.isEmpty())
        parts.add (wrongKind[0] + " is the wrong kind for that row (captures are .nam, cabinet IRs and spaces .wav).");
    return parts.joinIntoString ("  ");
}

void SoundKitPanel::timerCallback()
{
    if (downloading)
        return repaint(); // the row's progress
    refresh();
    const bool complete = isComplete();
    if (complete && ! wasComplete && onChanged)
        onChanged(); // everything arrived: the host picks the new files up
    wasComplete = complete;
}

void SoundKitPanel::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (palette::background);
    g.fillRoundedRectangle (r, 12.0f);
    g.setColour (palette::outline);
    g.drawRoundedRectangle (r.reduced (0.5f), 12.0f, 1.0f);

    auto area = getLocalBounds().reduced (40, 26);
    g.setColour (palette::text);
    g.setFont (DieslLookAndFeel::font (24.0f, true));
    g.drawText ("Sound kit", area.removeFromTop (32), juce::Justification::centredLeft);

    int ready = 0, required = 0;
    for (auto* row : rows)
        if (! row->item->optional)
        {
            ++required;
            ready += row->state == Row::State::ok ? 1 : 0;
        }
    g.setFont (DieslLookAndFeel::font (14.5f));
    g.setColour (palette::textDim);
    const int next = nextMissing();
    const juce::String steps = ready == required
        ? options.allSet
        : options.intro + " (" + juce::String (ready) + " of " + juce::String (required) + " in place)"
              + (next >= 0 ? ". Next: " + rows[next]->item->title : juce::String()) + ".\n"
              "1. Download all (or Download on a row): the files land in the right folder.   "
              "2. Or get them in the browser and drag them onto the row.   3. The mark turns green by itself.";
    g.drawFittedText (steps, area.removeFromTop (64), juce::Justification::topLeft, 3);

    if (dragRow == -1)
    {
        g.setColour (palette::accent.withAlpha (0.8f));
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (3.0f), 12.0f, 2.0f);
    }
    // The download's progress takes the drop message's place while it runs or has something to say.
    const auto line = juce::Rectangle<int> (40, viewport.getBottom() + 4, getWidth() - 80, 36);
    if (status.isNotEmpty() && (downloading || dropMessage.isEmpty()))
    {
        g.setFont (DieslLookAndFeel::font (13.0f));
        g.setColour (statusProblem ? palette::off : palette::textDim);
        g.drawFittedText (status, line, juce::Justification::topLeft, 2);
    }
    else if (dropMessage.isNotEmpty())
    {
        g.setFont (DieslLookAndFeel::font (13.0f));
        g.setColour (dropProblem ? palette::off : palette::on);
        g.drawFittedText (dropMessage, line, juce::Justification::topLeft, 2);
    }
}

void SoundKitPanel::paintRows (juce::Graphics& g)
{
    for (int i = 0; i < rows.size(); ++i)
    {
        const auto* row = rows[i];
        const auto& item = *row->item;
        auto line = juce::Rectangle<int> (0, i * rowHeight(), rowList.getWidth(), rowHeight() - 6);
        g.setColour (palette::panel);
        g.fillRoundedRectangle (line.toFloat(), 8.0f);
        // The row a drag would drop into, or else the next item to get.
        if (dragRow == i || (dragRow == -2 && i == nextMissing()))
        {
            g.setColour (palette::accent.withAlpha (dragRow == i ? 0.9f : 0.55f));
            g.drawRoundedRectangle (line.toFloat().reduced (0.5f), 8.0f, dragRow == i ? 2.0f : 1.2f);
        }
        // The one downloading now: a thin bar along the bottom.
        if (downloading && activeRow.load() == i)
        {
            auto bar = line.toFloat().removeFromBottom (3.0f).reduced (8.0f, 0.0f);
            g.setColour (palette::accent.withAlpha (0.25f));
            g.fillRoundedRectangle (bar, 1.5f);
            g.setColour (palette::accent);
            g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * juce::jlimit (0.02f, 1.0f, activeProgress.load())), 1.5f);
        }

        const bool ok = row->state == Row::State::ok || row->state == Row::State::unchecked;
        const float markSize = rowHeight() < 34 ? 14.0f : 20.0f;
        auto mark = line.removeFromLeft (44).toFloat().withSizeKeepingCentre (markSize, markSize);
        juce::Path tick;
        if (ok)
        {
            const float in = markSize / 5.0f;
            tick.startNewSubPath (mark.getX() + in * 0.8f, mark.getCentreY());
            tick.lineTo (mark.getX() + in * 1.8f, mark.getBottom() - in);
            tick.lineTo (mark.getRight() - in * 0.8f, mark.getY() + in);
        }
        else
        {
            const float in = markSize / 4.0f;
            tick.startNewSubPath (mark.getX() + in, mark.getY() + in);
            tick.lineTo (mark.getRight() - in, mark.getBottom() - in);
            tick.startNewSubPath (mark.getRight() - in, mark.getY() + in);
            tick.lineTo (mark.getX() + in, mark.getBottom() - in);
        }
        const auto colour = row->state == Row::State::ok ? palette::on
                            : (row->state == Row::State::unchecked || (item.optional && row->state == Row::State::missing)
                                   ? palette::accent : palette::off);
        g.setColour (colour.withAlpha (0.18f));
        g.fillEllipse (mark.expanded (markSize / 5.0f));
        g.setColour (colour);
        g.strokePath (tick, juce::PathStrokeType (2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        line.removeFromRight (420);
        auto textArea = line.reduced (4, 4);
        const bool oneLine = rowHeight() < 34;
        g.setColour (palette::text);
        const auto titleFont = DieslLookAndFeel::font (oneLine ? 14.0f : 15.0f, true);
        g.setFont (titleFont);
        const int titleWidth = juce::roundToInt (juce::GlyphArrangement::getStringWidth (titleFont, item.title)) + 12;
        auto titleArea = oneLine ? textArea.removeFromLeft (titleWidth) : textArea.removeFromTop (textArea.getHeight() / 2);
        g.drawFittedText (item.title, titleArea, oneLine ? juce::Justification::centredLeft : juce::Justification::bottomLeft, 1);
        if (item.credit.isNotEmpty() && ! oneLine)
        {
            // CC BY: the authors go with the item wherever it is offered.
            titleArea.removeFromLeft (titleWidth);
            g.setColour (palette::textDim);
            g.setFont (DieslLookAndFeel::font (12.0f));
            g.drawFittedText (item.credit, titleArea, juce::Justification::bottomLeft, 1, 0.8f);
        }
        g.setFont (DieslLookAndFeel::font (12.5f));
        const auto detail = row->state == Row::State::missing
                                ? juce::String (item.optional ? "optional, " : "") + item.usedFor + "   |   goes into " + item.folder
                                : row->result.isNotEmpty() ? row->result
                                                           : juce::String (row->files) + " files in " + item.folder;
        g.setColour (row->state == Row::State::problem ? palette::off : palette::textDim);
        // What it takes on disk once it is there.
        const auto sized = row->state != Row::State::missing && row->bytes > 0 ? sizeText (row->bytes) + "   |   " + detail : detail;
        // On one line the credit leads the detail, so a CC BY item still names its authors.
        const auto shown = oneLine && item.credit.isNotEmpty() && row->state == Row::State::missing
                               ? item.credit + "   |   " + detail : sized;
        g.drawFittedText (shown, textArea, oneLine ? juce::Justification::centredLeft : juce::Justification::topLeft, 1, 0.8f);
    }
}

void SoundKitPanel::resized()
{
    // The list fills what the header and the Done bar leave; its scroll bar sits in the right margin.
    const int listHeight = std::max (0, getHeight() - top - belowList);
    viewport.setBounds (40, top, getWidth() - 80 + 16, std::min (listHeight, rows.size() * rowHeight()));
    rowList.setSize (getWidth() - 80, rows.size() * rowHeight());
    for (int i = 0; i < rows.size(); ++i)
    {
        auto line = juce::Rectangle<int> (0, i * rowHeight(), rowList.getWidth(), rowHeight() - 6);
        auto buttons = line.removeFromRight (420).reduced (6, rowHeight() > 40 ? 8 : (rowHeight() > 30 ? 5 : 1));
        rows[i]->check.setBounds (buttons.removeFromRight (110));
        buttons.removeFromRight (8);
        rows[i]->folder.setBounds (buttons.removeFromRight (130));
        buttons.removeFromRight (8);
        rows[i]->download.setBounds (buttons.removeFromRight (140));
    }
    auto bottom = getLocalBounds().reduced (40, 20).removeFromBottom (36);
    closeButton.setBounds (bottom.removeFromRight (120));
    bottom.removeFromRight (10);
    recheckAll.setBounds (bottom.removeFromRight (140));
    bottom.removeFromRight (10);
    downloadAllButton.setBounds (bottom.removeFromRight (140));
    showAtStart.setBounds (bottom.removeFromLeft (380));
    if (connect != nullptr && connect->isVisible())
        connect->setBounds (getLocalBounds().reduced (60, 90));
}

} // namespace diesl
