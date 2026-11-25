#pragma once

#include "shared/ui/LookAndFeel.h"
#include "shared/ui/Widgets.h"

#include <functional>
#include <vector>

namespace diesl
{

// The signal chain as a row of blocks, the same in AmpStack and VoxStack: each block a tile with a colour bar,
// its name, a short live summary under it and its on/off button in the corner; blocks gathered into labelled
// groups (PRE / RIG / POST). Click a block to edit it, click its button to switch it.
class BlockStrip : public juce::Component, public juce::TooltipClient, private juce::Timer
{
public:
    struct Block
    {
        juce::String name;                  // "GATE"
        juce::Colour colour;
        juce::String enableId;              // the on/off parameter; empty for a block that is always on
        std::function<juce::String()> summary; // the line under the name ("-60.0 dB")
        juce::String help;                  // hover help
    };
    struct Group
    {
        juce::String label; // "PRE"
        int count;          // how many blocks, in order
    };

    BlockStrip (juce::AudioProcessorValueTreeState& s, std::vector<Block> b, std::vector<Group> g)
        : state (s), blocks (std::move (b)), groups (std::move (g))
    {
        if (groups.empty())
            groups.push_back ({ {}, (int) blocks.size() });
        for (const auto& block : blocks)
        {
            auto* button = powers.add (block.enableId.isNotEmpty() ? new PowerButton (state, block.enableId, block.colour) : nullptr);
            if (button != nullptr)
                addAndMakeVisible (button);
            onParams.push_back (block.enableId.isNotEmpty() ? state.getRawParameterValue (block.enableId) : nullptr);
        }
        startTimerHz (8);
    }

    std::function<void (int)> onSelect;

    void setSelected (int index)
    {
        selected = index;
        repaint();
    }

    void resized() override
    {
        for (int i = 0; i < (int) blocks.size(); ++i)
            if (auto* p = powers[i])
            {
                const auto b = blockBounds (i);
                p->setBounds (juce::Rectangle<int> (20, 20).withPosition ((int) b.getRight() - 25, (int) b.getY() + 7));
            }
    }

    void paint (juce::Graphics& g) override
    {
        if (blocks.empty())
            return;
        // Signal line behind the blocks.
        const float midY = blockBounds (0).getCentreY();
        g.setColour (palette::outline);
        g.fillRect (juce::Rectangle<float> (0.0f, midY - 1.0f, (float) getWidth(), 2.0f));

        // Group labels with a thin bracket over their blocks.
        int first = 0;
        for (const auto& grp : groups)
        {
            if (grp.label.isNotEmpty() && grp.count > 0)
            {
                const auto a = blockBounds (first), z = blockBounds (first + grp.count - 1);
                auto area = juce::Rectangle<float> (a.getX(), 2.0f, z.getRight() - a.getX(), labelHeight);
                g.setColour (palette::textDim);
                g.setFont (DieslLookAndFeel::font (11.0f, true));
                const float textW = (float) juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), grp.label) + 12.0f;
                g.drawText (grp.label, area.withSizeKeepingCentre (textW, labelHeight), juce::Justification::centred);
                g.setColour (palette::outline);
                const float y = area.getCentreY();
                g.drawLine (area.getX() + 2.0f, y, area.getCentreX() - textW * 0.5f, y, 1.0f);
                g.drawLine (area.getCentreX() + textW * 0.5f, y, area.getRight() - 2.0f, y, 1.0f);
            }
            first += grp.count;
        }

