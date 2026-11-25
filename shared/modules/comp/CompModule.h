#pragma once

#include "CompDsp.h"
#include "shared/modules/dynamics/DynamicsModule.h"

#include <vector>

namespace diesl
{

class CompModule : public DynamicsModule
{
public:
    struct ids
    {
        static constexpr auto on = "comp_on";
        static constexpr auto threshold = "comp_threshold";
        static constexpr auto ratio = "comp_ratio";
        static constexpr auto attack = "comp_attack";
        static constexpr auto release = "comp_release";
        static constexpr auto makeup = "comp_makeup";
        // Added with #27 (at the end, so hosts keep their automation indices): character, parallel mix, ducking.
        static constexpr auto type = "comp_type";
        static constexpr auto mix = "comp_mix";
        static constexpr auto sidechain = "comp_sidechain";
    };
    // The Type choice, in parameter order (presets store the index; new ones go at the end).
    enum class Type { clean, opto, fet, glue, levelerPeaks, limiter, peaksLeveler };
    static const juce::StringArray& typeNames();
    static const ModuleInfo info;

    const ModuleInfo& getInfo() const override { return info; }
    void addParameters (juce::AudioProcessorValueTreeState::ParameterLayout&) const override;
    // One parameter (AmpStack adds the #27 ones at the end of its list).
    static void addParameter (juce::AudioProcessorValueTreeState::ParameterLayout&, const juce::String& id);
    juce::String getHelp (const juce::String& paramId) const override { return help (paramId); }
    juce::String getSummary (juce::AudioProcessorValueTreeState& s) const override
    {
        const int t = (int) s.getRawParameterValue (ids::type)->load();
        return (t > 0 ? typeNames()[t] + "  " : juce::String()) + paramText (s, ids::ratio) + "  " + paramText (s, ids::threshold);
    }
    static juce::String help (const juce::String& paramId);

    void attach (juce::AudioProcessorValueTreeState&) override;
    void prepare (double sampleRate, int maxBlock, int numChannels) override;
    void reset() override { comp.reset(); peaks.reset(); }
    void process (float* const* channels, int numChannels, int numSamples) override;
    void processBypassed() override { comp.reduction.store (0.0f); }
    std::unique_ptr<juce::Component> createPage (juce::AudioProcessorValueTreeState&) override;
    std::vector<FactoryBlockPreset> getFactoryPresets() const override;

    float getReduction() const override { return comp.reduction.load(); }
    float transferDb (float inDb) const override;
    float thresholdDb() const override { return val (threshold); }
    bool isGate() const override { return false; }
    bool wantsSidechain() const override { return true; }
    void setSidechain (const float* const* channels, int count) override { key = channels; keyChannels = count; }

    Type getType() const { return (Type) juce::jlimit (0, 6, (int) val (type)); }
    // Whether the host can feed a sidechain (the Diesl Comp plugin can, AmpStack's chain cannot): the page shows
    // the Ducking switch only then.
    bool sidechainAvailable = true;

private:
    Compressor comp, peaks; // peaks: the fast second stage of Leveler + peaks
    std::vector<float> dry;
    int blockSize = 0;
    const float* const* key = nullptr;
    int keyChannels = 0;
    std::atomic<float>* threshold = nullptr, *ratio = nullptr, *attack = nullptr, *release = nullptr, *makeup = nullptr,
                      *type = nullptr, *mix = nullptr, *sidechain = nullptr;
};

} // namespace diesl
