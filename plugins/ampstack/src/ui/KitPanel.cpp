#include "KitPanel.h"

#include "../Storage.h"
#include "../Tone3000.h"
#include "../dsp/NamAmp.h"

#include <juce_audio_formats/juce_audio_formats.h>

namespace ampstack
{

namespace
{
    constexpr int top = 128;
    constexpr int belowList = 100; // the drop message and the Done bar
}

// Rows shrink when the window holds more of them (the OpenAIR spaces came after the amps and cabs, the pedal
// and more amps after that); below 34 px a row puts its title and detail on one line. Below 26 px they stop
// shrinking and the list scrolls instead.
int KitPanel::rowHeight() const
{
    return juce::jlimit (26, 48, (getHeight() - top - belowList) / std::max (1, rows.size()));
}

KitPanel::KitPanel (AmpStackProcessor& p) : processor (p), client (p.getLibrary())
{
    for (const auto& item : soundKit())
    {
        auto* row = rows.add (new Row());
        row->item = &item;
        if (item.credit != nullptr)
        {
            row->download.setButtonText ("Download .wav");
            row->download.setTooltip ("Downloads the stereo IR of this space from the OpenAIR library (University of York). "
                                      "Free under CC BY 4.0, no sign-in: drag the .wav onto this row.");
        }
        else
            row->download.setTooltip ("Opens this tone in the TONE3000 window: sign in once (free), press Download, and the files land in this row's folder.");
        row->download.onClick = [this, url = juce::String (item.url), folder = juce::String (item.folder)] {
            if (const int id = t3k::toneIdFromUrl (url); id > 0 && onOpenTone)
                onOpenTone (id, Library::dataDirectory().getChildFile (folder));
            else
                juce::URL (url).launchInDefaultBrowser();
        };
        row->folder.setTooltip ("Opens the folder where these files belong. A downloaded .zip can go in as it is.");
        row->folder.onClick = [folder = juce::String (item.folder)] {
            const auto dir = Library::dataDirectory().getChildFile (folder);
            dir.createDirectory();
            dir.startAsProcess();
        };
        row->check.setTooltip ("Tries every file: captures must load, IRs must read, and each preset using this folder must find its file.");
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
    downloadAllButton.setTooltip ("Downloads every TONE3000 item that is missing or incomplete, one after another (sign in once, free)");
    downloadAllButton.onClick = [this] { downloadAll(); };
    addAndMakeVisible (downloadAllButton);

    showAtStart.setToggleState (processor.getLibrary().getSetting ("kit_at_start", true), juce::dontSendNotification);
    showAtStart.onClick = [this] { processor.getLibrary().setSetting ("kit_at_start", showAtStart.getToggleState()); };
    addAndMakeVisible (showAtStart);

    setVisible (false);
    setOpaque (true);
    refresh();
}

KitPanel::~KitPanel()
{
    stopAll = true;
    pool.removeAllJobs (true, 30000);
}

juce::Array<const KitItem*> KitPanel::itemsToDownload() const
{
    juce::Array<const KitItem*> out;
    for (const auto& item : soundKit())
    {
        if (t3k::toneIdFromUrl (item.url) <= 0)
            continue; // not on TONE3000 (the OpenAIR spaces)
        const auto folder = Library::dataDirectory().getChildFile (item.folder);
        // Files from the browser have no manifest: there, files at all count as done.
        const bool hasManifest = folder.getChildFile (t3k::manifestName).existsAsFile();
        if (kitFiles (item).isEmpty() || (hasManifest && ! t3k::readStored (folder).isComplete()))
            out.add (&item);
    }
    return out;
}

void KitPanel::setAllStatus (const juce::String& text, bool problem)
{
    allStatus = text;
    allProblem = problem;
    repaint();
}

void KitPanel::downloadAll()
{
    if (downloadingAll)
    {
        stopAll = true;
        setAllStatus ("Stopping after the file that is downloading now...", false);
        return;
    }
    const auto items = itemsToDownload();
    if (items.isEmpty())
        return setAllStatus ("Every TONE3000 item is in place already.", false);
    if (! client.isSignedIn())
    {
        setAllStatus ("Download all needs a TONE3000 sign-in (free): connect it in the window that opened, then press Download all again.", true);
        if (onSignInNeeded)
            onSignInNeeded();
        return;
    }
    juce::StringArray names;
    for (auto* item : items)
        names.add (juce::String (item->title) + (item->optional ? " (optional)" : ""));
    juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                      .withIconType (juce::MessageBoxIconType::QuestionIcon)
                                      .withTitle ("Download all")
                                      .withMessage ("This downloads " + juce::String (items.size()) + " items from TONE3000 into the Sound kit's folders:\n\n"
                                                    + names.joinIntoString ("\n")
                                                    + "\n\nTONE3000 does not say the sizes before a download; a capture is about 0.3 MB, "
                                                      "an IR well under that. What is complete already is skipped.")
                                      .withButton ("Download")
                                      .withButton ("Cancel")
                                      .withAssociatedComponent (this),
                                  [safe = juce::Component::SafePointer<KitPanel> (this), items] (int result) {
                                      if (result == 1 && safe != nullptr)
                                          safe->startDownloadAll (items);
                                  });
}

void KitPanel::startDownloadAll (juce::Array<const KitItem*> items)
{
    downloadingAll = true;
    stopAll = false;
    downloadAllButton.setButtonText ("Stop");
    setAllStatus ("Starting...", false);
    pool.addJob ([this, items, safe = juce::Component::SafePointer<KitPanel> (this)] {
        auto post = [safe] (juce::String text, bool problem) {
            juce::MessageManager::callAsync ([safe, text, problem] {
                if (safe != nullptr)
                    safe->setAllStatus (text, problem);
            });
        };
        juce::StringArray failed;
        int done = 0;
        for (int i = 0; i < items.size() && ! stopAll; ++i)
        {
            const auto& item = *items[i];
            const auto prefix = juce::String (i + 1) + " of " + juce::String (items.size()) + ": " + item.title;
            post (prefix + "...", false);
            t3k::Tone tone;
            juce::Array<t3k::Model> models;
            auto r = client.tone (t3k::toneIdFromUrl (item.url), tone);
            if (r.wasOk())
                r = client.models (tone.id, models);
            if (r.wasOk())
            {
                juce::Array<juce::File> written;
                r = client.download (tone, models, Library::dataDirectory().getChildFile (item.folder),
                                     [&] (int n, int total) {
                                         if (total > 1 && n < total)
                                             post (prefix + ", file " + juce::String (n + 1) + " of " + juce::String (total), false);
                                         return ! stopAll.load();
                                     },
                                     written);
            }
            if (r.wasOk())
                ++done;
            else if (r.getErrorMessage() != "stopped")
                failed.add (juce::String (item.title) + " (" + r.getErrorMessage() + ")");
        }
        const bool stopped = stopAll.load();
        juce::MessageManager::callAsync ([safe, failed, done, stopped, total = items.size()] {
            if (safe == nullptr)
                return;
            safe->downloadingAll = false;
            safe->downloadAllButton.setButtonText ("Download all");
            for (auto kind : { Library::Kind::amp, Library::Kind::pedal, Library::Kind::cab })
                safe->processor.getLibrary().rescan (kind);
            safe->refresh();
            if (! failed.isEmpty())
                safe->setAllStatus (juce::String (done) + " of " + juce::String (total) + " downloaded. Failed: " + failed.joinIntoString ("; ")
                                        + ". Press Download all again to retry them.",
                                    true);
            else
                safe->setAllStatus (stopped ? "Stopped: " + juce::String (done) + " of " + juce::String (total) + " downloaded."
                                            : "Done: " + juce::String (done) + (done == 1 ? " item" : " items") + " downloaded.",
                                    false);
        });
    });
}

bool KitPanel::isComplete() const
{
    for (const auto& item : soundKit())
        if (! item.optional && kitFiles (item).isEmpty())
            return false;
    return true;
}

void KitPanel::setOpen (bool open)
{
    setVisible (open);
    if (open)
    {
        for (const auto& item : soundKit())
            Library::dataDirectory().getChildFile (item.folder).createDirectory();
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

void KitPanel::refresh()
{
    for (auto* row : rows)
    {
        Library::unpackZips (Library::dataDirectory().getChildFile (row->item->folder));
        const int files = kitFiles (*row->item).size();
        if (files == 0)
            row->state = Row::State::missing;
        else if (files != row->files || row->state == Row::State::missing)
        {
            row->files = files;
            check (*row); // new files arrived: check them right away
        }
        row->files = files;
    }
    repaint();
}

void KitPanel::check (Row& row)
{
    const auto files = kitFiles (*row.item);
    row.files = files.size();
    row.bytes = 0;
    for (const auto& f : files)
        row.bytes += f.getSize();
    if (files.isEmpty())
    {
        row.state = Row::State::missing;
        row.result = {};
        repaint();
        return;
    }

    juce::StringArray problems;
    if (row.item->kind == Library::Kind::cab)
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        for (const auto& f : files)
        {
            std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (f));
            if (reader == nullptr || reader->lengthInSamples < 16 || reader->numChannels > 2)
                problems.add (f.getFileName() + " is not a usable IR");
        }
    }
    else
    {
        for (const auto& f : files)
        {
            std::string error;
            if (NamAmp::load (f.getFullPathName().toStdString(), 48000.0, 512, error) == nullptr)
                problems.add (f.getFileName() + ": " + juce::String (error));
        }
    }

    // Every factory preset that uses this folder must find its exact file.
    int presetRefs = 0;
    const auto presetsDir = Library::dataDirectory().getChildFile ("Presets").getChildFile ("Factory");
    for (const auto& pf : presetsDir.findChildFiles (juce::File::findFiles, true, "*.ampstack"))
        if (auto xml = juce::XmlDocument::parse (pf))
        {
            juce::StringArray attrs { "model", "impulse" };
            for (int i = 0; i < numPedals; ++i)
                attrs.add (AmpStackProcessor::pedalAttribute (i));
            for (const auto& attr : attrs)
            {
                const auto ref = xml->getStringAttribute (attr);
                if (! Library::isReference (ref) || ref.substring (1).upToFirstOccurrenceOf ("|", false, false) != row.item->folder)
                    continue;
                ++presetRefs;
                if (Library::resolve (ref, true) == juce::File())
                    problems.addIfNotAlreadyThere ("no file matches \"" + ref.fromFirstOccurrenceOf ("|", false, false)
                                                   + "\" (preset " + pf.getFileNameWithoutExtension() + ")");
            }
        }

    row.state = problems.isEmpty() ? Row::State::ok : Row::State::problem;
    row.result = problems.isEmpty()
                     ? "OK: " + juce::String (files.size()) + (row.item->kind == Library::Kind::cab ? " IRs read" : " captures load")
                           + (presetRefs > 0 ? ", every preset finds its file" : juce::String())
                     : problems[0] + (problems.size() > 1 ? " (+" + juce::String (problems.size() - 1) + " more)" : juce::String());
    repaint();
}

int KitPanel::rowAt (int y) const
{
    if (y < viewport.getY() || y >= viewport.getBottom())
        return -1;
    const int i = (y - viewport.getY() + viewport.getViewPositionY()) / rowHeight();
    return i < rows.size() ? i : -1;
}

void KitPanel::showRow (int row)
{
    const int h = rowHeight(), y = row * h, view = viewport.getViewPositionY(), visible = viewport.getMaximumVisibleHeight();
    if (y < view)
        viewport.setViewPosition (0, y);
    else if (y + h > view + visible)
        viewport.setViewPosition (0, y + h - visible);
}

int KitPanel::nextMissing() const
{
    for (int i = 0; i < rows.size(); ++i)
        if (rows[i]->state == Row::State::missing && ! rows[i]->item->optional)
            return i;
    return -1;
}

bool KitPanel::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
        if (juce::File (f).hasFileExtension ("zip;nam;wav;aif;aiff;flac"))
            return true;
    return false;
}

