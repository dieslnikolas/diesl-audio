#pragma once

#include "TestFramework.h"
#include "shared/plugin/ModuleProcessor.h"

namespace test
{

inline void setParam (juce::AudioProcessorValueTreeState& state, const char* id, float value)
{
    auto* param = state.getParameter (id);
    param->setValueNotifyingHost (param->convertTo0to1 (value));
}

// Runs left / right through a module plugin in host-sized blocks, in place.
inline void runStereo (juce::AudioProcessor& p, std::vector<float>& left, std::vector<float>& right, int blockSize)
{
    juce::MidiBuffer midi;
    for (int start = 0; start < (int) left.size(); start += blockSize)
    {
        const int n = std::min (blockSize, (int) left.size() - start);
        float* chans[] { left.data() + start, right.data() + start };
        juce::AudioBuffer<float> block (chans, 2, n);
        p.processBlock (block, midi);
    }
}

} // namespace test
