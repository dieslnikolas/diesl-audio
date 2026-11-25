#include "LookAndFeel.h"

namespace diesl
{

DieslLookAndFeel::DieslLookAndFeel()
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

juce::Font DieslLookAndFeel::font (float height, bool bold)
{
    return juce::Font (juce::FontOptions ("Noto Sans", height, bold ? juce::Font::bold : juce::Font::plain));
}

void DieslLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end,
                                       juce::Slider& slider)
{
    // A machined knob sitting in a lit ring: the value arc glows in the block colour, the body has a
    // drop shadow, a brushed rim and a soft top light, the pointer is a small glowing LED line.
    const auto colour = slider.findColour (juce::Slider::rotarySliderFillColourId);
    const auto bounds = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (6.0f);
    const float size = std::min (bounds.getWidth(), bounds.getHeight());
    const auto centre = bounds.getCentre();
    const float radius = size * 0.5f;
    const float track = std::max (3.0f, radius * 0.09f);
    const float angle = start + pos * (end - start);
    const bool hot = slider.isMouseOverOrDragging();
    const bool enabled = slider.isEnabled();

    const auto range = slider.getRange();
    const bool bipolar = range.getStart() < 0.0 && range.getEnd() > 0.0
                         && std::abs (range.getStart() + range.getEnd()) < 1.0e-6 * range.getLength();
    const float from = bipolar ? (start + end) * 0.5f : start;
    const float arcRadius = radius - track * 0.5f;

    // Scale ticks just outside the knob.
    const float tickInner = arcRadius - track * 1.9f, tickOuter = arcRadius - track * 1.2f;
    g.setColour (palette::outline.brighter (0.15f));
    for (int i = 0; i <= 10; ++i)
    {
        const float a = start + (end - start) * (float) i / 10.0f;
        g.drawLine ({ centre.getPointOnCircumference (tickInner, a), centre.getPointOnCircumference (tickOuter, a) },
                    i == 0 || i == 10 || i == 5 ? 1.6f : 1.0f);
    }

    juce::Path bg;
    bg.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f, start, end, true);
    g.setColour (palette::background.darker (0.3f));
    g.strokePath (bg, juce::PathStrokeType (track, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    if (enabled && std::abs (angle - from) > 0.001f)
    {
        juce::Path value;
        value.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f, std::min (from, angle), std::max (from, angle), true);
        juce::Path stroked;
        juce::PathStrokeType (track, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createStrokedPath (stroked, value);
        juce::DropShadow (colour.withAlpha (hot ? 0.75f : 0.5f), (int) (track * (hot ? 4.0f : 3.0f)), {}).drawForPath (g, stroked);
        g.setGradientFill (juce::ColourGradient (colour.brighter (0.35f), centre.x, centre.y - radius,
                                                 colour.darker (0.15f), centre.x, centre.y + radius, false));
        g.fillPath (stroked);
    }

    // Body: shadow, rim, face.
    const float bodyRadius = tickInner - track * 0.9f;
    const auto body = juce::Rectangle<float> (bodyRadius * 2.0f, bodyRadius * 2.0f).withCentre (centre);
    {
        juce::Path shadow;
        shadow.addEllipse (body.translated (0.0f, bodyRadius * 0.12f));
        juce::DropShadow (juce::Colours::black.withAlpha (0.65f), (int) (bodyRadius * 0.35f), {}).drawForPath (g, shadow);
    }
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff5a606b), centre.x, body.getY(),
                                             juce::Colour (0xff15171b), centre.x, body.getBottom(), false));
    g.fillEllipse (body);

    const auto face = body.reduced (bodyRadius * 0.13f);
    juce::ColourGradient faceFill (juce::Colour (0xff3b404a), face.getX() + face.getWidth() * 0.3f, face.getY() + face.getHeight() * 0.25f,
                                   juce::Colour (0xff1c1f25), face.getRight(), face.getBottom(), true);
    g.setGradientFill (faceFill);
    g.fillEllipse (face);

    // Fine concentric machining rings and a soft specular highlight.
    g.setColour (juce::Colours::white.withAlpha (0.035f));
    for (float k = 0.25f; k < 1.0f; k += 0.18f)
        g.drawEllipse (face.reduced (face.getWidth() * 0.5f * (1.0f - k)), 1.0f);
    const auto spec = face.withSizeKeepingCentre (face.getWidth() * 0.62f, face.getHeight() * 0.36f)
                          .translated (0.0f, -face.getHeight() * 0.22f);
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (hot ? 0.16f : 0.11f), spec.getCentreX(), spec.getY(),
                                             juce::Colours::transparentWhite, spec.getCentreX(), spec.getBottom(), false));
    g.fillEllipse (spec);
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.drawEllipse (body, 1.0f);

    // Pointer: a short LED line near the edge, glowing in the block colour.
    const auto tip = centre.getPointOnCircumference (bodyRadius * 0.78f, angle);
    const auto base = centre.getPointOnCircumference (bodyRadius * 0.42f, angle);
    juce::Path pointer;
    pointer.startNewSubPath (base);
    pointer.lineTo (tip);
    juce::Path pointerStroke;
    juce::PathStrokeType (std::max (2.4f, radius * 0.075f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded)
        .createStrokedPath (pointerStroke, pointer);
    const auto led = enabled ? colour.brighter (0.5f) : palette::textDim;
    if (enabled)
        juce::DropShadow (colour.withAlpha (0.9f), (int) (radius * 0.18f), {}).drawForPath (g, pointerStroke);
    g.setColour (led);
    g.fillPath (pointerStroke);
}

void DieslLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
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

void DieslLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool highlighted, bool)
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

void DieslLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& base, bool highlighted, bool down)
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

juce::Font DieslLookAndFeel::getTextButtonFont (juce::TextButton&, int buttonHeight)
{
    return font (std::min (15.0f, buttonHeight * 0.5f), true);
}

void DieslLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int width, int height)
{
    g.fillAll (palette::panelRaised);
    g.setColour (palette::outline);
    g.drawRect (0, 0, width, height);
}

void DieslLookAndFeel::fillTextEditorBackground (juce::Graphics& g, int width, int height, juce::TextEditor& e)
{
    g.setColour (e.findColour (juce::TextEditor::backgroundColourId));
    g.fillRoundedRectangle (juce::Rectangle<int> (width, height).toFloat(), 6.0f);
}

void DieslLookAndFeel::drawTextEditorOutline (juce::Graphics& g, int width, int height, juce::TextEditor& e)
{
    g.setColour (e.hasKeyboardFocus (true) ? palette::accent.withAlpha (0.7f) : palette::outline);
    g.drawRoundedRectangle (juce::Rectangle<int> (width, height).toFloat().reduced (0.5f), 6.0f, 1.0f);
}

void DieslLookAndFeel::drawScrollbar (juce::Graphics& g, juce::ScrollBar&, int x, int y, int w, int h, bool vertical,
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

    juce::Path tuningFork()
    {
        juce::Path p;
        p.startNewSubPath (-0.45f, -1.0f);
        p.lineTo (-0.45f, 0.05f);
        p.quadraticTo (-0.45f, 0.45f, 0.0f, 0.45f);
        p.quadraticTo (0.45f, 0.45f, 0.45f, 0.05f);
        p.lineTo (0.45f, -1.0f);
        p.startNewSubPath (0.0f, 0.45f);
        p.lineTo (0.0f, 1.0f);
        return p;
    }

    juce::Path bolt()
    {
        juce::Path p;
        p.startNewSubPath (0.25f, -1.0f);
        p.lineTo (-0.6f, 0.15f);
        p.lineTo (-0.05f, 0.15f);
        p.lineTo (-0.25f, 1.0f);
        p.lineTo (0.6f, -0.2f);
        p.lineTo (0.05f, -0.2f);
        p.closeSubPath();
        return p;
    }

    juce::Path save()
    {
        juce::Path p; // floppy disk
        p.startNewSubPath (-1.0f, -1.0f);
        p.lineTo (0.6f, -1.0f);
        p.lineTo (1.0f, -0.6f);
        p.lineTo (1.0f, 1.0f);
        p.lineTo (-1.0f, 1.0f);
        p.closeSubPath();
        p.startNewSubPath (-0.5f, -1.0f);
        p.lineTo (-0.5f, -0.45f);
        p.lineTo (0.4f, -0.45f);
        p.lineTo (0.4f, -1.0f);
        p.addRectangle (-0.55f, 0.15f, 1.1f, 0.85f);
        return p;
    }

    juce::Path hamburger()
    {
        juce::Path p;
        for (float y : { -0.7f, 0.0f, 0.7f })
        {
            p.startNewSubPath (-1.0f, y);
            p.lineTo (1.0f, y);
        }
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

void paintBrand (juce::Graphics& g, juce::Rectangle<int> logo, const juce::String& name, juce::Colour first)
{
    auto mark = logo.removeFromLeft (26).withSizeKeepingCentre (22, 22).toFloat();
    const juce::Colour bars[] { first, palette::accent, juce::Colour (0xffff6fae) };
    for (int i = 0; i < 3; ++i)
    {
        g.setColour (bars[i]);
        g.fillRoundedRectangle (mark.removeFromTop (6.0f).withTrimmedRight ((float) (i % 2) * 6.0f), 2.0f);
        mark.removeFromTop (2.0f);
    }
    logo.removeFromLeft (8);
    g.setColour (palette::text);
    g.setFont (DieslLookAndFeel::font (21.0f, true));
    g.drawText (name.toUpperCase(), logo.removeFromTop (logo.getHeight() / 2 + 6), juce::Justification::bottomLeft);
    g.setColour (palette::textDim);
    g.setFont (DieslLookAndFeel::font (11.5f));
    g.drawText ("DIESL AUDIO", logo, juce::Justification::topLeft);
}

} // namespace diesl
