#include "BassStackSpec.h"
#include "ChangelogData.h"

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    auto spec = bassstack::bassStackSpec();
    spec.version = BASSSTACK_VERSION;
    spec.changelog = [] { return juce::String::fromUTF8 (ampstackChangelog()); };
    return new diesl::ChainProcessor (std::move (spec));
}