void KitPanel::fileDragMove (const juce::StringArray&, int x, int y)
{
    // Near the top or bottom edge of the list a drag scrolls it, so every row can take a drop.
    viewport.autoScroll (x - viewport.getX(), y - viewport.getY(), 24, 12);
    if (const int row = rowAt (y); row != dragRow)
    {
        dragRow = row;
        repaint();
    }
}

void KitPanel::fileDragExit (const juce::StringArray&)
{
    dragRow = -2;
    repaint();
}

void KitPanel::filesDropped (const juce::StringArray& files, int, int y)
{
    dragRow = -2;
    dropMessage = addFiles (files, rowAt (y));
    if (! downloadingAll)
        allStatus.clear();
    refresh();
}

juce::String KitPanel::addFiles (const juce::StringArray& files, int row)
{
    int copied = 0;
    juce::StringArray unknown, wrongKind, folders;
    for (const auto& path : files)
    {
        const juce::File file (path);
        if (! file.existsAsFile() || ! file.hasFileExtension ("zip;nam;wav;aif;aiff;flac"))
            continue;
        const KitItem* item = row >= 0 ? rows[row]->item : kitItemForFile (file);
        if (item == nullptr)
        {
            unknown.add (file.getFileName());
            continue;
        }
        const bool isIr = file.hasFileExtension ("wav;aif;aiff;flac"), isCapture = file.hasFileExtension ("nam");
        if ((isIr && item->kind != Library::Kind::cab) || (isCapture && item->kind == Library::Kind::cab))
        {
            wrongKind.add (file.getFileName());
            continue;
        }
        const auto dir = Library::dataDirectory().getChildFile (item->folder);
        dir.createDirectory();
        const auto target = dir.getChildFile (file.getFileName());
        if (target != file && (target.existsAsFile() || file.copyFileTo (target)))
        {
            ++copied;
            folders.addIfNotAlreadyThere (item->title);
        }
    }

    dropProblem = ! unknown.isEmpty() || ! wrongKind.isEmpty();
    juce::StringArray parts;
    if (copied > 0)
        parts.add ("Added " + juce::String (copied) + (copied == 1 ? " file to " : " files to ") + folders.joinIntoString (", ") + ".");
    if (! unknown.isEmpty())
        parts.add ("Not sure where " + unknown[0] + (unknown.size() > 1 ? " and " + juce::String (unknown.size() - 1) + " more" : juce::String())
                   + " belongs: drop it onto its row.");
    if (! wrongKind.isEmpty())
        parts.add (wrongKind[0] + " is the wrong kind for that row (captures are .nam, cabinet IRs .wav).");
    return parts.joinIntoString ("  ");
}

