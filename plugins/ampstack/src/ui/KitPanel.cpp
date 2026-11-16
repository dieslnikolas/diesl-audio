#include "KitPanel.h"

namespace ampstack
{

namespace
{
    constexpr int rowHeight = 50, top = 132;
}

KitPanel::KitPanel (AmpStackProcessor& p) : processor (p)
{
    for (const auto& item : soundKit())
    {
        auto* row = rows.add (new Row());
        row->item = &item;
        row->download.setTooltip ("Opens the free download on tone3000.com. Sign in (free), press Download, then put the files into the folder.");
        row->download.onClick = [url = juce::String (item.url)] { juce::URL (url).launchInDefaultBrowser(); };
        row->folder.setTooltip ("Opens the folder where these files belong. A downloaded .zip can go in as it is.");
        row->folder.onClick = [folder = juce::String (item.folder)] {
            const auto dir = Library::dataDirectory().getChildFile (folder);
            dir.createDirectory();
            dir.startAsProcess();
        };
        addAndMakeVisible (row->download);
        addAndMakeVisible (row->folder);
    }

    closeButton.onClick = [this] { if (onClose) onClose(); };
    addAndMakeVisible (closeButton);

    showAtStart.setToggleState (processor.getLibrary().getSetting ("kit_at_start", true), juce::dontSendNotification);
    showAtStart.setColour (juce::ToggleButton::textColourId, palette::textDim);
    showAtStart.setColour (juce::ToggleButton::tickColourId, palette::on);
    showAtStart.onClick = [this] { processor.getLibrary().setSetting ("kit_at_start", showAtStart.getToggleState()); };
    addAndMakeVisible (showAtStart);

    setVisible (false);
    setOpaque (true);
    refresh();
}

bool KitPanel::isComplete() const
{
    for (const auto& item : soundKit())
        if (kitFiles (item).isEmpty())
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
        refresh();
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
        row->files = kitFiles (*row->item).size();
    }
    repaint();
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
    g.setFont (AmpLookAndFeel::font (24.0f, true));
    g.drawText ("Sound kit", area.removeFromTop (32), juce::Justification::centredLeft);

    int ready = 0;
    for (auto* row : rows)
        ready += row->files > 0 ? 1 : 0;
    g.setFont (AmpLookAndFeel::font (14.5f));
    g.setColour (palette::textDim);
    const juce::String steps = ready == rows.size()
        ? "All set. Every factory preset has its amp and cabinet - pick one and play."
        : "The factory presets use these free amps and cabinets (" + juce::String (ready) + " of " + juce::String (rows.size())
              + " in place).\n1. Download page: sign in on TONE3000 (free) and press Download.   "
                "2. Open folder and put the files (or the zip) in.   3. The mark turns green by itself.";
    g.drawFittedText (steps, area.removeFromTop (64), juce::Justification::topLeft, 3);

    for (int i = 0; i < rows.size(); ++i)
    {
        const auto* row = rows[i];
        auto line = juce::Rectangle<int> (40, top + i * rowHeight, getWidth() - 80, rowHeight - 6);
        g.setColour (palette::panel);
        g.fillRoundedRectangle (line.toFloat(), 8.0f);

        const bool ok = row->files > 0;
        auto mark = line.removeFromLeft (44).toFloat().withSizeKeepingCentre (22.0f, 22.0f);
        juce::Path tick;
        if (ok)
        {
            tick.startNewSubPath (mark.getX() + 4.0f, mark.getCentreY());
            tick.lineTo (mark.getX() + 9.0f, mark.getBottom() - 5.0f);
            tick.lineTo (mark.getRight() - 4.0f, mark.getY() + 5.0f);
        }
        else
        {
            tick.startNewSubPath (mark.getX() + 5.0f, mark.getY() + 5.0f);
            tick.lineTo (mark.getRight() - 5.0f, mark.getBottom() - 5.0f);
            tick.startNewSubPath (mark.getRight() - 5.0f, mark.getY() + 5.0f);
            tick.lineTo (mark.getX() + 5.0f, mark.getBottom() - 5.0f);
        }
        const auto colour = ok ? palette::on : palette::off;
        g.setColour (colour.withAlpha (0.18f));
        g.fillEllipse (mark.expanded (4.0f));
        g.setColour (colour);
        g.strokePath (tick, juce::PathStrokeType (2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        line.removeFromRight (290);
        auto textArea = line.reduced (4, 4);
        g.setColour (palette::text);
        g.setFont (AmpLookAndFeel::font (15.0f, true));
        g.drawFittedText (row->item->title, textArea.removeFromTop (textArea.getHeight() / 2), juce::Justification::bottomLeft, 1);
        g.setColour (palette::textDim);
        g.setFont (AmpLookAndFeel::font (12.5f));
        const auto detail = juce::String (row->item->usedFor) + "   |   "
                            + (ok ? juce::String (row->files) + (row->files == 1 ? " file in " : " files in ") : juce::String ("put it into "))
                            + row->item->folder;
        g.drawFittedText (detail, textArea, juce::Justification::topLeft, 1, 0.8f);
    }
}

void KitPanel::resized()
{
    for (int i = 0; i < rows.size(); ++i)
    {
        auto line = juce::Rectangle<int> (40, top + i * rowHeight, getWidth() - 80, rowHeight - 6);
        auto buttons = line.removeFromRight (290).reduced (6, 8);
        rows[i]->folder.setBounds (buttons.removeFromRight (130));
        buttons.removeFromRight (8);
        rows[i]->download.setBounds (buttons.removeFromRight (140));
    }
    auto bottom = getLocalBounds().reduced (40, 20).removeFromBottom (36);
    closeButton.setBounds (bottom.removeFromRight (120));
    showAtStart.setBounds (bottom.removeFromLeft (420));
}

} // namespace ampstack
