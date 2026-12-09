#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace diesl
{

// APVTS::replaceState plus what it misses: it skips a parameter whose remembered plain value already equals the
// state's, but a host may have set a switch to a raw 0.48 (pluginval does), which snaps to the same plain 0 and so
// stays at 0.48. Every parameter the state names is pushed through explicitly.
inline void replaceStateFully (juce::AudioProcessorValueTreeState& apvts, const juce::ValueTree& tree)
{
    apvts.replaceState (tree);
    for (auto* param : apvts.processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (param))
            if (auto child = tree.getChildWithProperty ("id", ranged->paramID); child.isValid())
            {
                const float normalised = ranged->convertTo0to1 ((float) child.getProperty ("value"));
                if (normalised != ranged->getValue())
                    ranged->setValueNotifyingHost (normalised);
            }
}

} // namespace diesl
