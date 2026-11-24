#include "VoxStackSpec.h"

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new diesl::ChainProcessor (voxstack::voxStackSpec()); }
