#include "ChangelogData.h"
#include "VoxStackSpec.h"

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    auto spec = voxstack::voxStackSpec();
    spec.version = VOXSTACK_VERSION;
    spec.changelog = [] { return juce::String::fromUTF8 (ampstackChangelog()); };
    return new diesl::ChainProcessor (std::move (spec));
}