void KitPanel::timerCallback()
{
    refresh();
    const bool complete = isComplete();
    if (complete && ! wasComplete)
    {
        // Everything arrived: make the library and the loaded preset pick the new files up.
        auto& lib = processor.getLibrary();
        for (auto kind : { Library::Kind::amp, Library::Kind::pedal, Library::Kind::cab })
            lib.rescan (kind);
        if (const auto name = processor.getPresets().getCurrentName(); name.isNotEmpty())
            processor.getPresets().load (name);
    }
    wasComplete = complete;
}

void KitPanel::paint (juce::Graphics& g)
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
        ? "All set. Every factory preset has its amp and cabinet - pick one and play.\n"
          "Optional: the spaces at the bottom are real rooms for the Reverb's Real space mode (OpenAIR, CC BY 4.0)."
        : "The factory presets use these free amps and cabinets (" + juce::String (ready) + " of " + juce::String (required)
              + " in place)" + (next >= 0 ? ". Next: " + juce::String (rows[next]->item->title) : juce::String()) + ".\n"
              "1. Download all (or Download on a row): sign in to TONE3000 once (free), the files land in the right folder.   "
              "2. Or get them in the browser and drag them onto the row.   3. The mark turns green by itself.";
    g.drawFittedText (steps, area.removeFromTop (64), juce::Justification::topLeft, 3);

    if (dragRow == -1)
    {
        g.setColour (palette::accent.withAlpha (0.8f));
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (3.0f), 12.0f, 2.0f);
    }
    // Download all's progress takes the drop message's place while it runs or has something to say.
    if (allStatus.isNotEmpty() && (downloadingAll || dropMessage.isEmpty()))
    {
        g.setFont (DieslLookAndFeel::font (13.0f));
        g.setColour (allProblem ? palette::off : palette::textDim);
        g.drawFittedText (allStatus, juce::Rectangle<int> (40, viewport.getBottom() + 4, getWidth() - 80, 36),
                          juce::Justification::topLeft, 2);
    }
    else if (dropMessage.isNotEmpty())
    {
        g.setFont (DieslLookAndFeel::font (13.0f));
        g.setColour (dropProblem ? palette::off : palette::on);
        g.drawFittedText (dropMessage, juce::Rectangle<int> (40, viewport.getBottom() + 4, getWidth() - 80, 36),
                          juce::Justification::topLeft, 2);
    }
}

