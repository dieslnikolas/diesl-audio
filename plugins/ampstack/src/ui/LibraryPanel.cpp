#include "LibraryPanel.h"

namespace ampstack
{

namespace
{
    constexpr int starWidth = 34;
}

LibraryPanel::LibraryPanel (AmpStackProcessor& p) : processor (p), library (p.getLibrary())
{
    for (auto* b : { &ampsTab, &cabsTab, &pedalsTab })
    {
        b->setClickingTogglesState (false);
        b->setColour (juce::TextButton::buttonOnColourId, palette::accent);
        addAndMakeVisible (b);
    }
    ampsTab.onClick = [this] { showKind (Library::Kind::amp); };
    pedalsTab.onClick = [this] { showKind (Library::Kind::pedal); };
    cabsTab.onClick = [this] { showKind (Library::Kind::cab); };

    auto setFilter = [this] (Filter f) {
        filter = f;
        refilter();
    };
    rigButton.setTooltip ("Only full-rig captures: amp and cabinet in one file (the CAB block switches off for them)");
    for (auto* b : { &allButton, &favButton, &recentButton, &rigButton })
    {
        b->setColour (juce::TextButton::buttonOnColourId, palette::panelRaised.brighter (0.25f));
        b->setColour (juce::TextButton::textColourOnId, palette::text);
        addAndMakeVisible (b);
    }
    allButton.onClick = [setFilter] { setFilter (Filter::all); };
    favButton.onClick = [setFilter] { setFilter (Filter::favourites); };
    recentButton.onClick = [setFilter] { setFilter (Filter::recent); };
    rigButton.onClick = [setFilter] { setFilter (Filter::fullRig); };

    folderBox.setTextWhenNothingSelected ("All folders");
    folderBox.setTooltip ("Show only one pack or folder, e.g. just the Vox AC30 captures");
    folderBox.setColour (juce::ComboBox::backgroundColourId, palette::background);
    folderBox.setColour (juce::ComboBox::outlineColourId, palette::outline);
    folderBox.setColour (juce::ComboBox::textColourId, palette::text);
    folderBox.setColour (juce::ComboBox::arrowColourId, palette::textDim);
    folderBox.onChange = [this] { refilter(); };
    addAndMakeVisible (folderBox);

    search.setTextToShowWhenEmpty ("Search name or folder", palette::textDim);
    search.setFont (DieslLookAndFeel::font (15.0f));
    search.setIndents (32, 8);
    search.onTextChange = [this] { refilter(); };
    search.onReturnKey = [this] { list.grabKeyboardFocus(); };
    search.onEscapeKey = [this] { search.clear(); refilter(); };
    addAndMakeVisible (search);

    list.setRowHeight (46);
    list.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
    list.setWantsKeyboardFocus (true);
    addAndMakeVisible (list);

    foldersButton.onClick = [this] { showFolderMenu(); };
    hideButton.onClick = [this] { if (onHide) onHide(); };
    getMoreLink.setColour (juce::HyperlinkButton::textColourId, palette::accent);
    getMoreLink.setFont (DieslLookAndFeel::font (14.5f, true), false);
    getMoreLink.setTooltip ("Opens TONE3000: thousands of free amp, pedal and cabinet captures, downloaded straight into the library.");
    getMoreLink.onClick = [this] {
        if (onGetMore)
            onGetMore();
        else
            juce::URL ("https://www.tone3000.com").launchInDefaultBrowser();
    };
    addChildComponent (getMoreLink);
    ampsTab.setTooltip ("Amp captures (.nam): the main sound of your guitar");
    pedalsTab.setTooltip ("Pedal captures (.nam): drive, fuzz or boost in front of the amp");
    cabsTab.setTooltip ("Speaker cabinet IRs (.wav), only needed for amp captures without a cabinet");
    allButton.setTooltip ("Everything in your library");
    favButton.setTooltip ("Only the files you starred");
    recentButton.setTooltip ("What you used last");
    search.setTooltip ("Type part of a name or folder, e.g. \"marshall crunch\"");
    foldersButton.setTooltip ("Open the library folder, watch more folders or rescan");
    list.setTooltip ("Click a file to load it. Up/Down arrows try the next one while you play. The star marks a favourite.");
    addAndMakeVisible (hideButton);
    addAndMakeVisible (foldersButton);

    library.addChangeListener (this);
    processor.fileStatusChanged.addChangeListener (this);
    showKind (Library::Kind::amp);
}

LibraryPanel::~LibraryPanel()
{
    library.removeChangeListener (this);
    processor.fileStatusChanged.removeChangeListener (this);
}

void LibraryPanel::showKind (Library::Kind k)
{
    kind = k;
    ampsTab.setToggleState (k == Library::Kind::amp, juce::dontSendNotification);
    pedalsTab.setToggleState (k == Library::Kind::pedal, juce::dontSendNotification);
    cabsTab.setToggleState (k == Library::Kind::cab, juce::dontSendNotification);
    folderBox.setSelectedId (1, juce::dontSendNotification);
    updateFolders();
    refilter();
    resized();
}

juce::File LibraryPanel::currentFile() const
{
    return processor.getStatus (kind).file;
}

bool LibraryPanel::isFavourite (const Library::Item& item) const
{
    if (library.isFavourite (item.file))
        return true;
    for (const auto& step : item.steps)
        if (library.isFavourite (step))
            return true;
    return false;
}

void LibraryPanel::updateFolders()
{
    juce::StringArray folders;
    for (const auto& item : library.getItems (kind))
        folders.addIfNotAlreadyThere (item.folder);
    folders.sortNatural();
    const auto previous = folderBox.getText();
    folderBox.clear (juce::dontSendNotification);
    folderBox.addItem ("All folders", 1);
    for (int i = 0; i < folders.size(); ++i)
        folderBox.addItem (folders[i], i + 2);
    const int keep = folders.indexOf (previous);
    folderBox.setSelectedId (keep >= 0 ? keep + 2 : 1, juce::dontSendNotification);
}

void LibraryPanel::refilter()
{
    // Full rigs are amp captures; on the other tabs the filter is not there.
    if (kind != Library::Kind::amp && filter == Filter::fullRig)
        filter = Filter::all;
    rigButton.setVisible (kind == Library::Kind::amp);
    allButton.setToggleState (filter == Filter::all, juce::dontSendNotification);
    favButton.setToggleState (filter == Filter::favourites, juce::dontSendNotification);
    recentButton.setToggleState (filter == Filter::recent, juce::dontSendNotification);
    rigButton.setToggleState (filter == Filter::fullRig, juce::dontSendNotification);

    const auto words = juce::StringArray::fromTokens (search.getText().toLowerCase(), true);
    auto matches = [&words] (const Library::Item& item) {
        auto hay = (item.name + " " + item.folder).toLowerCase();
        for (const auto& step : item.steps) // a pack is found by the name of any of its steps
            hay << " " << step.getFileNameWithoutExtension().toLowerCase();
        for (const auto& w : words)
            if (! hay.contains (w))
                return false;
        return true;
    };

    visible.clearQuick();
    if (filter == Filter::recent)
    {
        // Recent keeps its own order (most recent first) and may list files outside watched folders.
        // A pack shows once, where its most recent step is.
        for (const auto& path : library.getRecent (kind))
        {
            const juce::File f (path);
            const int entry = library.entryIndex (kind, f);
            const auto item = entry >= 0 ? library.getEntries (kind)[entry]
                                         : Library::Item { f, f.getFileNameWithoutExtension(), f.getParentDirectory().getFileName() };
            bool listed = false;
            for (const auto& v : visible)
                listed = listed || v.file == item.file;
            if (! listed && f.existsAsFile() && matches (item))
                visible.add (item);
        }
    }
    else
    {
        for (const auto& item : library.getEntries (kind))
            if ((filter == Filter::all || (filter == Filter::fullRig ? Library::isFullRig (item.file) : isFavourite (item))) && matches (item)
                && (folderBox.getSelectedId() <= 1 || item.folder == folderBox.getText()))
                visible.add (item);
    }

    const bool emptyKind = library.getItems (kind).isEmpty();
    getMoreLink.setButtonText (kind == Library::Kind::cab ? "Get more cabinet IRs here (free on TONE3000)"
                                                          : (kind == Library::Kind::pedal ? "Get pedal captures here (free on TONE3000)"
                                                                                          : "Get more amp captures here (free on TONE3000)"));
    getMoreLink.setVisible (emptyKind);
    list.updateContent();
    syncSelection();
    repaint();
}

void LibraryPanel::syncSelection()
{
    const juce::ScopedValueSetter<bool> guard (syncing, true);
    const auto current = currentFile();
    for (int i = 0; i < visible.size(); ++i)
    {
        if (visible.getReference (i).contains (current))
        {
            list.selectRow (i, false, true);
            return;
        }
    }
    list.deselectAllRows();
}

juce::File LibraryPanel::neighbour (Library::Kind k, const juce::File& current, int delta)
{
    if (k != kind)
        showKind (k);
    if (visible.isEmpty())
        return library.step (k, current, delta);
    int index = -1;
    for (int i = 0; i < visible.size(); ++i)
        if (visible.getReference (i).contains (current))
            index = i;
    if (index < 0)
        return library.fileFor (k, visible.getReference (delta > 0 ? 0 : visible.size() - 1), current);
    return library.fileFor (k, visible.getReference ((index + delta + visible.size()) % visible.size()), current);
}

void LibraryPanel::load (int row)
{
    if (! juce::isPositiveAndBelow (row, visible.size()))
        return;
    // A pack loads the step played last in it (or its first); it is already playing when it holds the current file.
    const auto file = library.fileFor (kind, visible.getReference (row), currentFile());
    if (file == currentFile())
        return;
    library.markUsed (kind, file);
    processor.loadFile (kind, file);
}

void LibraryPanel::selectedRowsChanged (int lastRowSelected)
{
    // Arrow keys move the selection; loading on every move is what makes auditioning quick.
    if (! syncing)
        load (lastRowSelected);
}

void LibraryPanel::listBoxItemClicked (int row, const juce::MouseEvent& e)
{
    if (! juce::isPositiveAndBelow (row, visible.size()))
        return;
    if (e.x < starWidth)
    {
        // A pack's star: off clears every step, on marks the step that plays (or the first).
        const auto& item = visible.getReference (row);
        if (isFavourite (item))
        {
            library.setFavourite (item.file, false);
            for (const auto& step : item.steps)
                library.setFavourite (step, false);
        }
        else
            library.setFavourite (item.contains (currentFile()) ? currentFile() : item.file, true);
        return;
    }
    load (row);
}

juce::String LibraryPanel::getTooltipForRow (int row)
{
    if (! juce::isPositiveAndBelow (row, visible.size()))
        return {};
    const auto& item = visible.getReference (row);
    if (item.isPack())
        return "A pack of " + juce::String (item.steps.size()) + " captures of one amp at rising gain: click to load it, "
               "then turn Gain on the Amp page to switch between them\n" + item.file.getParentDirectory().getFullPathName();
    return "Click to load (arrows: next / previous), star = favourite\n" + item.file.getFullPathName();
}

void LibraryPanel::paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool selected)
{
    if (! juce::isPositiveAndBelow (row, visible.size()))
        return;
    const auto& item = visible.getReference (row);
    const auto current = currentFile();
    const bool loaded = item.contains (current);
    const bool fav = isFavourite (item);
    auto r = juce::Rectangle<int> (width, height).reduced (4, 2);

    if (selected || loaded)
    {
        g.setColour (palette::accent.withAlpha (selected ? 0.16f : 0.08f));
        g.fillRoundedRectangle (r.toFloat(), 7.0f);
    }
    if (loaded)
    {
        g.setColour (palette::accent);
        g.fillRoundedRectangle (r.removeFromLeft (3).toFloat().reduced (0.0f, 8.0f), 1.5f);
    }
    else
        r.removeFromLeft (3);

    auto starArea = r.removeFromLeft (starWidth - 7).toFloat();
    auto star = icons::star (fav);
    star.applyTransform (star.getTransformToScaleToFit (starArea.withSizeKeepingCentre (15.0f, 15.0f), true));
    if (fav)
    {
        g.setColour (palette::accent);
        g.fillPath (star);
    }
    else
    {
        g.setColour (palette::outline.brighter (0.2f));
        g.strokePath (star, juce::PathStrokeType (1.2f));
    }

    r.removeFromRight (8);
    // Full-rig captures carry a small badge (the cabinet is inside).
    if (kind == Library::Kind::amp && Library::isFullRig (item.file))
    {
        auto badge = r.removeFromRight (62).withSizeKeepingCentre (62, 18).toFloat();
        g.setColour (palette::accent.withAlpha (0.18f));
        g.fillRoundedRectangle (badge, 9.0f);
        g.setColour (palette::accent);
        g.setFont (DieslLookAndFeel::font (10.5f, true));
        g.drawText ("FULL RIG", badge, juce::Justification::centred);
        r.removeFromRight (6);
    }
    g.setColour (loaded ? palette::text : palette::text.withAlpha (0.9f));
    g.setFont (DieslLookAndFeel::font (15.0f, loaded));
    g.drawFittedText (item.name, r.removeFromTop (r.getHeight() / 2 + 2).withTrimmedTop (3), juce::Justification::bottomLeft, 1, 0.8f);
    g.setColour (palette::textDim);
    g.setFont (DieslLookAndFeel::font (12.5f));
    // A loaded pack says which step plays; the folder follows.
    juce::String detail = item.folder;
    if (item.isPack() && loaded)
        detail = "Gain " + juce::String (item.steps.indexOf (current) + 1) + " / " + juce::String (item.steps.size()) + "  "
                 + Library::packStepName (current.getFileNameWithoutExtension()) + "   " + item.folder;
    g.drawText (detail, r, juce::Justification::topLeft, true);
}

