#include "LookAndFeel.h"

namespace ampstack
{

AmpLookAndFeel::AmpLookAndFeel()
{
    setDefaultSansSerifTypefaceName ("Noto Sans");

    setColour (juce::ResizableWindow::backgroundColourId, palette::background);
    setColour (juce::Label::textColourId, palette::text);
    setColour (juce::TextButton::buttonColourId, palette::panelRaised);
    setColour (juce::TextButton::buttonOnColourId, palette::accent);
    setColour (juce::TextButton::textColourOffId, palette::text);
    setColour (juce::TextButton::textColourOnId, palette::background);
    setColour (juce::TextEditor::backgroundColourId, palette::background);
    setColour (juce::TextEditor::textColourId, palette::text);
    setColour (juce::TextEditor::highlightColourId, palette::accent.withAlpha (0.35f));
    setColour (juce::TextEditor::outlineColourId, palette::outline);
    setColour (juce::TextEditor::focusedOutlineColourId, palette::accent);
    setColour (juce::CaretComponent::caretColourId, palette::accent);
    setColour (juce::PopupMenu::backgroundColourId, palette::panelRaised);
    setColour (juce::PopupMenu::textColourId, palette::text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, palette::accent.withAlpha (0.2f));
    setColour (juce::PopupMenu::highlightedTextColourId, palette::text);
    setColour (juce::PopupMenu::headerTextColourId, palette::textDim);
    setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::ListBox::outlineColourId, juce::Colours::transparentBlack);
    setColour (juce::ScrollBar::thumbColourId, palette::outline);
    setColour (juce::AlertWindow::backgroundColourId, palette::panel);
    setColour (juce::AlertWindow::textColourId, palette::text);
    setColour (juce::AlertWindow::outlineColourId, palette::outline);
    setColour (juce::Slider::textBoxTextColourId, palette::text);
    setColour (juce::TooltipWindow::backgroundColourId, palette::panelRaised);
    setColour (juce::TooltipWindow::textColourId, palette::text);
    setColour (juce::TooltipWindow::outlineColourId, palette::outline);
}

juce::Font AmpLookAndFeel::font (float height, bool bold)
{
    return juce::Font (juce::FontOptions ("Noto Sans", height, bold ? juce::Font::bold : juce::Font::plain));
}

void AmpLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end,
                                       juce::Slider& slider)
{
    const auto colour = slider.findColour (juce::Slider::rotarySliderFillColourId);
    const auto bounds = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (4.0f);
    const float size = std::min (bounds.getWidth(), bounds.getHeight());
    const auto centre = bounds.getCentre();
    const float radius = size * 0.5f;
    const float track = std::max (3.0f, radius * 0.11f);
    const float angle = start + pos * (end - start);
    const bool hot = slider.isMouseOverOrDragging();

    // Value arc; bipolar parameters (range symmetric around 0) grow from the top.
    const auto range = slider.getRange();
    const bool bipolar = range.getStart() < 0.0 && range.getEnd() > 0.0
                         && std::abs (range.getStart() + range.getEnd()) < 1.0e-6 * range.getLength();
    const float from = bipolar ? (start + end) * 0.5f : start;
    const float arcRadius = radius - track * 0.5f;

    juce::Path bg;
    bg.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f, start, end, true);
    g.setColour (palette::background);
    g.strokePath (bg, juce::PathStrokeType (track, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    if (slider.isEnabled())
    {
        juce::Path value;
        value.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f, std::min (from, angle), std::max (from, angle), true);
        g.setColour (colour.withAlpha (hot ? 1.0f : 0.9f));
        g.strokePath (value, juce::PathStrokeType (track, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // Knob body with a soft top light.
    const float bodyRadius = radius - track * 2.2f;
    const auto body = juce::Rectangle<float> (bodyRadius * 2.0f, bodyRadius * 2.0f).withCentre (centre);
    g.setGradientFill (juce::ColourGradient (palette::panelRaised.brighter (0.25f), centre.x, body.getY(),
                                             palette::panelRaised.darker (0.35f), centre.x, body.getBottom(), false));
    g.fillEllipse (body);
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.drawEllipse (body, 1.0f);

    // Pointer.
    const auto tip = centre.getPointOnCircumference (bodyRadius * 0.82f, angle);
    const auto base = centre.getPointOnCircumference (bodyRadius * 0.35f, angle);
    g.setColour (slider.isEnabled() ? palette::text : palette::textDim);
    g.drawLine ({ base, tip }, std::max (2.0f, radius * 0.07f));

    // Value text while touched.
    if (hot)
    {
        g.setColour (palette::text);
        g.setFont (font (std::max (11.0f, radius * 0.3f), true));
        const auto text = slider.getTextFromValue (slider.getValue());
        g.drawFittedText (text, body.toNearestInt().reduced (2).withTrimmedTop ((int) (bodyRadius * 1.1f)), juce::Justification::centredTop, 1);
    }
}

void AmpLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                                       juce::Slider::SliderStyle, juce::Slider& slider)
{
    const auto r = juce::Rectangle<int> (x, y, w, h).toFloat();
    const auto trackArea = r.withSizeKeepingCentre (r.getWidth(), 4.0f);
    g.setColour (palette::background);
    g.fillRoundedRectangle (trackArea, 2.0f);
    g.setColour (slider.findColour (juce::Slider::trackColourId));
    g.fillRoundedRectangle (trackArea.withRight (pos), 2.0f);
    g.setColour (palette::text);
    g.fillEllipse (juce::Rectangle<float> (12.0f, 12.0f).withCentre ({ pos, r.getCentreY() }));
}

void AmpLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool highlighted, bool)
{
    // Power LED: a ring with a lit centre in the button's tick colour.
    const auto colour = b.findColour (juce::ToggleButton::tickColourId);
    const auto r = b.getLocalBounds().toFloat().reduced (2.0f);
    const float s = std::min (r.getWidth(), r.getHeight());
    const auto circle = juce::Rectangle<float> (s, s).withCentre (r.getCentre());
    const bool lit = b.getToggleState();

    if (lit)
    {
        g.setColour (colour.withAlpha (0.25f));
        g.fillEllipse (circle.expanded (2.0f));
    }
    g.setColour (lit ? colour : palette::panelRaised);
    g.fillEllipse (circle);
    g.setColour (lit ? colour.brighter (0.4f) : (highlighted ? palette::textDim : palette::outline));
    g.drawEllipse (circle, 1.2f);

    auto icon = icons::power();
    icon.applyTransform (icon.getTransformToScaleToFit (circle.reduced (s * 0.27f), true));
    g.setColour (lit ? palette::background : palette::textDim);
    g.strokePath (icon, juce::PathStrokeType (std::max (1.4f, s * 0.08f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void AmpLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& base, bool highlighted, bool down)
{
    const auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    auto colour = b.getToggleState() ? b.findColour (juce::TextButton::buttonOnColourId) : base;
    if (down)
        colour = colour.darker (0.2f);
    else if (highlighted)
        colour = colour.brighter (0.12f);
    g.setColour (colour);
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (b.getToggleState() ? colour.brighter (0.2f) : palette::outline);
    g.drawRoundedRectangle (r, 6.0f, 1.0f);
}

juce::Font AmpLookAndFeel::getTextButtonFont (juce::TextButton&, int buttonHeight)
{
    return font (std::min (15.0f, buttonHeight * 0.5f), true);
}

void AmpLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int width, int height)
{
    g.fillAll (palette::panelRaised);
    g.setColour (palette::outline);
    g.drawRect (0, 0, width, height);
}

void AmpLookAndFeel::fillTextEditorBackground (juce::Graphics& g, int width, int height, juce::TextEditor& e)
{
    g.setColour (e.findColour (juce::TextEditor::backgroundColourId));
    g.fillRoundedRectangle (juce::Rectangle<int> (width, height).toFloat(), 6.0f);
}

void AmpLookAndFeel::drawTextEditorOutline (juce::Graphics& g, int width, int height, juce::TextEditor& e)
{
    g.setColour (e.hasKeyboardFocus (true) ? palette::accent.withAlpha (0.7f) : palette::outline);
    g.drawRoundedRectangle (juce::Rectangle<int> (width, height).toFloat().reduced (0.5f), 6.0f, 1.0f);
}

void AmpLookAndFeel::drawScrollbar (juce::Graphics& g, juce::ScrollBar&, int x, int y, int w, int h, bool vertical,
                                    int thumbStart, int thumbSize, bool over, bool down)
{
    const auto thumb = vertical ? juce::Rectangle<int> (x, thumbStart, w, thumbSize) : juce::Rectangle<int> (thumbStart, y, thumbSize, h);
    g.setColour (over || down ? palette::textDim : palette::outline);
    g.fillRoundedRectangle (thumb.toFloat().reduced (2.0f), 3.0f);
}

namespace icons
{
    juce::Path power()
    {
        juce::Path p;
        p.addCentredArc (0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.75f, juce::MathConstants<float>::twoPi - 0.75f, true);
        p.startNewSubPath (0.0f, -1.25f);
        p.lineTo (0.0f, -0.1f);
        return p;
    }

    juce::Path star (bool)
    {
        juce::Path p;
        p.addStar ({}, 5, 0.45f, 1.0f, 0.0f);
        return p;
    }

    juce::Path chevron (bool right)
    {
        juce::Path p;
        const float d = right ? 1.0f : -1.0f;
        p.startNewSubPath (-0.4f * d, -1.0f);
        p.lineTo (0.4f * d, 0.0f);
        p.lineTo (-0.4f * d, 1.0f);
        return p;
    }

    juce::Path search()
    {
        juce::Path p;
        p.addEllipse (-1.0f, -1.0f, 1.4f, 1.4f);
        p.startNewSubPath (0.2f, 0.2f);
        p.lineTo (1.0f, 1.0f);
        return p;
    }

    juce::Path folder()
    {
        juce::Path p;
        p.startNewSubPath (-1.0f, -0.7f);
        p.lineTo (-0.3f, -0.7f);
        p.lineTo (-0.1f, -0.45f);
        p.lineTo (1.0f, -0.45f);
        p.lineTo (1.0f, 0.8f);
        p.lineTo (-1.0f, 0.8f);
        p.closeSubPath();
        return p;
    }
} // namespace icons

} // namespace ampstack
