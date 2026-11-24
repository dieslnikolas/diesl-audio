#pragma once

#include "shared/core/EffectModule.h"
#include "Widgets.h"

namespace diesl
{

// The body of a module's page, laid out top to bottom: pictures (graphs, curves), a row of switches, and
// one row of knobs centred in the space that is left, as large as it allows.
class ModulePage : public juce::Component
{
public:
    ModulePage (juce::AudioProcessorValueTreeState& s, const EffectModule& m)
        : state (s), module (m), colour (m.getInfo().colour) {}

    Knob* addKnob (const char* paramId, const char* label)
    {
        auto* k = knobs.add (new Knob (state, paramId, label, colour, module.getHelp (paramId)));
        addAndMakeVisible (k);
        return k;
    }

    // A picture above the knobs, at a fixed height.
    template <typename T>
    T* addPicture (std::unique_ptr<T> picture, int height)
    {
        auto* raw = picture.get();
        addAndMakeVisible (*raw);
        pictures.push_back ({ std::move (picture), height });
        return raw;
    }

    // A switch bound to a parameter, in the row under the pictures.
    OnOffButton* addSwitch (const char* paramId, const char* label, const char* tooltip)
    {
        auto* b = addSwitch (label, tooltip);
        attachments.add (new juce::AudioProcessorValueTreeState::ButtonAttachment (state, paramId, *b));
        return b;
    }

    // A menu bound to a choice parameter, in the switch row after the switches.
    juce::ComboBox* addChoice (const char* paramId, const juce::StringArray& items, const char* tooltip)
    {
        auto* box = choices.add (new juce::ComboBox());
        box->addItemList (items, 1);
        box->setColour (juce::ComboBox::backgroundColourId, palette::panelRaised);
        box->setColour (juce::ComboBox::outlineColourId, palette::outline);
        box->setColour (juce::ComboBox::textColourId, palette::text);
        box->setColour (juce::ComboBox::arrowColourId, palette::textDim);
        box->setTooltip (tooltip);
        choiceAttachments.add (new juce::AudioProcessorValueTreeState::ComboBoxAttachment (state, paramId, *box));
        addAndMakeVisible (box);
        return box;
    }

    // A switch that is not a parameter (a listening aid); wire up onClick yourself.
    OnOffButton* addSwitch (const char* label, const char* tooltip)
    {
        auto* b = switches.add (new OnOffButton (label));
        b->setTooltip (tooltip);
        addAndMakeVisible (b);
        return b;
    }

    void resized() override
    {
        auto r = getLocalBounds();
        for (auto& [picture, height] : pictures)
        {
            picture->setBounds (r.removeFromTop (height));
            r.removeFromTop (14);
        }
        if (! switches.isEmpty() || ! choices.isEmpty())
        {
            auto row = r.removeFromTop (36);
            for (auto* b : switches)
            {
                b->setBounds (row.removeFromLeft (180));
                row.removeFromLeft (8);
            }
            for (auto* c : choices)
            {
                c->setBounds (row.removeFromLeft (150));
                row.removeFromLeft (8);
            }
            r.removeFromTop (16);
        }
        if (! knobs.isEmpty())
        {
            const int count = knobs.size();
            const int knobW = juce::jlimit (78, 132, r.getWidth() / count);
            const int knobH = juce::jlimit (110, 168, r.getHeight());
            auto row = r.withSizeKeepingCentre (knobW * count, knobH);
            for (auto* k : knobs)
                k->setBounds (row.removeFromLeft (knobW));
        }
    }

protected:
    juce::AudioProcessorValueTreeState& state;
    const EffectModule& module;
    juce::Colour colour;

private:
    std::vector<std::pair<std::unique_ptr<juce::Component>, int>> pictures;
    juce::OwnedArray<OnOffButton> switches;
    juce::OwnedArray<juce::AudioProcessorValueTreeState::ButtonAttachment> attachments;
    juce::OwnedArray<Knob> knobs;
    juce::OwnedArray<juce::ComboBox> choices;
    juce::OwnedArray<juce::AudioProcessorValueTreeState::ComboBoxAttachment> choiceAttachments;
};

} // namespace diesl
