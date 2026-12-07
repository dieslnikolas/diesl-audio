#include "BlockPresetBar.h"

namespace diesl
{

BlockPresetBar::BlockPresetBar (juce::AudioProcessorValueTreeState& state, BlockPresetSpec spec, juce::Colour colour, juce::File root)
    : presets (state, std::move (spec), std::move (root))
{
    const auto block = presets.getSpec().folder;
    prev.onClick = [this] { load (presets.neighbour (current, -1)); };
    next.onClick = [this] { load (presets.neighbour (current, 1)); };
    nameButton.onClick = [this] { showMenu(); };
    nameButton.setTooltip (block + " presets: only this block changes, the rest of the chain stays. "
                           "Shared with the Diesl " + block + " plugin.");
    nameButton.setColour (juce::TextButton::buttonColourId, palette::panelRaised);
    nameButton.setColour (juce::TextButton::textColourOffId, palette::text);
    saveButton.setTooltip ("Save these " + block + " settings as your own preset");
    saveButton.onClick = [this] {
        if (current.isNotEmpty() && ! presets.isFactory (current))
            presets.save (current);
        else
            showSaveAs();
        updateName();
    };
    saveButton.onColour = colour;

    for (auto* c : std::initializer_list<juce::Component*> { &prev, &nameButton, &next, &saveButton })
        addAndMakeVisible (c);

    current = presets.findMatch();
    updateName();
    startTimerHz (4);
}

BlockPresetBar::~BlockPresetBar() { saveDialog.reset(); }

void BlockPresetBar::resized()
{
    auto r = getLocalBounds();
    saveButton.setBounds (r.removeFromRight (r.getHeight()));
    r.removeFromRight (4);
    prev.setBounds (r.removeFromLeft (r.getHeight()));
    next.setBounds (r.removeFromRight (r.getHeight()));
    nameButton.setBounds (r.reduced (2, 0));
}

void BlockPresetBar::timerCallback() { updateName(); }

void BlockPresetBar::updateName()
{
    const auto match = presets.findMatch (current);
    juce::String text;
    if (match.isNotEmpty())
    {
        current = match;
        text = match;
    }
    else
        text = current.isNotEmpty() ? current + "  *" : juce::String ("- " + presets.getSpec().folder + " presets -");
    if (text != nameButton.getButtonText())
    {
        nameButton.setButtonText (text);
        // What the current preset is for, in front of the general help.
        const auto block = presets.getSpec().folder;
        const auto source = presets.sourceOf (current), hint = presets.hintOf (current);
        nameButton.setTooltip ((source.isNotEmpty() ? source + (hint.isNotEmpty() ? ": " + hint : juce::String()) + ". " : juce::String())
                               + block + " presets: only this block changes, the rest of the chain stays. "
                               "Shared with the Diesl " + block + " plugin.");
    }
}

void BlockPresetBar::load (const juce::String& name)
{
    if (presets.load (name))
        current = name;
    updateName();
}

juce::PopupMenu BlockPresetBar::createMenu()
{
    presets.refresh(); // files may have been added in the other plugin or by hand
    menuFactory.clear();
    menuUser = presets.getUserNames();
    const auto shown = presets.findMatch (current);

    // A factory preset, with a few words on what it suits; its id points into menuFactory.
    auto add = [&] (juce::PopupMenu& m, const juce::String& name) {
        menuFactory.add (name);
        juce::PopupMenu::Item item (name);
        item.setID (menuFactory.size()).setTicked (name == shown);
        item.shortcutKeyDescription = presets.hintOf (name);
        m.addItem (item);
    };

    // Factory presets grouped by what they are for. A source with categories (the synth's styles) is a
    // Style > Category > preset submenu, the others a header with their presets under it.
    juce::PopupMenu menu;
    bool stylesHeader = false;
    for (const auto& source : presets.getSources())
    {
        const auto categories = presets.getCategories (source);
        if (categories.isEmpty())
        {
            menu.addSectionHeader (source);
            for (const auto& name : presets.getFactoryNames (source))
                add (menu, name);
            continue;
        }
        if (! std::exchange (stylesHeader, true))
            menu.addSectionHeader ("Styles");
        juce::PopupMenu style;
        for (const auto& category : categories)
        {
            juce::PopupMenu sub;
            const auto names = presets.getFactoryNames (source, category);
            for (const auto& name : names)
                add (sub, name);
            style.addSubMenu (category + "  (" + juce::String (names.size()) + ")", sub, true, nullptr, names.contains (shown));
        }
        menu.addSubMenu (source, style, true, nullptr, presets.sourceOf (shown) == source);
    }
    menu.addSectionHeader ("Your presets");
    if (menuUser.isEmpty())
        menu.addItem (-1, "Nothing saved yet - set the knobs and press Save", false);
    for (int i = 0; i < menuUser.size(); ++i)
        menu.addItem (1000 + i, menuUser[i], true, menuUser[i] == shown);
    menu.addSeparator();
    menu.addItem (2000, "Save as new preset...");
    const bool canDelete = current.isNotEmpty() && menuUser.contains (current);
    menu.addItem (2001, canDelete ? "Delete \"" + current + "\"" : juce::String ("Delete (your presets only)"), canDelete);
    menu.addItem (2002, "Open the " + presets.getSpec().folder + " preset folder");
    return menu;
}

void BlockPresetBar::showMenu()
{
    createMenu().showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&nameButton).withMinimumWidth (nameButton.getWidth()),
                                [this, factory = menuFactory, user = menuUser] (int r) {
                                    if (r >= 1 && r <= factory.size())
                                        load (factory[r - 1]);
                                    else if (r >= 1000 && r < 1000 + user.size())
                                        load (user[r - 1000]);
                                    else if (r == 2000)
                                        showSaveAs();
                                    else if (r == 2001 && presets.remove (current))
                                    {
                                        current = {};
                                        updateName();
                                    }
                                    else if (r == 2002)
                                        presets.getUserDirectory().getParentDirectory().startAsProcess();
                                });
}

void BlockPresetBar::showSaveAs()
{
    const auto suggestion = current.isEmpty() || presets.isFactory (current) ? presets.suggestUserName (current) : current;
    saveDialog = std::make_unique<juce::AlertWindow> ("Save " + presets.getSpec().folder + " preset",
                                                      "Saved to your presets for this block. Factory presets stay unchanged.",
                                                      juce::MessageBoxIconType::NoIcon, this);
    saveDialog->addTextEditor ("name", suggestion);
    saveDialog->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    saveDialog->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    saveDialog->enterModalState (true, juce::ModalCallbackFunction::create ([this] (int result) {
        if (result == 1 && saveDialog != nullptr)
        {
            auto name = saveDialog->getTextEditorContents ("name").trim();
            if (presets.getFactoryNames().contains (name))
                name = presets.suggestUserName (name); // never over a factory preset
            if (presets.save (name))
                current = name;
            updateName();
        }
        saveDialog.reset();
    }), false);
}

} // namespace diesl
