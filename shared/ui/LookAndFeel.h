#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace diesl
{

namespace palette
{
    inline const juce::Colour background { 0xff111317 };
    inline const juce::Colour panel { 0xff191c22 };
    inline const juce::Colour panelRaised { 0xff21252d };
    inline const juce::Colour outline { 0xff2c313b };
    inline const juce::Colour text { 0xffeae7e2 };
    inline const juce::Colour textDim { 0xff8a909b };
    inline const juce::Colour accent { 0xfff5a524 };
    inline const juce::Colour danger { 0xffe8505b };
} // namespace palette

class DieslLookAndFeel : public juce::LookAndFeel_V4
{
public:
    DieslLookAndFeel();

    static juce::Font font (float height, bool bold = false);

    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float min, float max,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;
    void drawPopupMenuBackground (juce::Graphics&, int width, int height) override;
    juce::Font getPopupMenuFont() override { return font (15.0f); }
    void fillTextEditorBackground (juce::Graphics&, int width, int height, juce::TextEditor&) override;
    void drawTextEditorOutline (juce::Graphics&, int width, int height, juce::TextEditor&) override;
    void drawScrollbar (juce::Graphics&, juce::ScrollBar&, int x, int y, int w, int h, bool vertical, int thumbStart,
                        int thumbSize, bool over, bool down) override;
    int getDefaultScrollbarWidth() override { return 8; }
};

// The brand mark every Diesl plugin wears at the top left: three stacked bars (the first in the plugin's own colour),
// the plugin's name and DIESL AUDIO under it. AmpStack, VoxStack and each Diesl module plugin draw the same.
void paintBrand (juce::Graphics& g, juce::Rectangle<int> area, const juce::String& name, juce::Colour first);

// Small vector icons drawn as paths, so nothing depends on an icon font.
namespace icons
{
    juce::Path power();
    juce::Path star (bool filled);
    juce::Path chevron (bool right);
    juce::Path search();
    juce::Path folder();
    juce::Path hamburger();
    juce::Path tuningFork();
    juce::Path save();
    juce::Path bolt(); // lightning: low latency
} // namespace icons

} // namespace diesl
