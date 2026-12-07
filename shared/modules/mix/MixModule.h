#pragma once

#include "MixDsp.h"
#include "MixTags.h"
#include "shared/core/EffectModule.h"

namespace diesl
{

// Diesl Mix (#25): one plugin on the master that shows the whole mix per group and steers it there, so the mastering
// chain can go. The group buses come in on its group input (3/4 Drums, 5/6 Bass, 7/8 Guitars, 9/10 Vox), the rest of
// the song on 1/2. The groups reach the master only through here: each has a gain and a tilt (brighter or
// darker), one of them can be dipped where it clashes with another, and the plugin sums them. After the sum a tilt of
// the whole mix and the master limiter (Input sets how loud, Ceiling the top).
// The page shows each group's level, share and spectrum, and where two groups fight for the same frequencies.
// Groups from "Tagged tracks" takes the groups from the shared registry instead: the Diesl instances tagged Drums,
// Bass, ... are listed per group, and each group's gain goes to them (they stay on 1/2; tilt and dip need the buses).
class MixModule : public EffectModule, private juce::Timer
{
public:
    struct ids
    {
        static constexpr auto on = "mix_on";
        static constexpr auto drums = "mix_drums";
        static constexpr auto bass = "mix_bass";
        static constexpr auto guitars = "mix_guitars";
        static constexpr auto vox = "mix_vox";
        static constexpr auto drumsTilt = "mix_drums_tilt";
        static constexpr auto bassTilt = "mix_bass_tilt";
        static constexpr auto guitarsTilt = "mix_guitars_tilt";
        static constexpr auto voxTilt = "mix_vox_tilt";
        static constexpr auto tilt = "mix_tilt";
        static constexpr auto dipGroup = "mix_dip";
        static constexpr auto dipFreq = "mix_dip_freq";
        static constexpr auto dipDepth = "mix_dip_depth";
        static constexpr auto input = "mix_input";
        static constexpr auto ceiling = "mix_ceiling";
        static constexpr auto source = "mix_source";
    };
    static const ModuleInfo info;
    // The dip's group menu (Drums, Bass, Guitars, Vox).
    static juce::StringArray dipGroupNames();
    // Where the groups come from (Buses 3-10, Tagged tracks).
    static juce::StringArray sourceNames();
    // The colour of each lane on the page (Rest, Drums, Bass, Guitars, Vox).
    static juce::Colour laneColour (int lane);

    explicit MixModule (InstanceRegistry& registry = InstanceRegistry::shared()) : tags (registry) {}
    ~MixModule() override { stopTimer(); }

    const ModuleInfo& getInfo() const override { return info; }
    void addParameters (juce::AudioProcessorValueTreeState::ParameterLayout&) const override;
    juce::String getHelp (const juce::String& paramId) const override;

    void attach (juce::AudioProcessorValueTreeState&) override;
    void prepare (double sampleRate, int maxBlock, int) override { bus.prepare (sampleRate, maxBlock); }
    void reset() override { bus.reset(); }
    void process (float* const* channels, int numChannels, int numSamples) override;
    void processBypassed() override { bus.clearMeters(); }
    int getLatencySamples() const override { return bus.getLatencySamples(); }

    bool wantsSidechain() const override { return true; }
    int getSidechainChannels() const override { return 2 * MixLanes::groups; }
    void setSidechain (const float* const* channels, int count) override { groups = channels; groupChannels = count; }

    std::unique_ptr<juce::Component> createPage (juce::AudioProcessorValueTreeState&) override;
    std::vector<FactoryBlockPreset> getFactoryPresets() const override;
    juce::Point<int> getEditorSize() const override { return { 1100, 760 }; }

    MixBus& getBus() { return bus; }
    // The tagged instances per group (message thread).
    const MixTags& getTags() const { return tags; }
    bool usesTags() const { return source != nullptr && source->load() > 0.5f; }
    // What the timer does ten times a second, public for the tests: lists the tagged instances and, when the groups
    // come from them and the plugin is on, posts each group's gain to them.
    void tick();

private:
    void timerCallback() override { tick(); }

    MixTags tags;
    std::atomic<float>* source = nullptr;
    MixBus bus;
    const float* const* groups = nullptr;
    int groupChannels = 0;
    std::atomic<float>* input = nullptr, *ceiling = nullptr;
    std::atomic<float>* tilt = nullptr, *dipGroup = nullptr, *dipFreq = nullptr, *dipDepth = nullptr;
    std::array<std::atomic<float>*, MixLanes::groups> gains {}, tilts {};
};

} // namespace diesl
