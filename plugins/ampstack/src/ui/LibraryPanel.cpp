#include "LibraryPanel.h"

namespace ampstack
{

namespace
{
    constexpr int starWidth = 34;
}

LibraryPanel::LibraryPanel (AmpStackProcessor& p) : processor (p), library (p.getLibrary())
{
    for (auto* b : { &ampsTab, &pedalsTab, &cabsTab })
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
    for (auto* b : { &allButton, &favButton, &recentButton })
    {
        b->setColour (juce::TextButton::buttonOnColourId, palette::panelRaised.brighter (0.25f));
        b->setColour (juce::TextButton::textColourOnId, palette::text);
        addAndMakeVisible (b);
    }
    allButton.onClick = [setFilter] { setFilter (Filter::all); };
    favButton.onClick = [setFilter] { setFilter (Filter::favourites); };
    recentButton.onClick = [setFilter] { setFilter (Filter::recent); };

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
    getMoreLink.setTooltip ("Opens tone3000.com: thousands of free amp, pedal and cabinet captures. Put the downloads into the library folder.");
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
}

juce::File LibraryPanel::currentFile() const
{
    return processor.getStatus (kind).file;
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
    allButton.setToggleState (filter == Filter::all, juce::dontSendNotification);
    favButton.setToggleState (filter == Filter::favourites, juce::dontSendNotification);
    recentButton.setToggleState (filter == Filter::recent, juce::dontSendNotification);

    const auto words = juce::StringArray::fromTokens (search.getText().toLowerCase(), true);
    auto matches = [&words] (const Library::Item& item) {
        const auto hay = (item.name + " " + item.folder).toLowerCase();
        for (const auto& w : words)
            if (! hay.contains (w))
                return false;
        return true;
    };

    visible.clearQuick();
    if (filter == Filter::recent)
    {
        // Recent keeps its own order (most recent first) and may list files outside watched folders.
        for (const auto& path : library.getRecent (kind))
        {
            const juce::File f (path);
            Library::Item item { f, f.getFileNameWithoutExtension(), f.getParentDirectory().getFileName() };
            if (f.existsAsFile() && matches (item))
                visible.add (item);
        }
    }
    else
    {
        for (const auto& item : library.getItems (kind))
            if ((filter == Filter::all || library.isFavourite (item.file)) && matches (item)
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
        if (visible.getReference (i).file == current)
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
        if (visible.getReference (i).file == current)
            index = i;
    if (index < 0)
        return visible.getReference (delta > 0 ? 0 : visible.size() - 1).file;
    return visible.getReference ((index + delta + visible.size()) % visible.size()).file;
}

void LibraryPanel::load (int row)
{
    if (! juce::isPositiveAndBelow (row, visible.size()))
        return;
    const auto file = visible.getReference (row).file;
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
        const auto file = visible.getReference (row).file;
        library.setFavourite (file, ! library.isFavourite (file));
        return;
    }
    load (row);
}

juce::String LibraryPanel::getTooltipForRow (int row)
{
    return juce::isPositiveAndBelow (row, visible.size())
               ? "Click to load (arrows: next / previous), star = favourite\n" + visible.getReference (row).file.getFullPathName()
               : juce::String();
}

void LibraryPanel::paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool selected)
{
    if (! juce::isPositiveAndBelow (row, visible.size()))
        return;
    const auto& item = visible.getReference (row);
    const bool loaded = item.file == currentFile();
    const bool fav = library.isFavourite (item.file);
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
    g.setColour (loaded ? palette::text : palette::text.withAlpha (0.9f));
    g.setFont (DieslLookAndFeel::font (15.0f, loaded));
    g.drawFittedText (item.name, r.removeFromTop (r.getHeight() / 2 + 2).withTrimmedTop (3), juce::Justification::bottomLeft, 1, 0.8f);
    g.setColour (palette::textDim);
    g.setFont (DieslLookAndFeel::font (12.5f));
    g.drawFittedText (item.folder, r, juce::Justification::topLeft, 1, 0.8f);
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
    g.drawText (juce::String (visible.size()) + (visible.size() == 1 ? " file" : " files") + "   arrows: audition", footer,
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
    ampsTab.setBounds (tabs.removeFromLeft (tabW).withTrimmedRight (3));
    pedalsTab.setBounds (tabs.removeFromLeft (tabW).withTrimmedRight (3).withTrimmedLeft (3));
    cabsTab.setBounds (tabs.withTrimmedLeft (3));
    r.removeFromTop (12);

    search.setBounds (r.removeFromTop (36));
    r.removeFromTop (8);
    folderBox.setBounds (r.removeFromTop (32));
    r.removeFromTop (8);

    auto filters = r.removeFromTop (30);
    const int w = filters.getWidth() / 3;
    allButton.setBounds (filters.removeFromLeft (w).withTrimmedRight (3));
    favButton.setBounds (filters.removeFromLeft (w).withTrimmedRight (3).withTrimmedLeft (3));
    recentButton.setBounds (filters.withTrimmedLeft (3));
    r.removeFromTop (8);

    auto footer = r.removeFromBottom (34);
    foldersButton.setBounds (footer.removeFromRight (110));
    r.removeFromBottom (6);
    list.setBounds (r);
    getMoreLink.setBounds (r.withSizeKeepingCentre (r.getWidth() - 20, 30).translated (0, 64));
}

} // namespace ampstack
