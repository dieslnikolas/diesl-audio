#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "LookAndFeel.h"

namespace diesl
{

// Tooltips that wait on every element. JUCE's TooltipWindow shows the next tip at once while one was just
// visible, so sweeping across the UI pops help everywhere; here each newly hovered element starts its own
// delay from zero.
class DelayedTooltipWindow : public juce::TooltipWindow
{
public:
    explicit DelayedTooltipWindow (juce::Component* parent, int delayMs = 800)
        : juce::TooltipWindow (parent, 30), delay ((juce::uint32) delayMs) {}

    juce::String getTipFor (juce::Component& c) override
    {
        const auto now = juce::Time::getApproximateMillisecondCounter();
        const auto tip = juce::TooltipWindow::getTipFor (c);
        if (&c != hovered.getComponent() || tip != hoveredTip)
        {
            hovered = &c;
            hoveredTip = tip;
            since = now;
        }
        return now - since >= delay ? tip : juce::String();
    }

private:
    juce::Component::SafePointer<juce::Component> hovered;
    juce::String hoveredTip;
    juce::uint32 since = 0, delay;
};

// Rotary knob with its name underneath, bound to a parameter. Double-click resets to default.
// help: the hover text after the name (what the knob does and when to touch it).
class Knob : public juce::Component
{
public:
    Knob (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::String& label, juce::Colour colour,
          const juce::String& help = {})
        : title (label)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        slider.setColour (juce::Slider::rotarySliderFillColourId, colour);
        slider.setMouseDragSensitivity (220);
        slider.setVelocityBasedMode (false);
        slider.setScrollWheelEnabled (true);
        addAndMakeVisible (slider);
        attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, paramId, slider);
        if (auto* p = state.getParameter (paramId))
            slider.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
        slider.onValueChange = [this] { repaint(); };
        setHelp (help);
    }

    void setHelp (const juce::String& text) { slider.setTooltip (text.isEmpty() ? title : title + ": " + text); }

    // Compact knobs everywhere (2026-11-25): the graphs get the room. A row of knobs is this tall, each knob at
    // most this wide (the dial about 60 px, label and value under it).
    static constexpr int rowHeight = 96, maxWidth = 92, minWidth = 64;
    // Lays knobs out in one row centred in r, compact.
    template <typename Array>
    static void layoutRow (Array& knobs, juce::Rectangle<int> r)
    {
        const int count = knobs.size();
        if (count == 0)
            return;
        const int w = juce::jlimit (minWidth, maxWidth, r.getWidth() / count);
        auto row = r.withSizeKeepingCentre (w * count, std::min (rowHeight, r.getHeight()));
        for (auto* k : knobs)
            k->setBounds (row.removeFromLeft (w));
    }

    void resized() override
    {
        auto r = getLocalBounds();
        r.removeFromBottom (30);
        const int s = std::min (r.getWidth(), r.getHeight());
        slider.setBounds (r.withSizeKeepingCentre (s, s));
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().removeFromBottom (30);
        g.setColour (palette::text);
        g.setFont (DieslLookAndFeel::font (11.5f, true));
        g.drawText (title.toUpperCase(), r.removeFromTop (15), juce::Justification::centred);
        g.setColour (palette::textDim);
        g.setFont (DieslLookAndFeel::font (11.5f));
        g.drawText (slider.getTextFromValue (slider.getValue()), r, juce::Justification::centred);
    }

    juce::Slider slider;

private:
    juce::String title;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

class PowerButton : public juce::ToggleButton
{
public:
    PowerButton (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, juce::Colour colour)
    {
        setColour (juce::ToggleButton::tickColourId, colour);
        setTooltip ("Turn this block on or off");
        attachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (state, paramId, *this);
    }

private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> attachment;
};

namespace palette
{
    inline const juce::Colour on { 0xff35d07f };
    inline const juce::Colour off { 0xffe5484d };
} // namespace palette

// Switch that always says what state it is in: green "ON", red "OFF".
class OnOffButton : public juce::Button
{
public:
    explicit OnOffButton (const juce::String& name) : juce::Button (name) { setClickingTogglesState (true); }

    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        const bool isOn = getToggleState();
        const auto colour = isOn ? palette::on : palette::off;
        auto r = getLocalBounds().toFloat().reduced (1.0f);

