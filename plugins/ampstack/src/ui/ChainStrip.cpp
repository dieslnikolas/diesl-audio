#include "ChainStrip.h"

#include "ModulePanel.h"

namespace ampstack
{

namespace
{
    std::vector<BlockStrip::Block> blocksFor (std::function<juce::String (Module)> subtitle)
    {
        std::vector<BlockStrip::Block> blocks;
        for (const auto& info : moduleInfos())
        {
            const auto m = info.module;
            blocks.push_back ({ info.shortName, juce::Colour (info.colour), info.enableId, [subtitle, m] { return subtitle (m); },
                                juce::String (info.name) + ": " + ModulePanel::descriptionFor (m) });
        }
        return blocks;
    }
} // namespace

// Visual groups of the chain: what goes into the amp, the amp itself and what comes after it.
ChainStrip::ChainStrip (AmpStackProcessor& p)
    : processor (p),
      strip (p.getState(), blocksFor ([this] (Module m) { return subtitleFor (m); }), { { "PRE", 4 }, { "RIG", 3 }, { "POST", 3 } })
{
    addAndMakeVisible (strip);
    strip.onSelect = [this] (int i) {
        if (onSelect)
            onSelect (moduleInfos()[(size_t) i].module);
    };
}

void ChainStrip::setSelected (Module m)
{
    for (int i = 0; i < numModules; ++i)
        if (moduleInfos()[(size_t) i].module == m)
            strip.setSelected (i);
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
            // The pedals on the board that play, in signal order.
            juce::StringArray names;
            for (int i = 0; i < numPedals; ++i)
                if (const auto st = processor.getPedalStatus (i); st.file != juce::File() && value (ids::pedalSlotOn[i]) > 0.5f)
                    names.add (st.file.getFileNameWithoutExtension());
            return names.isEmpty() ? juce::String ("No capture") : names.joinIntoString (" > ");
        }
        case Module::delay:
            return value (ids::dlySync) > 0.5f ? DelayModule::divisionNames()[(int) value (ids::dlyDivision)] : text (ids::dlyTime);
        case Module::reverb: return "Mix " + text (ids::revMix);
        case Module::eq: return "Low cut " + text (ids::eqLowCut);
        case Module::doubler: return "Mix " + text (ids::dblMix);
    }
    return {};
}

} // namespace ampstack