void LibraryPanel::changeListenerCallback (juce::ChangeBroadcaster* source)
{
    if (source == &library)
    {
        updateFolders();
        refilter();
    }
    else
    {
        syncSelection();
        list.repaint();
    }
}

void LibraryPanel::showFolderMenu()
{
    juce::PopupMenu menu;
    menu.addSectionHeader (kind == Library::Kind::cab ? "Folders with IR files" : (kind == Library::Kind::pedal ? "Folders with pedal captures (.nam)" : "Folders with amp captures (.nam)"));
    const auto folders = library.getFolders (kind);
    menu.addItem (3, "Open " + Library::standardFolder (kind).getFullPathName());
    for (int i = 1; i < folders.size(); ++i)
    {
        juce::PopupMenu sub;
        sub.addItem (1000 + i, "Stop watching this folder");
        sub.addItem (2000 + i, "Show in file manager");
        menu.addSubMenu (folders[i], sub);
    }
    menu.addSeparator();
    menu.addItem (1, "Watch another folder...");
    menu.addItem (2, "Rescan");

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&foldersButton), [this, folders] (int result) {
        if (result == 1)
        {
            chooser = std::make_unique<juce::FileChooser> ("Add a folder",
                                                           juce::File::getSpecialLocation (juce::File::userMusicDirectory));
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                                  [this] (const juce::FileChooser& fc) {
                                      if (fc.getResult().isDirectory())
                                          library.addFolder (kind, fc.getResult());
                                  });
        }
        else if (result == 2)
            library.rescan (kind);
        else if (result == 3)
            Library::standardFolder (kind).startAsProcess();
        else if (result >= 2000)
            juce::File (folders[result - 2000]).revealToUser();
        else if (result >= 1000)
            library.removeFolder (kind, folders[result - 1000]);
    });
}

