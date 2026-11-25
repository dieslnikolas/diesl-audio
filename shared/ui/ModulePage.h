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

    // A picture above the knobs. The height is its share: whatever the switches and the compact knob row leave is
    // shared out in proportion (so the graphs use the whole page); flexible (height < 0) takes the rest first.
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
        const int switchRow = (! switches.isEmpty() || ! choices.isEmpty()) ? 48 : 0;
        const int knobRow = knobs.isEmpty() ? 0 : Knob::rowHeight + 4;
        const int gaps = 12 * (int) pictures.size();
        const int room = std::max (0, r.getHeight() - switchRow - knobRow - gaps);
        int asked = 0, flexible = 0;
        for (auto& [picture, height] : pictures)
            height < 0 ? ++flexible : asked += height;
        // Flexible pictures take what is left after the others' asked heights; with none, everyone grows in proportion.
        const float scale = flexible > 0 || asked == 0 ? 1.0f : std::max (1.0f, (float) room / (float) asked);
        const int flexHeight = flexible > 0 ? std::max (120, (room - asked) / flexible) : 0;
        for (auto& [picture, height] : pictures)
        {
            picture->setBounds (r.removeFromTop (height < 0 ? flexHeight : (int) ((float) height * scale)));
            r.removeFromTop (12);
        }
        if (! switches.isEmpty() || ! choices.isEmpty())
        {
            auto row = r.removeFromTop (34);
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
            r.removeFromTop (14);
        }
        Knob::layoutRow (knobs, r);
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