void KitPanel::paintRows (juce::Graphics& g)
{
    for (int i = 0; i < rows.size(); ++i)
    {
        const auto* row = rows[i];
        auto line = juce::Rectangle<int> (0, i * rowHeight(), rowList.getWidth(), rowHeight() - 6);
        g.setColour (palette::panel);
        g.fillRoundedRectangle (line.toFloat(), 8.0f);
        // The row a drag would drop into, or else the next item to get.
        if (dragRow == i || (dragRow == -2 && i == nextMissing()))
        {
            g.setColour (palette::accent.withAlpha (dragRow == i ? 0.9f : 0.55f));
            g.drawRoundedRectangle (line.toFloat().reduced (0.5f), 8.0f, dragRow == i ? 2.0f : 1.2f);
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
                            : (row->state == Row::State::unchecked || (row->item->optional && row->state == Row::State::missing)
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
        const int titleWidth = juce::roundToInt (juce::GlyphArrangement::getStringWidth (titleFont, row->item->title)) + 12;
        auto titleArea = oneLine ? textArea.removeFromLeft (titleWidth) : textArea.removeFromTop (textArea.getHeight() / 2);
        g.drawFittedText (row->item->title, titleArea, oneLine ? juce::Justification::centredLeft : juce::Justification::bottomLeft, 1);
        if (row->item->credit != nullptr && ! oneLine)
        {
            // CC BY: the authors go with the space wherever it is offered.
            titleArea.removeFromLeft (titleWidth);
            g.setColour (palette::textDim);
            g.setFont (DieslLookAndFeel::font (12.0f));
            g.drawFittedText (row->item->credit, titleArea, juce::Justification::bottomLeft, 1, 0.8f);
        }
        g.setColour (palette::textDim);
        g.setFont (DieslLookAndFeel::font (12.5f));
        const auto detail = row->state == Row::State::missing
                                ? juce::String (row->item->optional ? "optional, " : "") + row->item->usedFor + "   |   put it into " + row->item->folder
                                : row->result.isNotEmpty() ? row->result
                                                           : juce::String (row->files) + " files in " + row->item->folder;
        g.setColour (row->state == Row::State::problem ? palette::off : palette::textDim);
        // What it takes on disk once it is there (TONE3000 does not say before).
        const auto sized = row->state != Row::State::missing && row->bytes > 0 ? storage::sizeText (row->bytes) + "   |   " + detail : detail;
        // On one line the credit leads the detail, so a CC BY space still names its authors.
        const auto shown = oneLine && row->item->credit != nullptr && row->state == Row::State::missing
                               ? juce::String (row->item->credit) + "   |   " + detail : sized;
        g.drawFittedText (shown, textArea, oneLine ? juce::Justification::centredLeft : juce::Justification::topLeft, 1, 0.8f);
    }
}

void KitPanel::resized()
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
}

} // namespace ampstack