void LibraryPanel::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (palette::panel);
    g.fillRoundedRectangle (r, 12.0f);
    g.setColour (palette::outline);
    g.drawRoundedRectangle (r.reduced (0.5f), 12.0f, 1.0f);

    g.setColour (palette::textDim);

    if (visible.isEmpty())
    {
        juce::String message;
        if (library.getItems (kind).isEmpty())
            message = juce::String (kind == Library::Kind::pedal ? "No pedal captures yet."
                                    : kind == Library::Kind::amp ? "No amp captures yet." : "No cabinet IRs yet.")
                      + "\nPut " + (kind == Library::Kind::cab ? ".wav files" : ".nam files") + " (subfolders are fine) into\n"
                      + Library::standardFolder (kind).getFullPathName() + "\nFolders... opens it.";
        else if (filter == Filter::favourites)
            message = "No favourites here yet.\nClick the star next to a file.";
        else
            message = "Nothing matches.";
        g.setFont (DieslLookAndFeel::font (14.5f));
        g.drawFittedText (message, list.getBounds().reduced (24), juce::Justification::centred, 4);
    }

    g.setFont (DieslLookAndFeel::font (12.5f));
    const auto footer = foldersButton.getBounds().withLeft (18).withRight (foldersButton.getX() - 8);
    int files = 0;
    for (const auto& item : visible)
        files += item.isPack() ? item.steps.size() : 1;
    g.drawText (juce::String (files) + (files == 1 ? " file" : " files") + "   arrows: audition", footer,
                juce::Justification::centredLeft);
}

