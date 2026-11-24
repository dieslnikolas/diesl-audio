#pragma once

#include "Widgets.h"

namespace diesl
{

// Label, live meter and a small gain knob in one strip (the IN / OUT of AmpStack's and VoxStack's header).
class GainControl : public juce::Component
{
public:
    GainControl (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::String& label);
    void setLevel (float peak) { meter.setLevel (peak); }
    // Optional on/off pill in the label row (the output's safety limiter).
    void addSwitch (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::String& label,
                    const juce::String& help);
    void setSwitchActive (bool limiting);
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    juce::String name;
    juce::Slider knob;
    LevelMeter meter;
    std::unique_ptr<juce::ToggleButton> pill;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> pillAttachment;
    bool pillActive = false;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

inline GainControl::GainControl (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::String& label)
    : name (label)
{
    knob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    knob.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    knob.setColour (juce::Slider::rotarySliderFillColourId, palette::accent);
    knob.setMouseDragSensitivity (220);
    knob.setTooltip (label == "IN" ? "Input gain before the chain (double-click: 0 dB)" : "Master output (double-click: 0 dB)");
    knob.onValueChange = [this] { repaint(); };
    addAndMakeVisible (knob);
    addAndMakeVisible (meter);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, paramId, knob);
    knob.setDoubleClickReturnValue (true, 0.0);
}

namespace detail
{
    // Small text pill: green outline when on, red when off, filled while it is working.
    class Pill : public juce::ToggleButton
    {
    public:
        explicit Pill (const juce::String& t) : juce::ToggleButton (t) {}
        bool active = false;
        void paintButton (juce::Graphics& g, bool over, bool) override
        {
            const auto colour = getToggleState() ? palette::on : palette::off;
            auto r = getLocalBounds().toFloat().reduced (1.0f);
            if (getToggleState() && active)
            {
                g.setColour (colour.withAlpha (0.35f));
                g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
            }
            g.setColour (colour.withAlpha (over ? 1.0f : 0.8f));
            g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.2f);
            g.setFont (DieslLookAndFeel::font (10.5f, true));
            g.drawText (getButtonText(), r, juce::Justification::centred);
        }
    };
} // namespace detail

inline void GainControl::addSwitch (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::String& label,
                             const juce::String& help)
{
    pill = std::make_unique<detail::Pill> (label);
    pill->setTooltip (help + " Lights up while it is catching peaks.");
    pillAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (state, paramId, *pill);
    addAndMakeVisible (*pill);
    resized();
}

inline void GainControl::setSwitchActive (bool limiting)
{
    if (auto* p = dynamic_cast<detail::Pill*> (pill.get()); p != nullptr && p->active != limiting)
    {
        p->active = limiting;
        p->repaint();
    }
}

inline void GainControl::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().withTrimmedRight (56).reduced (0, 8);
    auto top = r.removeFromTop (18);
    g.setColour (palette::textDim);
    g.setFont (DieslLookAndFeel::font (12.0f, true));
    g.drawText (name, top, juce::Justification::centredLeft);
    g.setColour (palette::text);
    g.setFont (DieslLookAndFeel::font (12.5f));
    g.drawText (knob.getTextFromValue (knob.getValue()), top, juce::Justification::centredRight);
}

inline void GainControl::resized()
{
    auto r = getLocalBounds();
    knob.setBounds (r.removeFromRight (50).withSizeKeepingCentre (48, 48));
    r.removeFromRight (6);
    meter.setBounds (r.reduced (0, 8).withTrimmedTop (24).withHeight (8));
    if (pill != nullptr)
        pill->setBounds (r.reduced (0, 8).removeFromTop (18).withSizeKeepingCentre (46, 16).translated (-6, 0));
}


} // namespace diesl
