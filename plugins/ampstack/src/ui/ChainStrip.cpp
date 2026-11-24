#include "ChainStrip.h"

#include "ModulePanel.h"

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

namespace
{
    // Visual groups of the chain: what goes into the amp, the amp itself and what comes after it.
    struct Group
    {
        const char* label;
        int first, count;
    };
    constexpr Group groups[] { { "PRE", 0, 4 }, { "RIG", 4, 3 }, { "POST", 7, 3 } };
    constexpr float blockGap = 6.0f, groupGap = 20.0f, labelHeight = 16.0f;

    int groupOf (int index)
    {
        for (int g = 0; g < (int) std::size (groups); ++g)
            if (index >= groups[g].first && index < groups[g].first + groups[g].count)
                return g;
        return 0;
    }
} // namespace

juce::Rectangle<float> ChainStrip::blockBounds (int index) const
{
    const int numGroups = (int) std::size (groups);
    const float w = (getWidth() - 32.0f - groupGap * (numGroups - 1) - blockGap * (numModules - numGroups)) / numModules;
    const int g = groupOf (index);
    const float x = 16.0f + index * w + g * groupGap + (index - g) * blockGap;
    return { x, 8.0f + labelHeight, w, (float) getHeight() - 16.0f - labelHeight };
}

void ChainStrip::resized()
{
    for (int i = 0; i < numModules; ++i)
    {
        const auto b = blockBounds (i);
        powers[i]->setBounds (juce::Rectangle<int> (20, 20).withPosition ((int) b.getRight() - 25, (int) b.getY() + 7));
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
        case Module::comp:
        {
            // The character when it is not the plain one: "Opto 3.0:1".
            const int type = (int) value (CompModule::ids::type);
            return (type > 0 ? CompModule::typeNames()[type] + "  " : juce::String()) + text (ids::compRatio) + "  " + text (ids::compThreshold);
        }
        case Module::pitch:
            return text (ids::shiftSemitones) + "  " + text (ids::shiftMix);
        case Module::amp:
        {
            const auto st = processor.getModelStatus();
            if (st.state == AmpStackProcessor::LoadState::loading) return "Loading...";
            if (st.state == AmpStackProcessor::LoadState::failed) return "Load failed";
            return st.file == juce::File() ? juce::String ("No model") : st.file.getFileNameWithoutExtension();
        }
        case Module::cab:
        {
            if (value (ids::cabOn) < 0.5f && processor.isAmpFullRig())
                return juce::String ("In the amp capture");
            const auto st = processor.getImpulseStatus();
            return st.file == juce::File() ? juce::String ("No IR") : st.file.getFileNameWithoutExtension();
        }
        case Module::pedal:
        {
            const auto st = processor.getPedalStatus();
            return st.file == juce::File() ? juce::String ("No capture") : st.file.getFileNameWithoutExtension();
        }
        case Module::delay:
            return value (ids::dlySync) > 0.5f ? DelayModule::divisionNames()[(int) value (ids::dlyDivision)] : text (ids::dlyTime);
        case Module::reverb: return "Mix " + text (ids::revMix);
        case Module::eq: return "Low cut " + text (ids::eqLowCut);
        case Module::doubler: return "Mix " + text (ids::dblMix);
    }
    return {};
}

void ChainStrip::paint (juce::Graphics& g)
{
    // Signal line behind the blocks.
    const float midY = blockBounds (0).getCentreY();
    g.setColour (palette::outline);
    g.fillRect (juce::Rectangle<float> (0.0f, midY - 1.0f, (float) getWidth(), 2.0f));

    // Group labels with a thin bracket over their blocks.
    for (const auto& grp : groups)
    {
        const auto first = blockBounds (grp.first), last = blockBounds (grp.first + grp.count - 1);
        auto area = juce::Rectangle<float> (first.getX(), 2.0f, last.getRight() - first.getX(), labelHeight);
        g.setColour (palette::textDim);
        g.setFont (DieslLookAndFeel::font (11.0f, true));
        const float textW = (float) juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), grp.label) + 12.0f;
        g.drawText (grp.label, area.withSizeKeepingCentre (textW, labelHeight), juce::Justification::centred);
        g.setColour (palette::outline);
        const float y = area.getCentreY();
        g.drawLine (area.getX() + 2.0f, y, area.getCentreX() - textW * 0.5f, y, 1.0f);
        g.drawLine (area.getCentreX() + textW * 0.5f, y, area.getRight() - 2.0f, y, 1.0f);
    }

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
        g.fillRoundedRectangle (b.withWidth (4.0f).reduced (0.0f, 10.0f).translated (6.0f, 0.0f), 2.0f);

        auto text = b.reduced (0.0f, 8.0f).withTrimmedLeft (16.0f).withTrimmedRight (24.0f);
        g.setColour (isOn ? palette::text : palette::textDim);
        g.setFont (DieslLookAndFeel::font (14.0f, true));
        g.drawFittedText (info.shortName, text.removeFromTop (text.getHeight() * 0.5f).toNearestInt(), juce::Justification::bottomLeft, 1, 0.9f);
        g.setColour (palette::textDim.withAlpha (isOn ? 1.0f : 0.6f));
        g.setFont (DieslLookAndFeel::font (12.0f));
        g.drawFittedText (subtitleFor (info.module), text.toNearestInt().withWidth ((int) b.getWidth() - 22), juce::Justification::topLeft, 1, 0.85f);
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

juce::String ChainStrip::getTooltip()
{
    if (hovered < 0)
        return {};
    const auto& info = moduleInfos()[(size_t) hovered];
    return juce::String (info.name) + ": " + ModulePanel::descriptionFor (info.module)
           + "\nClick to edit it, the round button switches it on or off.";
}

void ChainStrip::timerCallback() { repaint(); }

} // namespace ampstack