        if (isOn)
        {
            g.setColour (colour.withAlpha (0.18f));
            g.fillRoundedRectangle (r.expanded (1.0f), 8.0f);
        }
        g.setColour (palette::panelRaised.brighter (over ? 0.08f : 0.0f).darker (down ? 0.1f : 0.0f));
        g.fillRoundedRectangle (r, 7.0f);
        g.setColour (colour.withAlpha (isOn ? 0.9f : 0.6f));
        g.drawRoundedRectangle (r, 7.0f, 1.4f);

        auto content = r.reduced (12.0f, 0.0f);
        auto pill = content.removeFromRight (46.0f).withSizeKeepingCentre (46.0f, 22.0f);
        g.setColour (colour.withAlpha (isOn ? 1.0f : 0.85f));
        g.fillRoundedRectangle (pill, 11.0f);
        g.setColour (palette::background);
        g.setFont (DieslLookAndFeel::font (12.5f, true));
        g.drawText (isOn ? "ON" : "OFF", pill, juce::Justification::centred);

        g.setColour (palette::text);
        g.setFont (DieslLookAndFeel::font (14.5f, true));
        g.drawFittedText (getName(), content.toNearestInt(), juce::Justification::centredLeft, 1, 0.85f);
    }
};

// Flat button drawing a vector icon.
class IconButton : public juce::Button
{
public:
    IconButton (const juce::String& name, juce::Path p, bool filledIcon = false)
        : juce::Button (name), path (std::move (p)), filled (filledIcon)
    {
        setTooltip (name);
    }

    void setIcon (juce::Path p, bool filledIcon)
    {
        path = std::move (p);
        filled = filledIcon;
        repaint();
    }

    juce::Colour iconColour = palette::text;
    bool solid = false; // round raised background, for buttons that float over other content
    juce::Colour onColour = palette::accent; // background tint while toggled on (toggle buttons)

    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        auto r = getLocalBounds().toFloat();
        if (solid)
        {
            const auto circle = r.reduced (1.0f);
            juce::Path p;
            p.addEllipse (circle);
            juce::DropShadow (juce::Colours::black.withAlpha (0.6f), 8, { 0, 2 }).drawForPath (g, p);
            g.setColour (palette::panelRaised.brighter (over ? 0.15f : 0.05f));
            g.fillEllipse (circle);
            g.setColour (palette::accent.withAlpha (over ? 0.9f : 0.5f));
            g.drawEllipse (circle, 1.2f);
        }
        else if (getToggleState())
        {
            g.setColour (onColour.withAlpha (0.28f));
            g.fillRoundedRectangle (r, 7.0f);
            g.setColour (onColour);
            g.drawRoundedRectangle (r.reduced (0.5f), 7.0f, 1.2f);
        }
        else if (over || down)
        {
            g.setColour (palette::panelRaised.brighter (down ? 0.05f : 0.12f));
            g.fillRoundedRectangle (r, 6.0f);
        }
        auto p = path;
        const float inset = std::min (r.getWidth(), r.getHeight()) * 0.3f;
        p.applyTransform (p.getTransformToScaleToFit (r.reduced (inset), true));
        g.setColour (! isEnabled() ? palette::outline : (getToggleState() ? onColour.brighter (0.3f) : iconColour));
        if (filled)
            g.fillPath (p);
        else
            g.strokePath (p, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

private:
    juce::Path path;
    bool filled = false;
};

// Peak meter with a slow fall, fed from the processor's atomic peaks.
class LevelMeter : public juce::Component
{
public:
    void setLevel (float peak)
    {
        const float db = juce::Decibels::gainToDecibels (peak, -60.0f);
        level = std::max (db, level - 1.5f);
        if (db >= -0.1f)
            clipHold = 30;
        else if (clipHold > 0)
            --clipHold;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (palette::panelRaised);
        g.fillRoundedRectangle (r, 2.0f);
        const float norm = juce::jlimit (0.0f, 1.0f, (level + 60.0f) / 60.0f);
        auto filled = r.withWidth (r.getWidth() * norm);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3ec9b6), r.getX(), 0.0f, palette::danger, r.getRight(), 0.0f, false));
        g.saveState();
        g.reduceClipRegion (filled.toNearestInt());
        g.fillRoundedRectangle (r, 2.0f);
        g.restoreState();
        if (clipHold > 0)
        {
            g.setColour (palette::danger);
            g.fillRect (r.removeFromRight (4.0f));
        }
    }

private:
    float level = -60.0f;
    int clipHold = 0;
};

} // namespace diesl