void LibraryPanel::paintOverChildren (juce::Graphics& g)
{
    auto icon = icons::search();
    const auto sb = search.getBounds().toFloat();
    icon.applyTransform (icon.getTransformToScaleToFit (juce::Rectangle<float> (14.0f, 14.0f).withCentre ({ sb.getX() + 17.0f, sb.getCentreY() }), true));
    g.setColour (palette::textDim);
    g.strokePath (icon, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void LibraryPanel::resized()
{
    auto r = getLocalBounds().reduced (14);
    auto tabs = r.removeFromTop (36);
    hideButton.setBounds (tabs.removeFromRight (30).withSizeKeepingCentre (30, 30));
    tabs.removeFromRight (6);
    const int tabW = tabs.getWidth() / 3;
    // In the order of the signal and of what changes most: amps, cabs, then the pedal captures (#30).
    ampsTab.setBounds (tabs.removeFromLeft (tabW).withTrimmedRight (3));
    cabsTab.setBounds (tabs.removeFromLeft (tabW).withTrimmedRight (3).withTrimmedLeft (3));
    pedalsTab.setBounds (tabs.withTrimmedLeft (3));
    r.removeFromTop (12);

    search.setBounds (r.removeFromTop (36));
    r.removeFromTop (8);
    folderBox.setBounds (r.removeFromTop (32));
    r.removeFromTop (8);

    auto filters = r.removeFromTop (30);
    const int w = filters.getWidth() / (kind == Library::Kind::amp ? 4 : 3);
    allButton.setBounds (filters.removeFromLeft (w).withTrimmedRight (3));
    favButton.setBounds (filters.removeFromLeft (w).withTrimmedRight (3).withTrimmedLeft (3));
    if (kind == Library::Kind::amp)
    {
        recentButton.setBounds (filters.removeFromLeft (w).withTrimmedRight (3).withTrimmedLeft (3));
        rigButton.setBounds (filters.withTrimmedLeft (3));
    }
    else
        recentButton.setBounds (filters.withTrimmedLeft (3));
    r.removeFromTop (8);

    auto footer = r.removeFromBottom (34);
    foldersButton.setBounds (footer.removeFromRight (110));
    r.removeFromBottom (6);
    list.setBounds (r);
    getMoreLink.setBounds (r.withSizeKeepingCentre (r.getWidth() - 20, 30).translated (0, 64));
}

} // namespace ampstack
