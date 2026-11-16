#pragma once

#include "../PluginProcessor.h"
#include "shared/ui/Widgets.h"

namespace ampstack
{

// The question before leaving a preset with unsaved edits, drawn over the whole editor: what changed, and
// Discard (red), Save (green, own presets only), Save as new, Cancel. Lives inside the plugin window, so it
// works the same in every host.
class UnsavedPanel : public juce::Component
{
public:
    enum class Choice { cancel, discard, save, saveAsNew };

    UnsavedPanel()
    {
        style (discard, palette::off, palette::text);
        style (save, palette::on, palette::background);
        style (saveAsNew, palette::panelRaised, palette::text);
        saveAsNew.setColour (juce::TextButton::buttonColourId, palette::accent.withAlpha (0.25f));
        discard.setTooltip ("Throw the edits away and switch");
        save.setTooltip ("Save the edits into this preset, then switch");
        saveAsNew.setTooltip ("Keep this preset as it was and save the edits as a new user preset, then switch");
        cancel.setTooltip ("Stay on this preset with your edits");
        const std::pair<juce::TextButton*, Choice> buttons[] { { &discard, Choice::discard }, { &save, Choice::save },
                                                                { &saveAsNew, Choice::saveAsNew }, { &cancel, Choice::cancel } };
        for (auto [b, c] : buttons)
        {
            b->onClick = [this, c = c] { finish (c); };
            addAndMakeVisible (b);
        }
        setWantsKeyboardFocus (true);
    }

    // Shows the question over parent. factory: the preset cannot be overwritten, so only "Save as new" saves.
    void ask (juce::Component& parent, const juce::String& presetName, const juce::String& changes, bool factory,
              std::function<void (Choice)> answer)
    {
        name = presetName;
        changeText = changes;
        onAnswer = std::move (answer);
        save.setVisible (! factory);
        saveAsNew.setButtonText (factory ? "Save as my preset" : "Save as new");
        parent.addAndMakeVisible (this);
        setBounds (parent.getLocalBounds());
        toFront (true);
        grabKeyboardFocus();
    }

    bool isAsking() const { return isShowing(); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colours::black.withAlpha (0.55f));
        const auto box = card().toFloat();
        g.setColour (palette::background);
        g.fillRoundedRectangle (box, 12.0f);
        g.setColour (palette::outline);
        g.drawRoundedRectangle (box.reduced (0.5f), 12.0f, 1.0f);

        auto area = card().reduced (28, 22);
        g.setColour (palette::text);
        g.setFont (DieslLookAndFeel::font (20.0f, true));
        g.drawText ("Unsaved changes", area.removeFromTop (30), juce::Justification::centredLeft);
        g.setFont (DieslLookAndFeel::font (14.5f));
        g.setColour (palette::textDim);
        g.drawFittedText ("\"" + name + "\" has edits that are not saved.", area.removeFromTop (24), juce::Justification::centredLeft, 1);
        if (changeText.isNotEmpty())
        {
            g.setColour (palette::accent);
            g.drawFittedText (changeText, area.removeFromTop (24), juce::Justification::centredLeft, 1);
        }
    }

    void resized() override
    {
        auto row = card().reduced (28, 22).removeFromBottom (36);
        cancel.setBounds (row.removeFromRight (96));
        row.removeFromRight (8);
        if (save.isVisible())
        {
            save.setBounds (row.removeFromRight (96));
            row.removeFromRight (8);
        }
        saveAsNew.setBounds (row.removeFromRight (150));
        discard.setBounds (row.removeFromLeft (110));
    }

    bool keyPressed (const juce::KeyPress& key) override
    {
        if (key == juce::KeyPress::escapeKey)
            finish (Choice::cancel);
        else if (key == juce::KeyPress::returnKey)
            finish (save.isVisible() ? Choice::save : Choice::saveAsNew);
        else
            return false;
        return true;
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! card().contains (e.getPosition()))
            finish (Choice::cancel);
    }

private:
    juce::Rectangle<int> card() const { return getLocalBounds().withSizeKeepingCentre (560, 180); }

    static void style (juce::TextButton& b, juce::Colour fill, juce::Colour text)
    {
        b.setColour (juce::TextButton::buttonColourId, fill);
        b.setColour (juce::TextButton::textColourOffId, text);
    }

    void finish (Choice c)
    {
        auto answer = std::move (onAnswer);
        onAnswer = nullptr;
        if (auto* parent = getParentComponent())
            parent->removeChildComponent (this);
        if (answer)
            answer (c);
    }

    juce::String name, changeText;
    std::function<void (Choice)> onAnswer;
    juce::TextButton discard { "Discard" }, save { "Save" }, saveAsNew { "Save as new" }, cancel { "Cancel" };
};

} // namespace ampstack
