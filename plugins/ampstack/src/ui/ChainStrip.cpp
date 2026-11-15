#include "ChainStrip.h"

namespace ampstack
{

ChainStrip::ChainStrip (AmpStackProcessor& p) : processor (p)
{
    for (const auto& info : moduleInfos())
        addAndMakeVisible (powers.add (new PowerButton (p.getState(), info.enableId, juce::Colour (info.colour))));
    startTimerHz (8);
}

void ChainStrip::setSelected (Module m)
{
    selected = m;
    repaint();
}

juce::Rectangle<float> ChainStrip::blockBounds (int index) const
{
    const float gap = 14.0f;
    const float w = (getWidth() - 32.0f - gap * (numModules - 1)) / numModules;
    return { 16.0f + index * (w + gap), 10.0f, w, (float) getHeight() - 20.0f };
}

void ChainStrip::resized()
{
    for (int i = 0; i < numModules; ++i)
    {
        const auto b = blockBounds (i);
        powers[i]->setBounds (juce::Rectangle<int> (22, 22).withPosition ((int) b.getRight() - 28, (int) b.getY() + 8));
    }
}

juce::String ChainStrip::subtitleFor (Module m) const
{
    auto& s = processor.getState();
    auto value = [&s] (const char* id) { return s.getRawParameterValue (id)->load(); };
    auto text = [&s] (const char* id) { auto* p = s.getParameter (id); return p->getCurrentValueAsText(); };

    switch (m)
    {
        case Module::gate: return text (ids::gateThreshold);
        case Module::comp: return text (ids::compRatio) + "  " + text (ids::compThreshold);
        case Module::pitch:
            return value (ids::pitchMode) < 0.5f ? juce::String ("Octaver") : "Shift " + text (ids::shiftSemitones);
        case Module::amp:
        {
            const auto st = processor.getModelStatus();
            if (st.state == AmpStackProcessor::LoadState::loading) return "Loading...";
            if (st.state == AmpStackProcessor::LoadState::failed) return "Load failed";
            return st.file == juce::File() ? juce::String ("No model") : st.file.getFileNameWithoutExtension();
        }
        case Module::cab:
        {
            const auto st = processor.getImpulseStatus();
            return st.file == juce::File() ? juce::String ("No IR") : st.file.getFileNameWithoutExtension();
        }
        case Module::eq: return "Low cut " + text (ids::eqLowCut);
        case Module::doubler: return "Mix " + text (ids::dblMix);
        case Module::bass: return text (ids::bassLevel);
    }
    return {};
}

void ChainStrip::paint (juce::Graphics& g)
{
    // Signal line behind the blocks.
    const float midY = getHeight() * 0.5f;
    g.setColour (palette::outline);
    g.fillRect (juce::Rectangle<float> (0.0f, midY - 1.0f, (float) getWidth(), 2.0f));

    for (int i = 0; i < numModules; ++i)
    {
        const auto& info = moduleInfos()[(size_t) i];
        const auto colour = juce::Colour (info.colour);
        const auto b = blockBounds (i);
        const bool isOn = processor.getState().getRawParameterValue (info.enableId)->load() > 0.5f;
        const bool isSelected = info.module == selected;

        if (isSelected)
        {
            g.setColour (colour.withAlpha (0.18f));
            g.fillRoundedRectangle (b.expanded (4.0f), 12.0f);
        }

        g.setColour (i == hovered && ! isSelected ? palette::panelRaised.brighter (0.06f) : palette::panelRaised);
        g.fillRoundedRectangle (b, 9.0f);
        g.setColour (isSelected ? colour : palette::outline);
        g.drawRoundedRectangle (b.reduced (0.5f), 9.0f, isSelected ? 1.8f : 1.0f);

        // Colour bar on the left edge: full colour when on, dim when bypassed.
        g.setColour (isOn ? colour : colour.withAlpha (0.18f));
        g.fillRoundedRectangle (b.withWidth (5.0f).reduced (0.0f, 10.0f).translated (6.0f, 0.0f), 2.5f);

        auto text = b.reduced (18.0f, 8.0f).withTrimmedRight (20.0f);
        g.setColour (isOn ? palette::text : palette::textDim);
        g.setFont (AmpLookAndFeel::font (15.5f, true));
        g.drawText (info.shortName, text.removeFromTop (text.getHeight() * 0.5f), juce::Justification::bottomLeft);
        g.setColour (palette::textDim.withAlpha (isOn ? 1.0f : 0.6f));
        g.setFont (AmpLookAndFeel::font (12.5f));
        g.drawFittedText (subtitleFor (info.module), text.toNearestInt().withWidth ((int) b.getWidth() - 26), juce::Justification::topLeft, 1, 0.85f);
    }
}

int ChainStrip::blockAt (juce::Point<float> pos) const
{
    for (int i = 0; i < numModules; ++i)
        if (blockBounds (i).contains (pos))
            return i;
    return -1;
}

void ChainStrip::mouseUp (const juce::MouseEvent& e)
{
    const int i = blockAt (e.position);
    if (i >= 0 && onSelect)
        onSelect (moduleInfos()[(size_t) i].module);
}

void ChainStrip::mouseMove (const juce::MouseEvent& e)
{
    const int i = blockAt (e.position);
    if (i != hovered)
    {
        hovered = i;
        setMouseCursor (i >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
        repaint();
    }
}

void ChainStrip::mouseExit (const juce::MouseEvent&)
{
    hovered = -1;
    repaint();
}

void ChainStrip::timerCallback() { repaint(); }

} // namespace ampstack
