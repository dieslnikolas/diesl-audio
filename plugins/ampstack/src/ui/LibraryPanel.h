#pragma once

#include "../PluginProcessor.h"
#include "shared/ui/Widgets.h"

namespace ampstack
{

// Browser for amp captures and cabinet IRs. Built for auditioning: a click or an arrow key loads
// the file right away while you keep playing; search, favourites and recent narrow the list.
// A capture pack is one row ("Vox AC30S1 - 10 steps"); the Amp page's Gain knob steps through it.
class LibraryPanel : public juce::Component,
                     private juce::ListBoxModel,
                     private juce::ChangeListener
{
public:
    explicit LibraryPanel (AmpStackProcessor& p);
    ~LibraryPanel() override;

    void showKind (Library::Kind k);
    Library::Kind getKind() const { return kind; }
    void focusList() { list.grabKeyboardFocus(); }
    std::function<void()> onHide;
    // The "get more" link: opens the TONE3000 window (else tone3000.com in the browser).
    std::function<void()> onGetMore;
    // The file before / after current in the list as shown (wraps); falls back to the whole library.
    juce::File neighbour (Library::Kind k, const juce::File& current, int delta);

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;

private:
    enum class Filter { all, favourites, recent, fullRig };

    int getNumRows() override { return visible.size(); }
    void paintListBoxItem (int row, juce::Graphics&, int width, int height, bool selected) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;
    void selectedRowsChanged (int lastRowSelected) override;
    void returnKeyPressed (int row) override { load (row); }
    juce::String getTooltipForRow (int row) override;

    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void refilter();
    void syncSelection();
    void load (int row);
    void showFolderMenu();
    juce::File currentFile() const;
    // A pack entry is a favourite when one of its steps is.
    bool isFavourite (const Library::Item& item) const;

    AmpStackProcessor& processor;
    Library& library;
    Library::Kind kind = Library::Kind::amp;
    Filter filter = Filter::all;

    juce::TextButton ampsTab { "AMPS" }, pedalsTab { "PEDALS" }, cabsTab { "CABS" };
    IconButton hideButton { "Hide the library (L)", icons::chevron (true) };
    juce::HyperlinkButton getMoreLink { "Get more here (free on TONE3000)", juce::URL() };
    juce::TextButton allButton { "All" }, favButton { "Favourites" }, recentButton { "Recent" }, rigButton { "Full rig" };
    juce::TextEditor search;
    juce::ComboBox folderBox; // narrows the list to one pack / folder
    void updateFolders();
    juce::ListBox list { "library", this };
    juce::TextButton foldersButton { "Folders..." };
    juce::Array<Library::Item> visible;
    std::unique_ptr<juce::FileChooser> chooser;
    bool syncing = false;
};

} // namespace ampstack