        for (int i = 0; i < (int) blocks.size(); ++i)
        {
            const auto& block = blocks[(size_t) i];
            const auto b = blockBounds (i);
            const bool isOn = onParams[(size_t) i] == nullptr || onParams[(size_t) i]->load() > 0.5f;
            const bool isSelected = i == selected;

            if (isSelected)
            {
                g.setColour (block.colour.withAlpha (0.18f));
                g.fillRoundedRectangle (b.expanded (4.0f), 12.0f);
            }
            g.setColour (i == hovered && ! isSelected ? palette::panelRaised.brighter (0.06f) : palette::panelRaised);
            g.fillRoundedRectangle (b, 9.0f);
            g.setColour (isSelected ? block.colour : palette::outline);
            g.drawRoundedRectangle (b.reduced (0.5f), 9.0f, isSelected ? 1.8f : 1.0f);

            // Colour bar on the left edge: full colour when on, dim when bypassed.
            g.setColour (isOn ? block.colour : block.colour.withAlpha (0.18f));
            g.fillRoundedRectangle (b.withWidth (4.0f).reduced (0.0f, 10.0f).translated (6.0f, 0.0f), 2.0f);

            // Narrow tiles (VoxStack has twelve) get a smaller name, squeezed rather than cut to "SATU...".
            const bool narrow = b.getWidth() < 110.0f;
            auto text = b.reduced (0.0f, 8.0f).withTrimmedLeft (16.0f).withTrimmedRight (narrow ? 4.0f : 24.0f);
            auto top = text.removeFromTop (text.getHeight() * 0.5f);
            if (narrow)
                top = top.withTrimmedRight (22.0f); // the button sits next to the name
            g.setColour (isOn ? palette::text : palette::textDim);
            g.setFont (DieslLookAndFeel::font (narrow ? 12.5f : 14.0f, true));
            g.drawFittedText (block.name, top.toNearestInt(), juce::Justification::bottomLeft, 1, 0.7f);
            if (block.summary)
            {
                g.setColour (palette::textDim.withAlpha (isOn ? 1.0f : 0.6f));
                g.setFont (DieslLookAndFeel::font (narrow ? 11.0f : 12.0f));
                g.drawFittedText (block.summary(), text.toNearestInt().withWidth ((int) b.getWidth() - 20), juce::Justification::topLeft, 1, 0.8f);
            }
        }
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        const int i = blockAt (e.position);
        if (i >= 0 && onSelect)
            onSelect (i);
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const int i = blockAt (e.position);
        if (i != hovered)
        {
            hovered = i;
            setMouseCursor (i >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
            repaint();
        }
    }

    void mouseExit (const juce::MouseEvent&) override
    {
        hovered = -1;
        repaint();
    }

    juce::String getTooltip() override
    {
        if (hovered < 0)
            return {};
        return blocks[(size_t) hovered].help + "\nClick to edit it, the round button switches it on or off.";
    }

private:
    static constexpr float blockGap = 6.0f, groupGap = 20.0f, labelHeight = 16.0f;

    int groupOf (int index) const
    {
        int first = 0;
        for (int g = 0; g < (int) groups.size(); ++g)
        {
            if (index < first + groups[(size_t) g].count)
                return g;
            first += groups[(size_t) g].count;
        }
        return (int) groups.size() - 1;
    }

    juce::Rectangle<float> blockBounds (int index) const
    {
        const int n = (int) blocks.size(), numGroups = (int) groups.size();
        const float w = (getWidth() - 32.0f - groupGap * (numGroups - 1) - blockGap * (n - numGroups)) / (float) n;
        const int g = groupOf (index);
        const float x = 16.0f + index * w + g * groupGap + (index - g) * blockGap;
        return { x, 8.0f + labelHeight, w, (float) getHeight() - 16.0f - labelHeight };
    }

    int blockAt (juce::Point<float> pos) const
    {
        for (int i = 0; i < (int) blocks.size(); ++i)
            if (blockBounds (i).contains (pos))
                return i;
        return -1;
    }

    void timerCallback() override { repaint(); }

    juce::AudioProcessorValueTreeState& state;
    std::vector<Block> blocks;
    std::vector<Group> groups;
    juce::OwnedArray<PowerButton> powers;
    std::vector<std::atomic<float>*> onParams;
    int selected = 0, hovered = -1;
};

} // namespace diesl
